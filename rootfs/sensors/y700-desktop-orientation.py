#!/usr/bin/python3
"""Remember the manual DSI-1 orientation used in Y700 desktop mode.

GNOME stops accelerometer-driven rotation when a physical keyboard/mouse is
attached (PanelOrientationManaged=false).  The orientation chosen by the user
in that mode is not reliably restored after logout/reboot, so this small user
service:

* waits until GNOME reports desktop mode (physical keyboard/mouse present and
  PanelOrientationManaged=false);
* restores the last manually chosen DSI-1 transform via Mutter DisplayConfig;
* watches for subsequent manual transform changes in desktop mode and saves
  them to ~/.config/y700/desktop-orientation.

It never rotates the panel while GNOME is managing the accelerometer, and it
does not touch orientation-lock: users can still explicitly lock rotation with
the GNOME switch/app.  ApplyMonitorsConfig uses method=1 (temporary) so the
helper does not rewrite GNOME's monitors.xml.
"""

from __future__ import annotations

import os
import sys
import time
from pathlib import Path

import gi

gi.require_version("Gio", "2.0")

from gi.repository import Gio, GLib  # noqa: E402

MUTTER_NAME = "org.gnome.Mutter.DisplayConfig"
MUTTER_PATH = "/org/gnome/Mutter/DisplayConfig"
MUTTER_IFACE = "org.gnome.Mutter.DisplayConfig"
TOUCHSCREEN_SCHEMA = "org.gnome.settings-daemon.peripherals.touchscreen"
DSI = "DSI-1"
POLL_SECONDS = 0.5
SETTLE_SECONDS = 1.5
KEY_A = 30

STATE_FILE = Path(GLib.get_user_config_dir()) / "y700" / "desktop-orientation"
INPUT_ROOT = Path(os.environ.get("Y700_INPUT_ROOT", "/sys/class/input"))


