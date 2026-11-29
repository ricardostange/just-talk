"""Just Talk desktop for Linux."""

import json
import os
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import tkinter as tk
from tkinter import messagebox, ttk

from feedback import play_cue
from speech import IDLE_SECONDS, Session
import whisper_local

TITLE = "Just Talk"
LIVE = "elevenlabs"
LOCAL = "whisper-small-q8"
ENGINES = {LIVE: "ElevenLabs Scribe v3 Live", LOCAL: "Whisper Small Q8 (local CPU)"}
LANGUAGES = {"auto": "Auto detect", "pt": "Português", "en": "English"}
DEFAULT_SHORTCUT = "Ctrl+Shift+F8"
CONFIG = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config") / "just-talk" / "settings.json"


def valid_key(key):
    return isinstance(key, str) and 0 < len(key) < 600 and all(32 < ord(c) < 127 for c in key)


def load_settings():
    try:
        data = json.loads(CONFIG.read_text(encoding="utf-8"))
        key = data.get("api_key")
        shortcut = data.get("shortcut")
        engine = data.get("engine")
        language = data.get("language")
        return (key if valid_key(key) else "", shortcut if isinstance(shortcut, str) else DEFAULT_SHORTCUT,
                engine if isinstance(engine, str) and engine in ENGINES else LIVE,
                language if isinstance(language, str) and language in LANGUAGES else "auto")
    except (OSError, ValueError, AttributeError):
        return "", DEFAULT_SHORTCUT, LIVE, "auto"


def save_settings(key, shortcut, engine, language):
    CONFIG.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    output = tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=CONFIG.parent, delete=False)
    temp = Path(output.name)  # NamedTemporaryFile is created with permissions 0600.
    try:
        with output:
            json.dump({"api_key": key, "shortcut": shortcut, "engine": engine, "language": language}, output)
        temp.replace(CONFIG)
    finally:
        temp.unlink(missing_ok=True)


def join_text(before, after):
    space = " " if before and after and after[0] not in ".,!?;:" else ""
    return before + space + after


