import base64
from email import policy
from email.parser import BytesParser
import io
import json
import queue
import threading
import unittest
from unittest.mock import patch
import wave

import speech


def finished_session(pcm):
    session = speech.Session.__new__(speech.Session)
    session.audio = pcm
    session.events = queue.SimpleQueue()
    session.changed = threading.Condition()
    session.key = "fake-key"
    session.finished = True
    session.mic_error = ""
    return session


class FakeSocket:
    def __init__(self):
        self.messages = []
        self.incoming = queue.Queue()
        for kind, text in (("session_started", ""), ("partial_transcript", "olá…")):
            self.incoming.put(json.dumps({"message_type": kind, "text": text}))

    def settimeout(self, _):
        pass

    def send(self, data):
        msg = json.loads(data)
        self.messages.append(msg)
        if msg["commit"]:
            self.incoming.put(json.dumps({"message_type": "committed_transcript", "text": "Olá, mundo!"}))

    def recv(self):
        return self.incoming.get(timeout=2)

    def shutdown(self):
        self.incoming.put("")


class SpeechTests(unittest.TestCase):
    def test_live_audio_preview_and_final_commit(self):
        pcm = bytes([1, 2]) * (speech.BLOCK // 2)
        session = finished_session(pcm)
        socket = FakeSocket()
        with patch.object(speech.websocket, "create_connection", return_value=socket) as connect:
            self.assertEqual(speech.Live(session).run(), (True, "Olá, mundo!"))
        self.assertEqual(connect.call_args.kwargs["header"], {"xi-api-key": "fake-key"})
        self.assertEqual(connect.call_args.kwargs["redirect_limit"], 0)
        self.assertEqual(len(socket.messages), 2)
        audio, final = socket.messages
        self.assertEqual(base64.b64decode(audio["audio_base_64"]), pcm)
        self.assertEqual(audio["sample_rate"], 16000)
        self.assertFalse(audio["commit"])
        self.assertTrue(final["commit"])
        self.assertEqual(base64.b64decode(final["audio_base_64"]), bytes(64000 - len(pcm)))
        self.assertEqual(session.events.get_nowait(), ("preview", "olá…"))

    def test_second_pass_multipart_uses_mono_pcm_wav(self):
        pcm = bytes([42]) * speech.BLOCK
        with patch.object(speech.urllib.request, "build_opener") as opener:
            open_request = opener.return_value.open
            open_request.return_value.__enter__.return_value = io.BytesIO(b'{"text":"second pass"}')
            self.assertEqual(speech.batch("fake-key", pcm), "second pass")
        request = open_request.call_args.args[0]
        self.assertEqual(request.get_header("Xi-api-key"), "fake-key")
        mime = BytesParser(policy=policy.default).parsebytes(
            b"Content-Type: " + request.get_header("Content-type").encode() + b"\r\n\r\n" + request.data)
        parts = {p.get_param("name", header="content-disposition"): p for p in mime.iter_parts()}
        self.assertEqual(parts["model_id"].get_content(), "scribe_v3")
        with wave.open(io.BytesIO(parts["file"].get_content()), "rb") as audio:
            self.assertEqual((audio.getnchannels(), audio.getsampwidth(), audio.getframerate()), (1, 2, 16000))
            self.assertEqual(audio.readframes(audio.getnframes()), pcm)

    def test_second_pass_fallback_preserves_live_text(self):
        session = finished_session(bytes(speech.BLOCK))
        session.second_pass = True
        with patch.object(speech.Live, "run", return_value=(True, "live")), patch.object(speech, "batch", side_effect=OSError):
            session.run()
        self.assertEqual(session.events.get_nowait(), ("done", ("live", True, "Second pass unavailable; kept the live transcript.")))

    def test_second_pass_works_without_live_connection(self):
        session = finished_session(bytes(speech.BLOCK))
        session.second_pass = True
        with patch.object(speech.Live, "run", return_value=(False, "")), patch.object(speech, "batch", return_value="batch"):
            session.run()
        self.assertEqual(session.events.get_nowait(), ("done", ("batch", True, "")))


if __name__ == "__main__":
    unittest.main()