def _has_key_bit(capabilities: str, keycode: int) -> bool:
    """Decode the high-to-low hex words in /sys/class/input/*/capabilities/key."""
    try:
        words = [int(word, 16) for word in capabilities.split()]
    except ValueError:
        return False
    if not words:
        return False
    index = len(words) - 1 - (keycode // 64)
    return index >= 0 and bool(words[index] & (1 << (keycode % 64)))


def _has_pointer(capabilities: str) -> bool:
    try:
        words = [int(word, 16) for word in capabilities.split()]
    except ValueError:
        return False
    if not words:
        return False
    # REL_X=0 and REL_Y=1 are both in the lowest word.
    return bool(words[-1] & 0b11 == 0b11)


def desktop_input_present(root: Path = INPUT_ROOT) -> bool:
    """Return True when a physical typing keyboard or relative pointer exists."""
    for device in root.glob("input*"):
        try:
            key_caps = (device / "capabilities" / "key").read_text().strip()
        except OSError:
            key_caps = ""
        if key_caps and _has_key_bit(key_caps, KEY_A):
            return True
        try:
            rel_caps = (device / "capabilities" / "rel").read_text().strip()
        except OSError:
            rel_caps = ""
        if rel_caps and _has_pointer(rel_caps):
            return True
    return False


def load_saved(path: Path = STATE_FILE) -> int | None:
    try:
        value = int(path.read_text().strip())
    except (OSError, ValueError):
        return None
    return value if 0 <= value <= 3 else None


def save_transform(value: int, path: Path = STATE_FILE) -> None:
    if not 0 <= value <= 3:
        raise ValueError(f"invalid transform {value}")
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(f".{path.name}.tmp")
    temporary.write_text(f"{value}\n")
    os.replace(temporary, path)


def _get_state(bus: Gio.DBusConnection) -> tuple:
    reply = bus.call_sync(
        MUTTER_NAME,
        MUTTER_PATH,
        MUTTER_IFACE,
        "GetCurrentState",
        GLib.Variant("()", ()),
        None,
        Gio.DBusCallFlags.NONE,
        5000,
        None,
    )
    return reply.unpack()


def _panel_managed(bus: Gio.DBusConnection) -> bool:
    reply = bus.call_sync(
        MUTTER_NAME,
        MUTTER_PATH,
        "org.freedesktop.DBus.Properties",
        "Get",
        GLib.Variant("(ss)", (MUTTER_IFACE, "PanelOrientationManaged")),
        None,
        Gio.DBusCallFlags.NONE,
        3000,
        None,
    )
    return bool(reply.unpack()[0])


def _dsi_transform(state: tuple) -> int | None:
    _serial, _monitors, logical, _properties = state
    for _x, _y, _scale, transform, _primary, lmons, _lmprops in logical:
        if any(monitor[0] == DSI for monitor in lmons):
            return int(transform)
    return None


def _apply_transform(bus: Gio.DBusConnection, transform: int) -> bool:
    serial, monitors, logical, _properties = _get_state(bus)
    modes: dict[str, str] = {}
    for monitor in monitors:
        connector = monitor[0][0]
        for mode in monitor[1]:
            if mode[6].get("is-current"):
                modes[connector] = mode[0]
                break
    if DSI not in modes:
        return False

    new_logical = []
    changed = False
    for x, y, scale, old_transform, primary, lmons, _lmprops in logical:
        connectors = [monitor[0] for monitor in lmons]
        new_transform = transform if DSI in connectors else old_transform
        changed |= new_transform != old_transform
        new_monitors = [
            (connector, modes[connector], {})
            for connector in connectors
            if connector in modes
        ]
        new_logical.append(
            (x, y, scale, new_transform, primary, new_monitors)
        )
    if not changed:
        return True

    parameters = GLib.Variant(
        "(uua(iiduba(ssa{sv}))a{sv})",
        (serial, 1, new_logical, {}),
    )
    bus.call_sync(
        MUTTER_NAME,
        MUTTER_PATH,
        MUTTER_IFACE,
        "ApplyMonitorsConfig",
        parameters,
        None,
        Gio.DBusCallFlags.NONE,
        5000,
        None,
    )
    return True


class OrientationMemory:
    def __init__(self) -> None:
        self.bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        self.settings = Gio.Settings.new(TOUCHSCREEN_SCHEMA)
        self.saved = load_saved()
        self.armed = False
        self.last_transform: int | None = None
        self.settle_until = 0.0
        self.last_desktop = None
        self.last_error = None

    @staticmethod
    def log(message: str) -> None:
        print(f"y700-desktop-orientation: {message}", file=sys.stderr, flush=True)

    def _error(self, message: str) -> None:
        if message != self.last_error:
            self.log(message)
            self.last_error = message

    def _get_transform(self) -> int | None:
        return _dsi_transform(_get_state(self.bus))

    def tick(self) -> bool:
        try:
            locked = self.settings.get_boolean("orientation-lock")
            managed = _panel_managed(self.bus)
            input_present = desktop_input_present()
            desktop = (not locked) and (not managed) and input_present

            if desktop != self.last_desktop:
                self.log(
                    f"desktop_mode={desktop} "
                    f"(managed={managed} input={input_present} lock={locked})"
                )
                self.last_desktop = desktop

            if not desktop:
                self.armed = False
                self.last_error = None
                return True

            transform = self._get_transform()
            if transform is None:
                return True
            now = time.monotonic()

            if not self.armed:
                if self.saved is None:
                    self.saved = transform
                    save_transform(transform)
                    self.last_transform = transform
                    self.armed = True
                    self.log(f"saved initial desktop transform={transform}")
                    return True
                if transform != self.saved:
                    if _apply_transform(self.bus, self.saved):
                        self.settle_until = now + SETTLE_SECONDS
                        self.log(
                            f"restored desktop transform={self.saved} "
                            f"(was {transform})"
                        )
                    else:
                        self._error("no current DSI-1 mode; restore postponed")
                    return True
                self.last_transform = transform
                self.armed = True
                self.log(f"desktop transform already saved: {transform}")
                return True

            if now < self.settle_until:
                return True
            if transform != self.last_transform:
                self.saved = transform
                save_transform(transform)
                self.last_transform = transform
                self.log(f"manual desktop transform changed to {transform}; saved")
            self.last_error = None
        except Exception as exc:  # noqa: BLE001
            self.armed = False
            self._error(f"waiting for desktop session: {exc}")
        return True


def main() -> int:
    memory = OrientationMemory()
    GLib.timeout_add(int(POLL_SECONDS * 1000), memory.tick)
    memory.tick()
    GLib.MainLoop().run()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
