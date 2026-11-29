import importlib.util
from pathlib import Path
import queue
import tempfile
import time
import tkinter as tk
import unittest
from unittest.mock import call, patch

from Xlib import X
from Xlib.ext import xtest

spec = importlib.util.spec_from_file_location("just_talk_app", Path(__file__).resolve().parents[1] / "linux/__main__.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class FakeSession:
    def __init__(self, key):
        assert key == "test-key"
        self.events = queue.SimpleQueue()
        self.stopped = self.expired = self.auto_stopped = False

    def idle(self):
        return self.expired

    def stop(self, *, idle=False):
        self.stopped = True
        self.auto_stopped = idle


class ContinuousDictationTest(unittest.TestCase):
    def test_indicator_multiple_pastes_focus_fallback_and_escape(self):
        cues = self.enterContext(patch.object(module, "play_cue"))
        root = tk.Tk()
        self.addCleanup(root.destroy)
        other = tk.Toplevel(root)
        field = tk.Entry(other, width=50)
        field.pack()
        with patch.object(module, "load_settings", return_value=("test-key", module.DEFAULT_SHORTCUT, module.LIVE, "auto")):
            app = module.App(root)
        self.addCleanup(app.keyboard.display.close)
        root.update()
        field.focus_force()
        root.update()
        self.assertIsNotNone(app.keyboard.focus())

        def tap(*keys):
            client = app.keyboard.display
            for action, names in ((X.KeyPress, keys), (X.KeyRelease, reversed(keys))):
                for name in names:
                    xtest.fake_input(client, action, app.keyboard.code(name))
            client.sync()

        def until(predicate):
            deadline = time.monotonic() + 2
            while not predicate() and time.monotonic() < deadline:
                root.update()
                time.sleep(0.01)
            self.assertTrue(predicate())

        with patch.object(module, "Session", FakeSession):
            tap("Control_L", "Shift_L", "F8")
            until(lambda: app.session is not None)
        session = app.session
        self.assertIsNotNone(app.overlay)
        self.assertEqual(len(app.overlay.winfo_children()), 1)
        self.assertIn("Recording", app.overlay.winfo_children()[0].cget("text"))
        self.assertTrue(app.overlay.winfo_ismapped())
        self.assertEqual(cues.call_args_list, [call(True)])
        session.events.put(("segment", "Primeira frase."))
        until(lambda: field.get() == "Primeira frase.")
        session.events.put(("segment", "Segunda frase."))
        until(lambda: field.get() == "Primeira frase. Segunda frase.")
        self.assertFalse(session.stopped)

        root.focus_force()
        root.update()
        session.events.put(("segment", "Não colar em outra janela."))
        until(lambda: bool(app.pending))
        self.assertEqual(root.clipboard_get(), "Não colar em outra janela.")
        tap("Escape")
        until(lambda: session.stopped)
        self.assertIsNone(app.overlay)
        session.events.put(("segment", "Última fala."))
        session.events.put(("done", ""))
        until(lambda: app.session is None)
        self.assertEqual(root.clipboard_get(), "Não colar em outra janela. Última fala.")
        self.assertEqual(field.get(), "Primeira frase. Segunda frase.")
        self.assertFalse(session.auto_stopped)
        self.assertEqual(cues.call_args_list, [call(True), call(False)])

        with patch.object(module, "Session", FakeSession):
            tap("Control_L", "Shift_L", "F8")
            until(lambda: app.session is not None)
        idle_session = app.session
        idle_session.expired = True
        until(lambda: idle_session.auto_stopped)
        self.assertIsNone(app.overlay)
        idle_session.events.put(("done", ""))
        until(lambda: app.session is None)
        self.assertIn("5 seconds of inactivity", app.status.get())
        self.assertEqual(cues.call_args_list, [call(True), call(False), call(True), call(False)])

    def test_select_local_without_a_key_and_persist(self):
        temp = self.enterContext(tempfile.TemporaryDirectory())
        self.enterContext(patch.object(module, "CONFIG", Path(temp) / "settings.json"))
        self.enterContext(patch.object(module, "play_cue"))
        root = tk.Tk()
        self.addCleanup(root.destroy)
        app = module.App(root)
        self.addCleanup(app.keyboard.display.close)
        try:
            self.assertEqual(app.engine, module.LIVE)
            app.engine_box.current(1)
            app.engine_box.event_generate("<<ComboboxSelected>>")
            root.update()
            self.assertTrue(app.key_entry.instate(["disabled"]))
            self.assertTrue(app.language_box.instate(["!disabled", "readonly"]))
            app.language_box.current(1)
            app.save()
            self.assertEqual(module.load_settings(), ("", module.DEFAULT_SHORTCUT, module.LOCAL, "pt"))
            self.assertEqual(module.CONFIG.stat().st_mode & 0o777, 0o600)
            with patch.object(module.whisper_local, "assets", side_effect=ValueError("No model")):
                app.begin(False)
                self.assertIsNone(app.session)
                self.assertEqual(app.status.get(), "No model")
            with patch.object(module, "Session") as live, patch.object(module.whisper_local, "assets",
                    return_value=("whisper-cli", Path("model"))), patch.object(module.whisper_local,
                    "LocalSession", return_value=FakeSession("test-key")) as local:
                app.begin(False)
                live.assert_not_called()
                local.assert_called_once_with("whisper-cli", Path("model"), "pt")
                self.assertIn("Listening locally", app.status.get())
                self.assertTrue(app.engine_box.instate(["disabled"]))
                # Local dictation has no inactivity cutoff; the fake session reports expired.
                app.session.expired = True
                for _ in range(12):
                    root.update()
                    time.sleep(0.01)
                self.assertFalse(app.session.stopped)
                self.assertIsNotNone(app.session)
                app.complete("")
                self.assertTrue(app.engine_box.instate(["!disabled", "readonly"]))
            app.engine_box.current(0)
            app.engine_box.event_generate("<<ComboboxSelected>>")
            app.key_entry.insert(0, "test-key")
            self.assertTrue(app.language_box.instate(["disabled"]))
            app.save()
            self.assertEqual(module.load_settings(), ("test-key", module.DEFAULT_SHORTCUT, module.LIVE, "pt"))
            app.engine_box.current(1)
            app.save()
            self.assertEqual(module.load_settings(), ("test-key", module.DEFAULT_SHORTCUT, module.LOCAL, "pt"))
        finally:
            app.hide_overlay()


if __name__ == "__main__":
    unittest.main()