class App:
    def __init__(self, root):
        self.root = root
        root.title(TITLE)
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.session = self.overlay = self.target = self.keyboard = None
        self.finishing = self.idle_stop = self.pending_copied = False
        self.last = self.pending = ""
        self.api_key, shortcut, self.engine, self.language = load_settings()
        self.wayland = bool(os.environ.get("WAYLAND_DISPLAY") or os.environ.get("XDG_SESSION_TYPE") == "wayland")
        self.shortcut = tk.StringVar(value=shortcut)
        self.status = tk.StringVar(value="Save your ElevenLabs API key to start."
                                   if self.engine == LIVE and not self.api_key else "Ready.")

        shortcut_hint = "Wayland: use the buttons and paste manually."
        if not self.wayland:
            from Xlib import error
            from x11 import Keyboard
            try:
                self.keyboard = Keyboard()
                if self.keyboard.bind_start(self.keyboard.parse(shortcut)):
                    shortcut_hint = "X11: the shortcut starts live dictation. Pause to paste; Escape stops."
                else:
                    shortcut_hint = "Shortcut unavailable. Choose a different shortcut or use the buttons."
            except (OSError, ValueError, error.DisplayError):
                shortcut_hint = "Global shortcut unavailable. You can still use the buttons."

        panel = ttk.Frame(root, padding=16)
        panel.pack(fill="both", expand=True)
        ttk.Label(panel, text="Transcription model").pack(anchor="w")
        self.engine_box = ttk.Combobox(panel, state="readonly", values=list(ENGINES.values()))
        self.engine_box.set(ENGINES[self.engine])
        self.engine_box.pack(fill="x", pady=(4, 10))
        self.engine_box.bind("<<ComboboxSelected>>", lambda _: self.settings_enabled(True))
        ttk.Label(panel, text="Spoken language (local model)").pack(anchor="w")
        self.language_box = ttk.Combobox(panel, state="readonly", values=list(LANGUAGES.values()))
        self.language_box.set(LANGUAGES[self.language])
        self.language_box.pack(fill="x", pady=(4, 10))
        ttk.Label(panel, text="ElevenLabs API key" + (" (saved)" if self.api_key else "")).pack(anchor="w")
        self.key_entry = ttk.Entry(panel, width=52, show="*")
        self.key_entry.pack(fill="x", pady=(4, 10))
        ttk.Label(panel, text="Start shortcut").pack(anchor="w", pady=(4, 0))
        self.short_entry = ttk.Entry(panel, textvariable=self.shortcut)
        self.short_entry.pack(fill="x", pady=4)
        if self.wayland or not self.keyboard:
            self.short_entry.state(["disabled"])
        self.hint = ttk.Label(panel, text=shortcut_hint, wraplength=430)
        self.hint.pack(anchor="w")
        self.save_button = ttk.Button(panel, text="Save settings", command=self.save)
        self.save_button.pack(anchor="w", pady=8)
        buttons = ttk.Frame(panel)
        buttons.pack(anchor="w", pady=8)
        self.record_button = ttk.Button(buttons, text="Start listening", command=self.toggle)
        self.record_button.pack(side="left")
        ttk.Button(buttons, text="Copy last transcript", command=self.copy_last).pack(side="left", padx=8)
        ttk.Label(panel, textvariable=self.status, wraplength=430).pack(anchor="w")
        self.settings_enabled(True)
        root.bind("<Escape>", lambda _: self.finish())
        root.after(40, self.poll)

    def save(self):
        engine = tuple(ENGINES)[self.engine_box.current()]
        language = tuple(LANGUAGES)[self.language_box.current()]
        key = (self.key_entry.get() or self.api_key) if engine == LIVE else self.api_key
        if engine == LIVE and not valid_key(key):
            self.status.set("Enter an ElevenLabs API key without spaces or line breaks.")
            return
        shortcut = self.shortcut.get().strip()
        old = self.keyboard.start if self.keyboard else None
        try:
            if self.keyboard and not self.keyboard.bind_start(self.keyboard.parse(shortcut)):
                self.status.set("That shortcut is already in use. Choose another.")
                return
            save_settings(key, shortcut, engine, language)
        except (OSError, ValueError) as exc:
            if self.keyboard and self.keyboard.start != old:
                if old:
                    self.keyboard.bind_start(old)
                else:
                    self.keyboard.ungrab(self.keyboard.start)
                    self.keyboard.start = None
            self.status.set(str(exc) if isinstance(exc, ValueError) else "Could not save settings.")
            return
        self.api_key, self.engine, self.language = key, engine, language
        if engine == LIVE:
            self.key_entry.delete(0, "end")
        if self.keyboard:
            self.hint.configure(text="X11: the shortcut starts live dictation. Pause to paste; Escape stops.")
        self.status.set("Settings saved.")

    def toggle(self):
        if self.session:
            self.finish()
        else:
            self.begin(False)

    def begin(self, global_start):
        if self.session:
            return
        if self.engine == LIVE and not self.api_key:
            self.root.deiconify()
            self.status.set("Save your ElevenLabs API key to start.")
            return
        local_assets = None
        if self.engine == LOCAL:
            try:
                local_assets = whisper_local.assets()
            except ValueError as exc:
                self.root.deiconify()
                self.status.set(str(exc))
                return
        target = self.keyboard.focus() if global_start else None
        if global_start and not self.keyboard.bind_escape():
            self.root.deiconify()
            self.status.set("Escape is unavailable. Use Start listening and Stop in this window.")
            return
        play_cue(True)  # Play before opening the microphone, not into the transcription.
        try:
            self.session = (whisper_local.LocalSession(*local_assets, self.language)
                            if local_assets else Session(self.api_key))
        except OSError:
            play_cue(False)
            if global_start:
                self.keyboard.release_escape()
            self.root.deiconify()
            self.status.set("Could not start the microphone. Check that parec is installed.")
            return
        self.target = target
        self.last = self.pending = ""
        self.pending_copied = self.idle_stop = False
        listening = "Listening locally…" if self.engine == LOCAL else "Listening…"
        self.status.set(f"{listening} Pause to paste; Escape stops." if self.target else
                        f"{listening} Pauses copy the transcript. Press Stop to end.")
        self.record_button.configure(text="Stop listening")
        self.settings_enabled(False)
        self.show_overlay()

    def show_overlay(self):
        bounds = self.keyboard.active_monitor() if self.keyboard else None
        left, top, width, _ = bounds or (0, 0, self.root.winfo_screenwidth(), self.root.winfo_screenheight())
        self.overlay = tk.Toplevel(self.root)
        self.overlay.withdraw()
        self.overlay.title("Just Talk — Recording")
        self.overlay.overrideredirect(True)
        self.overlay.attributes("-topmost", True)
        tk.Label(self.overlay, text="●  Recording", font=("TkDefaultFont", 11, "bold"), fg="white",
                 bg="#922323", padx=14, pady=6, takefocus=False).pack(fill="both", expand=True)
        self.overlay.update_idletasks()
        x = left + max(0, (width - self.overlay.winfo_reqwidth()) // 2)
        self.overlay.geometry(f"+{x}+{top + 56}")
        self.overlay.deiconify()
        self.overlay.lift()

    def hide_overlay(self):
        if self.overlay:
            self.overlay.destroy()
            self.overlay = None
            play_cue(False)

    def settings_enabled(self, enabled):
        for widget in (self.engine_box, self.language_box, self.save_button):
            widget.state(["!disabled" if enabled else "disabled"])
        local = enabled and self.engine_box.get() == ENGINES[LOCAL]
        self.language_box.state(["!disabled" if local else "disabled"])
        self.key_entry.state(["!disabled" if enabled and self.engine_box.get() == ENGINES[LIVE] else "disabled"])
        if self.keyboard:
            self.short_entry.state(["!disabled" if enabled else "disabled"])

    def finish(self, *, idle=False):
        if not self.session or self.finishing:
            return
        self.finishing = True
        self.idle_stop = idle
        self.session.stop(idle=idle)
        if self.keyboard:
            self.keyboard.release_escape()
        self.hide_overlay()
        self.record_button.state(["disabled"])
        if not idle:
            self.status.set("Finishing transcription…")

    def copy(self, text):
        try:
            if self.wayland:
                subprocess.run(["wl-copy", "--type", "text/plain;charset=utf-8"], input=text.encode(),
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True, timeout=3)
            else:
                self.root.clipboard_clear()
                self.root.clipboard_append(text)
            return True
        except (OSError, subprocess.SubprocessError, tk.TclError):
            return False

    def copy_last(self):
        self.status.set("Transcript copied." if self.last and self.copy(self.last) else
                        "Could not copy the last transcript." if self.last else "No transcript available yet.")

    def deliver(self, text):
        combined = join_text(self.last, text)
        chunk = combined[len(self.last):]
        self.last = combined
        if self.target and self.keyboard.focus() == self.target and self.copy(chunk):
            if self.keyboard.paste(self.target):
                return
        # Don't resume automatic pasting mid-session after losing a segment or target.
        self.target = None
        self.pending = join_text(self.pending, text)
        self.pending_copied = self.copy(self.pending)
        if not self.finishing:
            self.status.set("Listening… Text copied, not pasted." if self.pending_copied else
                            "Listening… Clipboard unavailable. Use Copy last transcript to retry.")

    def complete(self, note):
        if self.keyboard:
            self.keyboard.release_escape()
        self.hide_overlay()
        reason = f"Stopped after {IDLE_SECONDS} seconds of inactivity." if self.idle_stop else "Stopped."
        if note and (not self.idle_stop or self.engine == LOCAL):
            self.status.set(note)
            self.root.deiconify()
        elif not self.last:
            self.status.set(f"{reason} No speech recognized.")
        elif not self.pending:
            self.status.set(f"{reason} Transcript pasted.")
        elif self.pending_copied:
            self.status.set(f"{reason} Unpasted text is on the clipboard.")
        else:
            self.status.set(f"{reason} Clipboard unavailable. Use Copy last transcript to retry.")
        self.session = self.target = None
        self.finishing = False
        self.settings_enabled(True)
        self.record_button.configure(text="Start listening")
        self.record_button.state(["!disabled"])

    def poll(self):
        if self.keyboard:
            for action in self.keyboard.events():
                if action == "start":
                    self.begin(True)
                else:
                    self.finish()
        text = ""
        while self.session:
            try:
                event, data = self.session.events.get_nowait()
            except queue.Empty:
                break
            if event == "segment":
                text = join_text(text, data)
            elif event == "done":
                if text:
                    self.deliver(text)
                    text = ""
                self.complete(data)
        # Only the paid live service stops on inactivity; local dictation listens until stopped.
        if self.engine == LIVE and self.session and not self.finishing and self.session.idle():
            self.finish(idle=True)
        # Coalesce queued results so they don't overwrite each other's clipboard.
        if text:
            self.deliver(text)
        self.root.after(40, self.poll)

    def close(self):
        if self.session:
            if not messagebox.askyesno(TITLE, "Quit and discard pending dictation?", parent=self.root):
                return
            self.session.cancel()
            self.hide_overlay()
        if self.keyboard:
            self.keyboard.display.close()
        self.root.destroy()


def main():
    try:
        root = tk.Tk()
    except tk.TclError as exc:
        print(f"Just Talk needs a Linux graphical session (X11 or Wayland with XWayland): {exc}", file=sys.stderr)
        return 1
    App(root)
    root.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
