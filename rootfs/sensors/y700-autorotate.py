#!/usr/bin/env python3
"""Y700 auto-rotate helper.

Mutter's own orientation manager does not manage the panel on this board
(PanelOrientationManaged=false, even when touch-mode is true). This helper
claims iio-sensor-proxy's accelerometer and applies the matching transform to
the built-in DSI-1 monitor through Mutter's DisplayConfig, while preserving
external monitors. It honours GNOME's orientation-lock GSetting.
"""
import sys
import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

IIO_NAME = "net.hadess.SensorProxy"
IIO_PATH = "/net/hadess/SensorProxy"
MUTTER_NAME = "org.gnome.Mutter.DisplayConfig"
MUTTER_PATH = "/org/gnome/Mutter/DisplayConfig"
MUTTER_IFACE = "org.gnome.Mutter.DisplayConfig"
TSCHEMA = "org.gnome.settings-daemon.peripherals.touchscreen"

ORIENT_TO_TRANSFORM = {
    "normal": 0,
    "left-up": 1,
    "bottom-up": 2,
    "right-up": 3,
}
DSI = "DSI-1"


def get_orientation(bus):
    try:
        r = bus.call_sync(
            IIO_NAME, IIO_PATH, "org.freedesktop.DBus.Properties", "Get",
            GLib.Variant("(ss)", (IIO_NAME, "AccelerometerOrientation")),
            None, Gio.DBusCallFlags.NONE, 3000, None)
        return r.unpack()[0]
    except Exception as exc:  # noqa: BLE001
        print("get orientation failed:", exc, file=sys.stderr)
        return None


def panel_managed(bus):
    try:
        r = bus.call_sync(
            MUTTER_NAME, MUTTER_PATH, "org.freedesktop.DBus.Properties", "Get",
            GLib.Variant("(ss)", (MUTTER_IFACE, "PanelOrientationManaged")),
            None, Gio.DBusCallFlags.NONE, 3000, None)
        return bool(r.unpack()[0])
    except Exception:
        return False


def get_state(bus):
    r = bus.call_sync(
        MUTTER_NAME, MUTTER_PATH, MUTTER_IFACE, "GetCurrentState",
        GLib.Variant("()", ()), None, Gio.DBusCallFlags.NONE, 5000, None)
    return r.unpack()


def apply_transform(bus, transform, log=print):
    serial, monitors, logical, _props = get_state(bus)
    modes = {}
    for mon in monitors:
        conn, mons, _mprops = mon
        conn = conn[0]
        for mode in mons:
            if mode[6].get("is-current"):
                modes[conn] = mode[0]
                break
    if DSI not in modes:
        log("no current DSI mode; skip")
        return False
    new_logical = []
    changed = False
    for lm in logical:
        x, y, scale, old_transform, primary, lmons, _lmprops = lm
        conns = [m[0] for m in lmons]
        new_transform = old_transform
        if DSI in conns:
            new_transform = transform
        if new_transform != old_transform:
            changed = True
        new_mons = [(c, modes[c], {}) for c in conns if c in modes]
        new_logical.append((x, y, scale, new_transform, primary, new_mons))
    if not changed:
        return True
    params = GLib.Variant("(uua(iiduba(ssa{sv}))a{sv})",
                          (serial, 1, new_logical, {}))
    try:
        bus.call_sync(
            MUTTER_NAME, MUTTER_PATH, MUTTER_IFACE, "ApplyMonitorsConfig",
            params, None, Gio.DBusCallFlags.NONE, 5000, None)
        log("applied DSI transform=%d" % transform)
        return True
    except Exception as exc:  # noqa: BLE001
        log("ApplyMonitorsConfig failed: %s" % exc)
        return False


class Helper:
    def __init__(self):
        self.sys = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)
        self.ses = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        self.settings = Gio.Settings.new(TSCHEMA)
        self.claimed = False
        self._last_state = None
        self.iio = Gio.DBusProxy.new_sync(
            self.sys, Gio.DBusProxyFlags.NONE, None,
            IIO_NAME, IIO_PATH, IIO_NAME, None)
        self.iio.connect("g-properties-changed", self.on_props)
        self.iio.connect("notify::g-name-owner", self.on_name_owner)
        self.settings.connect("changed::orientation-lock", self.on_lock)
        self.orientation = None

    def log(self, msg):
        print(msg, flush=True)

    def claim(self):
        try:
            self.iio.call_sync("ClaimAccelerometer", None,
                               Gio.DBusCallFlags.NONE, 5000, None)
            self.claimed = True
            self.log("claimed accelerometer")
        except Exception as exc:  # noqa: BLE001
            self.log("ClaimAccelerometer failed: %s" % exc)
            if "Not Authorized" in str(exc) or "AccessDenied" in str(exc):
                # gdm-greeter may not claim, but it can still read the
                # orientation that the greeter's Mutter has claimed.
                self.claimed = True
                self.log("claim not permitted; polling orientation")

    def retry_claim(self):
        if not self.claimed:
            self.claim()
            if self.claimed:
                self.orientation = get_orientation(self.sys)
                self.apply_current()
        return True

    def apply_current(self):
        if self.settings.get_boolean("orientation-lock"):
            self.log("orientation-lock=true; not rotating")
            return
        orientation = self.orientation or get_orientation(self.sys)
        if orientation is None or orientation == "undefined":
            self.log("orientation undefined; waiting")
            return
        transform = ORIENT_TO_TRANSFORM.get(orientation)
        if transform is None:
            self.log("unknown orientation %r" % orientation)
            return
        state = (orientation, transform)
        if state != self._last_state:
            self.log("orientation=%s -> transform=%d" % (orientation, transform))
            self._last_state = state
        apply_transform(self.ses, transform, self.log)

    def ensure_current(self):
        if not self.settings.get_boolean("orientation-lock"):
            fresh = get_orientation(self.sys)
            if fresh:
                self.orientation = fresh
            self.apply_current()
        return True

    def on_props(self, _proxy, changed, _invalidated):
        d = changed.unpack()
        if "HasAccelerometer" in d and d["HasAccelerometer"] and not self.claimed:
            self.claim()
        if "AccelerometerOrientation" in d:
            self.orientation = d["AccelerometerOrientation"]
            self.apply_current()

    def on_name_owner(self, proxy, _pspec):
        if proxy.get_name_owner() is None:
            self.claimed = False

    def on_lock(self, _settings, _key):
        if not self.settings.get_boolean("orientation-lock"):
            self.apply_current()

    def run(self):
        self.claim()
        GLib.timeout_add_seconds(2, self.retry_claim)
        GLib.timeout_add(50, self.ensure_current)
        self.orientation = get_orientation(self.sys)
        self.apply_current()
        GLib.MainLoop().run()


if __name__ == "__main__":
    Helper().run()
