"""Microphone capture and ElevenLabs transport; no desktop dependencies."""

import base64
import io
import json
import queue
import subprocess
import threading
import urllib.request
import uuid
import wave

import websocket

RATE = 16000
BLOCK = 3200
MAX_AUDIO = 10 * 60 * RATE * 2
LIVE_URL = ("wss://api.elevenlabs.io/v1/speech-to-text/realtime"
            "?model_id=scribe_v3_live&audio_format=pcm_16000&commit_strategy=manual")
BATCH_URL = "https://api.elevenlabs.io/v1/speech-to-text"


def audio_message(pcm, commit):
    return json.dumps({"message_type": "input_audio_chunk", "sample_rate": RATE,
                       "audio_base_64": base64.b64encode(pcm).decode("ascii"),
                       "commit": commit})


def transcript(stable, draft):
    text = ""
    for piece in (*stable, draft):
        piece = piece.strip()
        if piece:
            text += (" " if text and piece[0] not in ".,!?;:" else "") + piece
    return text


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None  # Never forward the API key to a different URL.


def batch(api_key, pcm):
    if len(pcm) < BLOCK:
        return ""
    wav = io.BytesIO()
    with wave.open(wav, "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(pcm)
    boundary = f"JustTalk{uuid.uuid4().hex}"
    parts = [f'--{boundary}\r\nContent-Disposition: form-data; name="{name}"\r\n\r\n{value}\r\n'.encode()
             for name, value in (("model_id", "scribe_v3"), ("tag_audio_events", "false"),
                                 ("timestamps_granularity", "none"))]
    parts += [f'--{boundary}\r\nContent-Disposition: form-data; name="file"; filename="dictation.wav"\r\n'
              'Content-Type: audio/wav\r\n\r\n'.encode(), wav.getvalue(), f"\r\n--{boundary}--\r\n".encode()]
    req = urllib.request.Request(BATCH_URL, b"".join(parts), {
        "xi-api-key": api_key, "Content-Type": f"multipart/form-data; boundary={boundary}",
    })
    with urllib.request.build_opener(NoRedirect()).open(req, timeout=60) as response:
        data = response.read(8_000_001)
    if len(data) <= 8_000_000:
        result = json.loads(data).get("text")
        return result.strip() if isinstance(result, str) else ""
    return ""


class Session:
    def __init__(self, api_key, second_pass):
        self.key = api_key
        self.second_pass = second_pass
        self.events = queue.SimpleQueue()
        self.changed = threading.Condition()
        self.stopping = threading.Event()
        self.audio = bytearray()
        self.finished = False
        self.mic_error = ""
        self.mic = subprocess.Popen(["parec", "--raw", "--format=s16le", "--rate=16000",
                                     "--channels=1", "--latency-msec=100"],
                                    stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        threading.Thread(target=self.capture, daemon=True).start()
        threading.Thread(target=self.run, daemon=True).start()

    def stop(self):
        self.stopping.set()
        self.mic.terminate()

    def capture(self):
        error = ""
        try:
            with self.mic.stdout as stream:
                while chunk := stream.read(BLOCK):
                    with self.changed:
                        if len(self.audio) + len(chunk) > MAX_AUDIO:
                            error = "Recording limit reached (10 minutes)."
                            break
                        self.audio.extend(chunk)
                        self.changed.notify_all()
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
                self.mic_error = error
                self.finished = True
                self.changed.notify_all()

    def run(self):
        live = Live(self)
        ok, text = live.run()
        if self.second_pass:
            with self.changed:
                if not ok and not self.finished:
                    self.events.put(("status", "Live preview unavailable. Finish to transcribe the recording."))
                self.changed.wait_for(lambda: self.finished)
                pcm = bytes(self.audio)
            try:
                result = batch(self.key, pcm)
            except (OSError, ValueError, AttributeError):
                result = ""
            if result:
                ok, text, note = True, result, ""
            else:
                note = "Second pass unavailable; kept the live transcript." if text else "Second pass returned no text."
        else:
            self.stop()
            note = ""
        if not ok:
            note = live.error or "Live transcription failed. Check your connection and ElevenLabs key."
        note = self.mic_error or note
        self.events.put(("done", (text, ok and not self.mic_error, note)))


class Live:
    def __init__(self, session):
        self.session = session
        self.stable = []
        self.draft = ""
        self.commits = 0
        self.reader_done = False
        self.closing = threading.Event()
        self.error = ""

    def receive(self, ws):
        session = self.session
        try:
            while not self.closing.is_set():
                try:
                    raw = ws.recv()
                except websocket.WebSocketTimeoutException:
                    continue
                if not raw or len(raw) > 4_000_000:
                    break
                msg = json.loads(raw)
                kind = msg.get("message_type")
                if kind in ("partial_transcript", "committed_transcript"):
                    text = msg["text"]
                    if not isinstance(text, str):
                        break
                    with session.changed:
                        if kind == "committed_transcript":
                            self.stable.append(text)
                            self.draft = ""
                            self.commits += 1
                        else:
                            self.draft = text
                        session.events.put(("preview", transcript(self.stable, self.draft)[-1400:]))
                        session.changed.notify_all()
                elif kind not in ("session_started", "warning"):
                    self.error = "ElevenLabs rejected the live session. Check your key and account access."
                    break
        except (websocket.WebSocketException, OSError, ValueError, KeyError, AttributeError):
            pass
        finally:
            with session.changed:
                self.reader_done = True
                session.changed.notify_all()

    def send(self, ws):
        session = self.session
        cursor = segment = requested = 0
        while True:
            with session.changed:
                session.changed.wait_for(lambda: len(session.audio) > cursor or session.finished or self.reader_done)
                if self.reader_done:
                    return False
                chunk = bytes(session.audio[cursor:cursor + BLOCK])
                cursor += len(chunk)
                last = session.finished and cursor == len(session.audio)
            if chunk:
                segment += len(chunk)
                commit = segment >= 24 * RATE * 2
                ws.send(audio_message(chunk, commit))
                if commit:
                    requested += 1
                    segment = 0
            if last:
                break
        if segment:
            ws.send(audio_message(bytes(max(BLOCK, 4 * RATE - segment)), True))
            requested += 1
        with session.changed:
            session.changed.wait_for(lambda: self.commits >= requested or self.reader_done, timeout=10)
            return self.commits >= requested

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
        with self.session.changed:
            return ok, transcript(self.stable, self.draft)
