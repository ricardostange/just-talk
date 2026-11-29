"""Short, quiet cues through the current default audio output."""

import math
import struct
import subprocess

RATE = 16000
NOTE = 880  # 55 ms per note, with a short fade on both ends.
FADE = 96


def play_cue(start):
    frequencies = (620, 880) if start else (880, 620)
    samples = [round(4300 * min(1, i / FADE, (NOTE - i - 1) / FADE)
                     * math.sin(math.tau * hz * i / RATE))
               for hz in frequencies for i in range(NOTE)]
    try:
        subprocess.run(["paplay", "--raw", "--format=s16le", f"--rate={RATE}", "--channels=1",
                        "--latency-msec=25", "--stream-name=Just Talk feedback"],
                       input=struct.pack(f"<{len(samples)}h", *samples),
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=0.45)
    except (OSError, subprocess.TimeoutExpired):
        pass  # Silent/missing output must never prevent dictation.
