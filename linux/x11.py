"""X11-only global shortcuts and focus-checked paste."""

import itertools
import re

from Xlib import X, XK, Xatom, display, error
from Xlib.ext import xtest

MODS = {"ctrl": X.ControlMask, "alt": X.Mod1Mask, "shift": X.ShiftMask,
        "win": X.Mod4Mask, "super": X.Mod4Mask}


class Keyboard:
    def __init__(self):
        self.display = display.Display()
        self.root = self.display.screen().root
        self.mapping = self.display.get_modifier_mapping()
        lock_keys = {self.code(key) for key in ("Caps_Lock", "Num_Lock", "Scroll_Lock")} - {0}
        masks = [1 << i for i, codes in enumerate(self.mapping) if lock_keys.intersection(codes)]
        self.locks = [sum(combo) for n in range(len(masks) + 1) for combo in itertools.combinations(masks, n)]
        self.start = self.escape = None

    def code(self, name):
        return self.display.keysym_to_keycode(XK.string_to_keysym(name))

    def parse(self, shortcut):
        parts = [part.strip().lower() for part in shortcut.split("+")]
        mods, key = 0, None
        for part in parts:
            if part in MODS and not (mods & MODS[part]):
                mods |= MODS[part]
            elif key is None and re.fullmatch(r"[a-z0-9]|space|f(?:[1-9]|1[0-9]|2[0-4])", part):
                key = part.upper() if part.startswith("f") and len(part) > 1 else part
            else:
                raise ValueError("Use a shortcut such as Ctrl+Alt+F8 or Ctrl+Shift+Space.")
        if not key or not mods or not self.code(key):
            raise ValueError("Choose a shortcut with a modifier and a key on your keyboard.")
        return self.code(key), mods

    def grab(self, shortcut):
        key, mods = shortcut
        errors = []
        for lock in self.locks:
            self.root.grab_key(key, mods | lock, False, X.GrabModeAsync, X.GrabModeAsync,
                               onerror=lambda err, req: errors.append(err) or True)
        self.display.sync()
        if errors:
            self.ungrab(shortcut)
            return False
        return True

    def ungrab(self, shortcut):
        if shortcut:
            key, mods = shortcut
            for lock in self.locks:
                self.root.ungrab_key(key, mods | lock)
            self.display.flush()

    def bind_start(self, shortcut):
        if shortcut == self.start:
            return True
        if not self.grab(shortcut):
            return False
        self.ungrab(self.start)
        self.start = shortcut
        return True

    def bind_escape(self):
        key = self.code("Escape")
        if key and self.grab((key, 0)):
            self.escape = key, 0
        return self.escape is not None

    def release_escape(self):
        self.ungrab(self.escape)
        self.escape = None

    def events(self):
        while self.display.pending_events():
            event = self.display.next_event()
            if event.type == X.KeyPress:
                # Ignore whichever lock modifiers are enabled for this keypress.
                chord = event.detail, event.state & 0xff & ~self.locks[-1]
                if chord == self.start:
                    yield "start"
                elif chord == self.escape:
                    yield "finish"

    def focus(self):
        window = self.display.get_input_focus().focus
        wid = getattr(window, "id", None)
        return wid if wid != self.root.id else None

    def active_monitor(self):
        try:
            monitors = self.root.xrandr_get_monitors().monitors
        except (AttributeError, error.XError):
            return None
        try:
            active = self.root.get_full_property(self.display.intern_atom("_NET_ACTIVE_WINDOW"), Xatom.WINDOW)
            window = (self.display.create_resource_object("window", int(active.value[0]))
                      if active and len(active.value) and active.value[0] else self.display.get_input_focus().focus)
            geometry = window.get_geometry()
            center = self.root.translate_coords(window, geometry.width // 2, geometry.height // 2)
            points = [(center.x, center.y)]
        except (AttributeError, error.XError):
            points = []
        pointer = self.root.query_pointer()
        points.append((pointer.root_x, pointer.root_y))
        for x, y in points:
            for monitor in monitors:
                width, height = monitor.width_in_pixels, monitor.height_in_pixels
                if monitor.x <= x < monitor.x + width and monitor.y <= y < monitor.y + height:
                    return monitor.x, monitor.y, width, height
        return None

    def paste(self, target):
        if not target or self.focus() != target or not self.display.has_extension("XTEST"):
            return False
        keys = self.display.query_keymap()
        modifiers = [code for i, codes in enumerate(self.mapping) if not ((1 << i) & self.locks[-1]) for code in codes]
        ctrl, v = self.code("Control_L"), self.code("v")
        if not ctrl or not v or any(keys[code // 8] & (1 << (code % 8))
                                    for code in [*modifiers, self.code("Escape"), v] if code):
            return False
        try:
            for action, code in ((X.KeyPress, ctrl), (X.KeyPress, v), (X.KeyRelease, v), (X.KeyRelease, ctrl)):
                xtest.fake_input(self.display, action, code)
            self.display.sync()
        except error.XError:
            return False
        return True
