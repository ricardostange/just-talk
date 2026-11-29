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

from speech import Session

TITLE = "Just Talk"
DEFAULT_SHORTCUT = "Ctrl+Shift+F8"
CONFIG = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config") / "just-talk" / "settings.json"


def valid_key(key):
    return isinstance(key, str) and 0 < len(key) < 600 and all(32 < ord(c) < 127 for c in key)


def load_settings():
    try:
        data = json.loads(CONFIG.read_text(encoding="utf-8"))
        key = data.get("api_key")
        shortcut = data.get("shortcut")
        return (key if valid_key(key) else "", data.get("second_pass") is True,
                shortcut if isinstance(shortcut, str) else DEFAULT_SHORTCUT)
    except (OSError, ValueError, AttributeError):
        return "", False, DEFAULT_SHORTCUT


def save_settings(key, second_pass, shortcut):
    CONFIG.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    output = tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=CONFIG.parent, delete=False)
    temp = Path(output.name)  # NamedTemporaryFile is created with permissions 0600.
    try:
        with output:
            json.dump({"api_key": key, "second_pass": second_pass, "shortcut": shortcut}, output)
        temp.replace(CONFIG)
    finally:
        temp.unlink(missing_ok=True)


class App:
    def __init__(self, root):
        self.root = root
        root.title(TITLE)
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.session = self.overlay = self.overlay_preview = self.target = self.keyboard = None
        self.finishing = False
        self.last = ""
        self.api_key, self.saved_second_pass, shortcut = load_settings()
        self.wayland = bool(os.environ.get("WAYLAND_DISPLAY") or os.environ.get("XDG_SESSION_TYPE") == "wayland")
        self.shortcut = tk.StringVar(value=shortcut)
        self.second_pass = tk.BooleanVar(value=self.saved_second_pass)
        self.status = tk.StringVar(value="Save your ElevenLabs API key to start." if not self.api_key else "Ready.")

        shortcut_hint = "Wayland: use the buttons and paste manually."
        if not self.wayland:
            from Xlib import error
            from x11 import Keyboard
            try:
                self.keyboard = Keyboard()
                if self.keyboard.bind_start(self.keyboard.parse(shortcut)):
                    shortcut_hint = "X11: use the global shortcut; Escape finishes and pastes."
                else:
                    shortcut_hint = "Shortcut unavailable. Choose a different shortcut or use the buttons."
            except (OSError, ValueError, error.DisplayError):
                shortcut_hint = "Global shortcut unavailable. You can still use the buttons."

        panel = ttk.Frame(root, padding=16)
        panel.pack(fill="both", expand=True)
        ttk.Label(panel, text="ElevenLabs API key" + (" (saved)" if self.api_key else "")).pack(anchor="w")
        self.key_entry = ttk.Entry(panel, width=52, show="*")
        self.key_entry.pack(fill="x", pady=(4, 10))
        self.mode = ttk.Checkbutton(panel, text="Live preview + Scribe v3 second pass", variable=self.second_pass)
        self.mode.pack(anchor="w")
        ttk.Label(panel, text="Start shortcut").pack(anchor="w", pady=(10, 0))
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
        self.record_button = ttk.Button(buttons, text="Start recording", command=self.toggle)
        self.record_button.pack(side="left")
        ttk.Button(buttons, text="Copy last transcript", command=self.copy_last).pack(side="left", padx=8)
        ttk.Label(panel, textvariable=self.status, wraplength=430).pack(anchor="w")
        self.preview = tk.Text(panel, width=52, height=5, wrap="word", state="disabled")
        self.preview.pack(fill="both", expand=True, pady=(8, 0))
        root.bind("<Escape>", lambda _: self.finish(False))
        root.after(40, self.poll)

    def save(self):
        key = self.key_entry.get() or self.api_key
        if not valid_key(key):
            self.status.set("Enter an ElevenLabs API key without spaces or line breaks.")
            return
        shortcut = self.shortcut.get().strip()
        old = self.keyboard.start if self.keyboard else None
        try:
            if self.keyboard and not self.keyboard.bind_start(self.keyboard.parse(shortcut)):
                self.status.set("That shortcut is already in use. Choose another.")
                return
            save_settings(key, self.second_pass.get(), shortcut)
        except (OSError, ValueError) as exc:
            if self.keyboard and self.keyboard.start != old:
                if old:
                    self.keyboard.bind_start(old)
                else:
                    self.keyboard.ungrab(self.keyboard.start)
                    self.keyboard.start = None
            self.status.set(str(exc) if isinstance(exc, ValueError) else "Could not save settings.")
            return
        self.api_key = key
        self.saved_second_pass = self.second_pass.get()
        self.key_entry.delete(0, "end")
        if self.keyboard:
            self.hint.configure(text="X11: use the global shortcut; Escape finishes and pastes.")
        self.status.set("Settings saved.")

    def toggle(self):
        if self.session:
            self.finish(False)
        else:
            self.begin(False)

    def begin(self, global_start):
        if self.session:
            return
        if not self.api_key:
            self.root.deiconify()
            self.status.set("Save your ElevenLabs API key to start.")
            return
        if global_start and not self.keyboard.bind_escape():
            self.root.deiconify()
            self.status.set("Escape is unavailable. Use Start recording and Finish in this window.")
            return
        try:
            self.session = Session(self.api_key, self.saved_second_pass)
        except OSError:
            if global_start:
                self.keyboard.release_escape()
            self.root.deiconify()
            self.status.set("Could not start the microphone. Check that parec is installed.")
            return
        self.show_preview("")
        self.status.set("Listening… Press Escape to finish." if global_start else "Listening… Press Finish to copy the transcript.")
        self.record_button.configure(text="Finish recording")
        self.settings_enabled(False)
        if global_start:
            self.overlay = tk.Toplevel(self.root)
            self.overlay.overrideredirect(True)
            self.overlay.attributes("-topmost", True)
            width = 460
            x = max(0, (self.root.winfo_screenwidth() - width) // 2)
            y = max(0, self.root.winfo_screenheight() - 185)
            self.overlay.geometry(f"{width}x120+{x}+{y}")
            ttk.Label(self.overlay, textvariable=self.status, wraplength=440, padding=(10, 8)).pack(anchor="w")
            self.overlay_preview = tk.Text(self.overlay, wrap="word", state="disabled", takefocus=False)
            self.overlay_preview.pack(fill="both", expand=True, padx=10, pady=(0, 8))

    def show_preview(self, text):
        for widget in (self.preview, self.overlay_preview):
            if widget:
                widget.configure(state="normal")
                widget.delete("1.0", "end")
                widget.insert("1.0", text[-1400:])
                widget.see("end-1c")
                widget.configure(state="disabled")

    def settings_enabled(self, enabled):
        for widget in (self.key_entry, self.mode, self.save_button):
            widget.state(["!disabled" if enabled else "disabled"])
        if self.keyboard:
            self.short_entry.state(["!disabled" if enabled else "disabled"])

    def finish(self, global_finish):
        if not self.session or self.finishing:
            return
        self.target = self.keyboard.focus() if global_finish else None
        if self.keyboard:
            self.keyboard.release_escape()
        self.finishing = True
        self.session.stop()
        self.record_button.state(["disabled"])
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

    def complete(self, text, ok, note):
        if self.keyboard:
            self.keyboard.release_escape()
        if self.overlay:
            self.overlay.destroy()
            self.overlay = self.overlay_preview = None
        self.show_preview(text)
        copied = False
        if text:
            self.last = text
            copied = self.copy(text)
            if copied:
                pasted = bool(ok and self.target and self.keyboard.paste(self.target))
                status = "Transcript pasted." if pasted else "Transcript copied. Paste into the intended field."
            else:
                status = "Clipboard unavailable. Use Copy last transcript to retry."
        else:
            status = "No speech recognized." if not note else ""
        self.status.set(" ".join(filter(None, (note, status))))
        if not ok or (text and not copied):
            self.root.deiconify()
        self.session = self.target = None
        self.finishing = False
        self.settings_enabled(True)
        self.record_button.configure(text="Start recording")
        self.record_button.state(["!disabled"])

    def poll(self):
        if self.keyboard:
            for action in self.keyboard.events():
                if action == "start":
                    self.begin(True)
                else:
                    self.finish(True)
        while self.session:
            try:
                event, data = self.session.events.get_nowait()
            except queue.Empty:
                break
            if event == "done":
                self.complete(*data)
            elif event == "preview":
                self.show_preview(data)
            elif event == "status" and not self.finishing:
                self.status.set(data)
        self.root.after(40, self.poll)

    def close(self):
        if self.session:
            if not messagebox.askyesno(TITLE, "Quit and discard the current dictation?", parent=self.root):
                return
            self.session.stop()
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
