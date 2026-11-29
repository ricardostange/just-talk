import unittest

from Xlib import X, display
from Xlib.ext import xtest

from x11 import Keyboard


class KeyboardTests(unittest.TestCase):
    def test_grabs_and_focus_checked_paste(self):
        keyboard, other = Keyboard(), Keyboard()
        self.addCleanup(other.display.close)
        self.addCleanup(keyboard.display.close)
        client = display.Display()
        self.addCleanup(client.close)
        window = client.screen().root.create_window(0, 0, 80, 80, 0, X.CopyFromParent,
                                                    event_mask=X.KeyPressMask)
        window.map()
        window.set_input_focus(X.RevertToParent, X.CurrentTime)
        client.sync()

        shortcut = keyboard.parse("Ctrl+Shift+F8")
        self.assertTrue(keyboard.bind_start(shortcut))
        self.assertFalse(other.bind_start(shortcut))
        self.assertTrue(keyboard.bind_escape())

        def tap(*names):
            for action, combo in ((X.KeyPress, names), (X.KeyRelease, reversed(names))):
                for name in combo:
                    xtest.fake_input(client, action, keyboard.code(name))
            client.sync()

        tap("Caps_Lock")
        tap("Control_L", "Shift_L", "F8")
        tap("Escape")
        keyboard.display.sync()
        self.assertEqual(list(keyboard.events()), ["start", "finish"])
        keyboard.release_escape()
        tap("Caps_Lock")
        tap("Escape")
        keyboard.display.sync()
        self.assertEqual(list(keyboard.events()), [])
        self.assertEqual(keyboard.focus(), window.id)
        self.assertFalse(keyboard.paste(window.id + 1))
        while client.pending_events():
            client.next_event()
        self.assertTrue(keyboard.paste(window.id))
        client.sync()
        received = [client.next_event().detail for _ in range(client.pending_events())]
        self.assertEqual(received, [keyboard.code("Control_L"), keyboard.code("v")])


if __name__ == "__main__":
    unittest.main()
