import base64
from collections import deque
import json
import queue
import threading
import unittest
from unittest.mock import Mock, patch
from urllib.parse import parse_qs, urlsplit

import speech


def fake_session():
    session = speech.Session.__new__(speech.Session)
    session.audio = deque()
    session.events = queue.SimpleQueue()
    session.changed = threading.Condition()
    session.key = "fake-key"
    session.finished = session.idle_stopped = False
    session.stopping = threading.Event()
    session.last_speech = 0
    session.mic = Mock()
    session.mic_error = ""
    return session


class FakeSocket:
    def __init__(self):
        self.messages = []
        self.incoming = queue.Queue()
        self.transcript("session_started")

    def transcript(self, kind, text=""):
        self.incoming.put(json.dumps({"message_type": kind, "text": text}))

    def settimeout(self, _):
        pass

    def send(self, data):
        msg = json.loads(data)
        self.messages.append(msg)
        if len(self.messages) == 1:
            self.transcript("partial_transcript", "rascunho")
            self.transcript("committed_transcript", "  Olá, mundo!  ")
        elif len(self.messages) == 2:
            self.transcript("committed_transcript", "   ")
            self.transcript("committed_transcript", "Continuo ouvindo.")
        elif len(self.messages) == 2 + speech.TAIL_BLOCKS:
            self.transcript("committed_transcript", "Última frase.")
            self.incoming.put("")

    def recv(self):
        try:
            return self.incoming.get(timeout=0.05)
        except queue.Empty:
            raise speech.websocket.WebSocketTimeoutException from None

    def shutdown(self):
        self.incoming.put("")


class SpeechTests(unittest.TestCase):
    def test_stream_emits_only_committed_segments_and_continues(self):
        pcm = bytes([1, 2]) * (speech.BLOCK // 2)
        session, socket = fake_session(), FakeSocket()
        with patch.object(speech.websocket, "create_connection", return_value=socket) as connect, \
                patch.object(session, "stop") as stop:
            worker = threading.Thread(target=session.run, daemon=True)
            worker.start()
            try:
                for expected in ("Olá, mundo!", "Continuo ouvindo."):
                    with session.changed:
                        session.audio.append(pcm)
                        session.changed.notify_all()
                    self.assertEqual(session.events.get(timeout=2), ("segment", expected))
                    self.assertTrue(worker.is_alive())
            finally:
                with session.changed:
                    session.finished = True
                    session.changed.notify_all()
                worker.join(timeout=3)
            self.assertFalse(worker.is_alive())
            stop.assert_called_once_with()
        self.assertEqual(session.events.get_nowait(), ("segment", "Última frase."))
        self.assertEqual(session.events.get_nowait(), ("done", ""))
        self.assertTrue(session.events.empty())
        self.assertEqual(connect.call_args.kwargs["header"], {"xi-api-key": "fake-key"})
        self.assertEqual(connect.call_args.kwargs["redirect_limit"], 0)
        query = parse_qs(urlsplit(connect.call_args.args[0]).query)
        self.assertEqual(query["model_id"], ["scribe_v3_live"])
        self.assertEqual(query["commit_strategy"], ["vad"])
        self.assertEqual(query["vad_silence_threshold_secs"], ["1.5"])
        self.assertEqual(query["no_verbatim"], ["true"])
        self.assertNotIn("language_code", query)
        self.assertEqual(len(socket.messages), 2 + speech.TAIL_BLOCKS)
        for i, msg in enumerate(socket.messages):
            self.assertEqual(base64.b64decode(msg["audio_base_64"]), pcm if i < 2 else bytes(speech.BLOCK))
            self.assertEqual(msg["sample_rate"], 16000)
            self.assertFalse(msg.get("commit"))

    def test_keepalive_updates_do_not_reset_idle_timer(self):
        session, socket = fake_session(), FakeSocket()
        for text in ("", "Palavra", "Palavra", "   ", "Palavra", "Palavra nova", "Palavra nova"):
            socket.transcript("partial_transcript", text)
        socket.incoming.put("")
        with patch.object(speech.time, "monotonic", side_effect=[1, 3]) as clock:
            speech.Live(session).receive(socket)
        self.assertEqual(clock.call_count, 2)
        self.assertEqual(session.last_speech, 3)
        with patch.object(speech.time, "monotonic", return_value=3 + speech.IDLE_SECONDS):
            self.assertTrue(session.idle())

    def test_idle_stop_does_not_send_tail_or_backlog(self):
        session, socket = fake_session(), FakeSocket()
        with patch.object(speech.websocket, "create_connection", return_value=socket):
            worker = threading.Thread(target=session.run, daemon=True)
            worker.start()
            with session.changed:
                session.audio.append(bytes(speech.BLOCK))
                session.changed.notify_all()
            try:
                self.assertEqual(session.events.get(timeout=2), ("segment", "Olá, mundo!"))
            finally:
                session.stop(idle=True)
                worker.join(timeout=2)
        self.assertFalse(worker.is_alive())
        self.assertTrue(session.idle_stopped)
        self.assertEqual(len(socket.messages), 1)
        self.assertEqual(session.events.get_nowait(), ("done", ""))

    def test_live_error_stops_capture_without_a_second_request(self):
        session, socket = fake_session(), FakeSocket()
        socket.transcript("auth_error")
        with patch.object(speech.websocket, "create_connection", return_value=socket) as connect, \
                patch.object(session, "stop") as stop:
            session.run()
        connect.assert_called_once()
        stop.assert_called_once_with()
        event, note = session.events.get_nowait()
        self.assertEqual(event, "done")
        self.assertIn("ElevenLabs stopped", note)
        self.assertEqual(socket.messages, [])


if __name__ == "__main__":
    unittest.main()
