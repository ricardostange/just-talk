"""Continuous microphone streaming to Scribe v3 Live."""

import base64
from collections import deque
import json
import queue
import subprocess
import threading
import time

import websocket

RATE = 16000
BLOCK = 3200  # 100 ms of mono 16-bit PCM.
MAX_QUEUED_BLOCKS = 300
TAIL_BLOCKS = 20  # At stop, give the 1.5 s server VAD enough silence to commit.
TAIL_WAIT = 2.5
IDLE_SECONDS = 5
LIVE_URL = ("wss://api.elevenlabs.io/v1/speech-to-text/realtime"
            "?model_id=scribe_v3_live&audio_format=pcm_16000&commit_strategy=vad"
            "&vad_silence_threshold_secs=1.5&keepalive_interval_ms=4000&no_verbatim=true")


def audio_message(pcm):
    return json.dumps({"message_type": "input_audio_chunk", "sample_rate": RATE,
                       "audio_base_64": base64.b64encode(pcm).decode("ascii")})


class Capture:
    def __init__(self):
        self.events = queue.SimpleQueue()
        self.changed = threading.Condition()
        self.audio = deque()
        self.stopping = threading.Event()
        self.finished = self.idle_stopped = False
        self.last_speech = time.monotonic()
        self.mic_error = ""
        self.mic = subprocess.Popen(["parec", "--raw", "--format=s16le", "--rate=16000",
                                     "--channels=1", "--latency-msec=100"],
                                    stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        threading.Thread(target=self.capture, daemon=True).start()
        self.worker = threading.Thread(target=self.run, daemon=True)
        self.worker.start()

    def idle(self):
        return time.monotonic() - self.last_speech >= IDLE_SECONDS

    def stop(self, *, idle=False):
        self.stopping.set()
        if idle:
            with self.changed:
                self.idle_stopped = True
                self.audio.clear()
                self.changed.notify_all()
        self.mic.terminate()

    def cancel(self):
        self.stop(idle=True)

    def accept_audio(self, chunk):
        if len(self.audio) >= MAX_QUEUED_BLOCKS:
            return False
        self.audio.append(chunk)
        self.changed.notify_all()
        return True

    def finish_audio(self):
        return True

    def capture(self):
        error = ""
        try:
            with self.mic.stdout as stream:
                while chunk := stream.read(BLOCK):
                    chunk = chunk[:len(chunk) & ~1]
                    if not chunk:
                        continue
                    with self.changed:
                        if self.idle_stopped:
                            break
                        if not self.accept_audio(chunk):
                            error = "Audio buffer overrun."
                            break
            if not error and not self.stopping.is_set():
                error = "Microphone stopped. Check your default input and audio server."
        except OSError:
            error = "Could not read the microphone."
        finally:
            self.stop()
            try:
                self.mic.wait(timeout=1)
            except subprocess.TimeoutExpired:
                self.mic.kill()
                self.mic.wait()
            with self.changed:
                if not (error or self.idle_stopped or self.finish_audio()):
                    error = "Audio buffer overrun."
                self.mic_error = error
                self.finished = True
                self.changed.notify_all()


class Session(Capture):
    def __init__(self, api_key):
        self.key = api_key
        super().__init__()

    def run(self):
        note = Live(self).run()
        self.stop()
        self.events.put(("done", self.mic_error or note))


class Live:
    def __init__(self, session):
        self.session = session
        self.reader_done = threading.Event()
        self.closing = threading.Event()
        self.error = ""

    def receive(self, ws):
        session = self.session
        last_partial = ""
        try:
            while not self.closing.is_set():
                try:
                    raw = ws.recv()
                except websocket.WebSocketTimeoutException:
                    continue
                if not raw:
                    break
                if len(raw) > 4_000_000:
                    raise ValueError("Unexpectedly large transcription response")
                msg = json.loads(raw)
                kind = msg.get("message_type")
                if kind in ("committed_transcript", "partial_transcript"):
                    text = msg["text"].strip()
                    if text and kind == "committed_transcript":
                        last_partial = ""
                        session.last_speech = time.monotonic()
                        session.events.put(("segment", text))
                    elif text and text != last_partial:
                        # The server's keepalive can repeat the previous partial.
                        last_partial = text
                        session.last_speech = time.monotonic()
                elif kind not in ("session_started", "warning"):
                    self.error = "ElevenLabs stopped the live session. Check your key, quota and account access."
                    break
        except (websocket.WebSocketException, OSError, ValueError, KeyError, AttributeError):
            if not self.closing.is_set():
                self.error = "The live connection stopped. Check your connection."
        finally:
            with session.changed:
                self.reader_done.set()
                session.changed.notify_all()

    def send(self, ws):
        session = self.session
        streamed = False
        while True:
            with session.changed:
                session.changed.wait_for(lambda: session.audio or session.finished or session.idle_stopped
                                         or self.reader_done.is_set())
                if session.idle_stopped:
                    return True  # No padding or backlog after the inactivity cutoff.
                if self.reader_done.is_set() or session.mic_error:
                    return False
                chunk = session.audio.popleft() if session.audio else b""
                last = session.finished and not session.audio
            if chunk:
                ws.send(audio_message(chunk))
                streamed = True
            if last:
                break
        if streamed:
            silence = audio_message(bytes(BLOCK))
            for _ in range(TAIL_BLOCKS):
                if self.reader_done.is_set():
                    return False
                ws.send(silence)
            self.reader_done.wait(TAIL_WAIT)
        return not self.error

    def run(self):
        ws = reader = None
        ok = False
        try:
            ws = websocket.create_connection(LIVE_URL, header={"xi-api-key": self.session.key},
                                             timeout=8, redirect_limit=0, enable_multithread=True)
            ws.settimeout(1)
            reader = threading.Thread(target=self.receive, args=(ws,), daemon=True)
            reader.start()
            ok = self.send(ws)
        except (websocket.WebSocketException, OSError, ValueError):
            pass
        finally:
            self.closing.set()
            if ws:
                ws.shutdown()
            if reader:
                reader.join(timeout=2)
        return self.error or ("" if ok else "The live connection stopped. Check your connection and ElevenLabs key.")
