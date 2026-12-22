#!/usr/bin/env python3
"""Y700 backlight idle/off and power-key toggle daemon.

This deliberately does NOT suspend the system.  It turns only the display
backlight off after IDLE_TIMEOUT seconds without input, turns it back on on
any input, and uses the PMIC power key as an on/off toggle while awake.

The PMIC power key is a real evdev device only after CONFIG_POWER_RESET_QCOM_PON
and CONFIG_INPUT_PM8941_PWRKEY are built in.  logind's HandlePowerKey is set to
ignore so it does not power off/suspend on a short press.
"""
import glob
import os
import select
import struct
import sys
import time
from pathlib import Path

BL = Path("/sys/class/backlight/ktz8866-backlight")
SUSPEND_STATS = Path("/sys/power/suspend_stats/success")
EVENT_FMT = "llHHi"  # struct input_event on 64-bit Linux
EVENT_SIZE = struct.calcsize(EVENT_FMT)
KEY_POWER = 116
EV_SYN = 0
EV_KEY = 1
EV_REL = 2
EV_ABS = 3
EV_SW = 5
IGNORE_POWER_AFTER_RESUME = 2.0
SCAN_INTERVAL = 2.0


def log(msg):
    print(time.strftime("%Y-%m-%d %H:%M:%S"), msg, flush=True)


def read_int(path, default=0):
    try:
        return int(Path(path).read_text().strip())
    except (OSError, ValueError):
        return default


def read_bl_power():
    return read_int(BL / "bl_power", 0)


def read_brightness():
    return read_int(BL / "brightness", 0)


def write_sysfs(path, value):
    try:
        Path(path).write_text(str(value) + "\n")
        return True
    except OSError as exc:
        log(f"write {path}={value} failed: {exc}")
        return False


def main():
    idle_timeout = int(os.environ.get("IDLE_TIMEOUT", "180"))
    if idle_timeout < 0:
        idle_timeout = 0
    last_activity = time.monotonic()
    saved_brightness = read_brightness() or 628
    screen_off = read_bl_power() != 0 or read_brightness() == 0
    last_suspend = read_int(SUSPEND_STATS, 0)
    ignore_power_until = 0.0
    last_power_toggle = -10.0
    last_scan = 0.0
    fds = {}  # fd -> path
    log(f"started idle_timeout={idle_timeout}s bl_power={read_bl_power()} "
        f"brightness={read_brightness()} suspend_count={last_suspend}")

    def set_screen_off(off):
        nonlocal screen_off, saved_brightness
        if off:
            if read_bl_power() == 0:
                write_sysfs(BL / "bl_power", 1)
            screen_off = True
            log("screen off")
        else:
            brightness = read_brightness()
            if brightness > 0:
                saved_brightness = brightness
            elif saved_brightness > 0:
                write_sysfs(BL / "brightness", saved_brightness)
            write_sysfs(BL / "bl_power", 0)
            screen_off = False
            log("screen on")

    def scan_devices():
        nonlocal last_scan
        now = time.monotonic()
        if now - last_scan < SCAN_INTERVAL and fds:
            return
        last_scan = now
        present = set(glob.glob("/dev/input/event*"))
        for path in present:
            if path in fds.values():
                continue
            try:
                fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
                fds[fd] = path
                log(f"opened {path}")
            except OSError:
                pass

    while True:
        if not BL.exists():
            time.sleep(1)
            continue

        scan_devices()
        try:
            readable, _, _ = select.select(list(fds), [], [], 0.5)
        except (OSError, ValueError):
            readable = []

        now = time.monotonic()
        suspend_count = read_int(SUSPEND_STATS, 0)
        if suspend_count != last_suspend:
            last_suspend = suspend_count
            last_activity = now
            ignore_power_until = now + IGNORE_POWER_AFTER_RESUME
            log(f"resume detected (success={suspend_count}); forcing screen on")
            set_screen_off(False)
            continue

        brightness = read_brightness()
        if brightness > 0:
            saved_brightness = brightness

        for fd in readable:
            try:
                data = os.read(fd, EVENT_SIZE * 64)
            except BlockingIOError:
                continue
            except OSError:
                data = b""
            if not data:
                path = fds.pop(fd, None)
                try:
                    os.close(fd)
                except OSError:
                    pass
                if path:
                    log(f"closed {path}")
                continue
            for off in range(0, len(data) - EVENT_SIZE + 1, EVENT_SIZE):
                _, _, etype, code, value = struct.unpack_from(EVENT_FMT, data, off)
                if etype == EV_SYN:
                    continue
                if etype == EV_KEY and code == KEY_POWER:
                    if value == 1:
                        last_activity = now
                        if now < ignore_power_until:
                            log("ignoring wake power key after resume")
                        elif now - last_power_toggle < 0.5:
                            log("debouncing repeated power key")
                        else:
                            last_power_toggle = now
                            set_screen_off(not screen_off)
                    continue
                if etype in (EV_KEY, EV_REL, EV_ABS, EV_SW):
                    last_activity = now
                    if screen_off:
                        set_screen_off(False)

        if idle_timeout and not screen_off and now - last_activity >= idle_timeout:
            set_screen_off(True)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
