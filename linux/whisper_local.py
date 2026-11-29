"""Opt-in CPU inference using an installed whisper.cpp CLI and Small Q8 weights."""

from collections import deque
import io
from math import sqrt
import os
from pathlib import Path
import shutil
import struct
import subprocess
import threading
import time
import wave

from speech import BLOCK, RATE, Capture

PAUSE_BLOCKS = 15  # 1.5 s of 100 ms blocks.
PRE_ROLL = 3
END_PADDING = 2
MAX_BLOCKS = 250  # Bound memory and keep each phrase below Whisper's 30 s window.
MAX_PENDING = 5
MODEL_NAME = "ggml-small-q8_0.bin"


def assets():
    data = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share") / "whisper.cpp"
    model = data / "models" / MODEL_NAME
    if not model.is_file():
        raise ValueError(f"Whisper model not found: {model}")
    bundled_cli = data / "build/bin/whisper-cli"
    cli = str(bundled_cli) if os.access(bundled_cli, os.X_OK) else shutil.which("whisper-cli")
    if not cli:
        raise ValueError("Install whisper-cli on PATH or in the whisper.cpp build/bin folder.")
    return cli, model


class Phrases:
    """Adaptive energy gate. Retain a short lead-in so initial consonants aren't clipped."""

    def __init__(self):
        self.lead = deque(maxlen=PRE_ROLL)
        self.blocks = []
        self.noise = 60.0
        self.loud = self.quiet = 0

    def feed(self, pcm):
        rms = sqrt(sum(sample * sample for sample, in struct.iter_unpack("<h", pcm)) / (len(pcm) // 2))
        voiced = rms > max(125, self.noise * 3)
        if not voiced:
            self.noise = self.noise * 0.95 + rms * 0.05
        self.loud = self.loud + 1 if voiced else 0
        if not self.blocks:
            self.lead.append(pcm)
            if self.loud < 2:
                return False, b""
            self.blocks = list(self.lead)
            self.lead.clear()
        else:
            self.blocks.append(pcm)
        self.quiet = 0 if voiced else self.quiet + 1
        activity = voiced
        return activity, self.flush() if self.quiet >= PAUSE_BLOCKS or len(self.blocks) >= MAX_BLOCKS else b""

    def flush(self):
        trim = max(0, self.quiet - END_PADDING)
        phrase = b"".join(self.blocks[:len(self.blocks) - trim])
        self.blocks.clear()
        self.quiet = self.loud = 0
        return phrase


class LocalSession(Capture):
    def __init__(self, cli, model):
        self.cli, self.model = cli, model
        self.phrases = Phrases()
        self.canceled = threading.Event()
        super().__init__()

    def enqueue(self, phrase):
        if phrase:
            if len(self.audio) >= MAX_PENDING:
                return False
            self.audio.append(phrase)
            self.changed.notify_all()
        return True

    def accept_audio(self, pcm):
        activity, phrase = self.phrases.feed(pcm)
        if activity:
            self.last_speech = time.monotonic()
        return self.enqueue(phrase)

    def finish_audio(self):
        return self.enqueue(self.phrases.flush())

    def stop(self, *, idle=False):
        # No audio is sent; already captured speech can finish processing after the mic stops.
        super().stop()

    def cancel(self):
        self.canceled.set()
        super().stop(idle=True)
        self.worker.join(timeout=2.5)

    def transcribe(self, pcm):
        audio = io.BytesIO()
        with wave.open(audio, "wb") as wav:
            wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            wav.writeframes(pcm)
        # A non-'-' output name keeps the console callback active with stdin input.
        child = subprocess.Popen([self.cli, "-m", str(self.model), "-ng", "-np", "-nt", "-l", "auto",
                                  "-of", "unused", "-f", "-"],
                                 stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        deadline = time.monotonic() + 90
        data = audio.getvalue()
        try:
            while not self.canceled.is_set():
                try:
                    text, _ = child.communicate(input=data, timeout=0.1)
                except subprocess.TimeoutExpired:
                    data = None  # communicate() resumes an in-progress write on retry.
                    if time.monotonic() >= deadline:
                        raise RuntimeError("Local Whisper timed out while transcribing.") from None
                    continue
                if child.returncode:
                    raise RuntimeError("Local Whisper failed. Check the executable and Small Q8 model.")
                return " ".join(text.decode("utf-8", errors="replace").split())
            return ""
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
            child.stdin.close()
            child.stdout.close()

    def run(self):
        note = ""
        try:
            while not self.canceled.is_set():
                with self.changed:
                    self.changed.wait_for(lambda: self.audio or self.finished or self.canceled.is_set())
                    if self.canceled.is_set() or not self.audio:
                        break
                    pcm = self.audio.popleft()
                text = self.transcribe(pcm)
                if text and not self.canceled.is_set():
                    self.events.put(("segment", text))
        except OSError:
            note = "Could not run local Whisper. Check the installed executable."
        except RuntimeError as exc:
            note = str(exc)
        finally:
            self.stop()
            with self.changed:
                self.changed.wait_for(lambda: self.finished, timeout=2)
            self.events.put(("done", self.mic_error or note))
