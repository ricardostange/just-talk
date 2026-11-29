import importlib.util
from pathlib import Path
import queue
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
        with patch.object(module, "load_settings", return_value=("test-key", module.DEFAULT_SHORTCUT)):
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


if __name__ == "__main__":
    unittest.main()
