#!/usr/bin/env python3
"""Y700 backlight idle/off and power-key toggle daemon.

This deliberately does NOT suspend the system.  It turns only the display
backlight off after IDLE_TIMEOUT seconds without input, turns it back on on
any input, and uses the PMIC power key as an on/off toggle while awake.
GNOME SessionManager idle inhibitors (video playback, presentations,
meetings) suppress the idle timer; GNOME's own idle dim/blank is disabled so
this daemon is the single owner of screen blanking.

The PMIC power key is a real evdev device only after CONFIG_POWER_RESET_QCOM_PON
and CONFIG_INPUT_PM8941_PWRKEY are built in.  logind's HandlePowerKey is set to
ignore so it does not power off/suspend on a short press.
"""
import glob
import os
import pwd
import select
import struct
import subprocess
import sys
import time
from pathlib import Path

BL = Path("/sys/class/backlight/ktz8866-backlight")
DPMS = Path("/sys/class/drm/card0/card0-DSI-1/dpms")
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
INHIBIT_POLL_INTERVAL = 2.0
INHIBIT_FLAG_IDLE = 8
GDBUS = "/usr/bin/gdbus"
GSETTINGS = "/usr/bin/gsettings"
SETPRIV = "/usr/bin/setpriv"
ENV = "/usr/bin/env"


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


def read_dpms():
    try:
        return DPMS.read_text().strip()
    except OSError:
        return ""


def write_sysfs(path, value):
    try:
        Path(path).write_text(str(value) + "\n")
        return True
    except OSError as exc:
        log(f"write {path}={value} failed: {exc}")
        return False


def gnome_idle_inhibited():
    """Return True if a GNOME session holds an idle inhibitor (flag 8).

    The daemon runs as root, so each user session bus is queried after
    dropping to that uid with setpriv (the user bus rejects a root client;
    setpriv avoids the PAM session logs runuser would create every poll).
    Chrome/video players,
    presentation and meeting apps register this GNOME SessionManager
    inhibitor while they need the screen to stay awake.  Errors or missing
    sessions mean "not inhibited" so the normal idle timer still works.
    """
    if not os.path.exists(GDBUS) or not os.path.exists(SETPRIV):
        return False
    for bus in sorted(glob.glob("/run/user/*/bus")):
        uid_text = bus.split("/")[-2]
        if not uid_text.isdigit() or int(uid_text) == 0:
            continue
        try:
            pw = pwd.getpwuid(int(uid_text))
        except KeyError:
            continue
        runtime = f"/run/user/{uid_text}"
        cmd = [
            SETPRIV,
            f"--reuid={pw.pw_uid}",
            f"--regid={pw.pw_gid}",
            "--init-groups",
            "--",
            ENV,
            f"HOME={pw.pw_dir}",
            f"XDG_RUNTIME_DIR={runtime}",
            f"DBUS_SESSION_BUS_ADDRESS=unix:path={bus}",
            GDBUS, "call", "--session",
            "--dest", "org.gnome.SessionManager",
            "--object-path", "/org/gnome/SessionManager",
            "--method", "org.gnome.SessionManager.IsInhibited",
            str(INHIBIT_FLAG_IDLE),
        ]
        try:
            result = subprocess.run(
                cmd,
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                text=True,
                timeout=1.5,
            )
        except (OSError, subprocess.TimeoutExpired):
            continue
        if result.returncode == 0 and "(true,)" in result.stdout:
            return True
    return False


def should_blank_idle(idle_timeout, screen_off, idle_inhibited, idle_seconds):
    """Only the idle timer, and never while GNOME reports an idle inhibitor."""
    return bool(idle_timeout and not screen_off and not idle_inhibited
                and idle_seconds >= idle_timeout)


def gdm_greeter_lock_enabled(pw, runtime, bus):
    """Return True unless the greeter explicitly has screensaver locking off.

    Driving org.gnome.ScreenSaver.SetActive(true) on a GDM greeter with
    lock-enabled=true locks the login UI; SetActive(false) does not restore
    it.  The Y700 greeter dconf defaults set lock-enabled=false so the
    screensaver can blank DPMS without locking.  If that setting is missing
    or cannot be queried, treat the greeter as unsafe and use only the
    backlight fallback.
    """
    if not os.path.exists(GSETTINGS):
        return True
    cmd = [
        SETPRIV,
        f"--reuid={pw.pw_uid}",
        f"--regid={pw.pw_gid}",
        "--init-groups",
        "--",
        ENV,
        f"HOME={pw.pw_dir}",
        f"XDG_RUNTIME_DIR={runtime}",
        "XDG_CONFIG_HOME=/var/lib/gdm3/seat0/config",
        "XDG_STATE_HOME=/var/lib/gdm3/seat0/state",
        f"DBUS_SESSION_BUS_ADDRESS=unix:path={bus}",
        GSETTINGS, "get", "org.gnome.desktop.screensaver", "lock-enabled",
    ]
    try:
        result = subprocess.run(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            timeout=1.5,
        )
    except (OSError, subprocess.TimeoutExpired):
        return True
    return result.returncode != 0 or "true" in result.stdout


def gdm_only_sessions():
    """Return True when the only non-root GNOME sessions are GDM greeters."""
    has_gdm = False
    for bus in sorted(glob.glob("/run/user/*/bus")):
        uid_text = bus.split("/")[-2]
        if not uid_text.isdigit() or int(uid_text) == 0:
            continue
        try:
            pw = pwd.getpwuid(int(uid_text))
        except KeyError:
            continue
        if not pw.pw_name.startswith("gdm"):
            return False
        has_gdm = True
    return has_gdm


def gnome_screensaver_set(active):
    """Set org.gnome.ScreenSaver active (True = blank) for every user session.

    With the screen saver active gnome-shell puts its screen shield up and
    mutter turns the outputs off (DPMS Off): the display controller and DSI
    link runtime-suspend and the DSI PLL is gated.  SetActive(false) turns
    them back on.  This is what makes the power-key/idle blank actually stop
    the video pipeline; writing only the backlight's bl_power leaves DPMS On
    and the DSI PLL running.

    Returns True if at least one session accepted the call.  With no GNOME
    session (or on errors) the caller still has the bl_power fallback.
    """
    if not os.path.exists(GDBUS) or not os.path.exists(SETPRIV):
        return False
    ok = False
    for bus in sorted(glob.glob("/run/user/*/bus")):
        uid_text = bus.split("/")[-2]
        if not uid_text.isdigit() or int(uid_text) == 0:
            continue
        try:
            pw = pwd.getpwuid(int(uid_text))
        except KeyError:
            continue
        runtime = f"/run/user/{uid_text}"
        is_gdm = pw.pw_name.startswith("gdm")
        if is_gdm and gdm_greeter_lock_enabled(pw, runtime, bus):
            # Greeter locking is enabled (or could not be checked).  Do not
            # risk leaving the login UI behind a screen shield.
            continue
        env_args = [
            ENV,
            f"HOME={pw.pw_dir}",
            f"XDG_RUNTIME_DIR={runtime}",
            f"DBUS_SESSION_BUS_ADDRESS=unix:path={bus}",
        ]
        if is_gdm:
            env_args += [
                "XDG_CONFIG_HOME=/var/lib/gdm3/seat0/config",
                "XDG_STATE_HOME=/var/lib/gdm3/seat0/state",
            ]
        cmd = [
            SETPRIV,
            f"--reuid={pw.pw_uid}",
            f"--regid={pw.pw_gid}",
            "--init-groups",
            "--",
            *env_args,
            GDBUS, "call", "--session",
            "--dest", "org.gnome.ScreenSaver",
            "--object-path", "/org/gnome/ScreenSaver",
            "--method", "org.gnome.ScreenSaver.SetActive",
            "true" if active else "false",
        ]
        try:
            result = subprocess.run(
                cmd,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=1.5,
            )
        except (OSError, subprocess.TimeoutExpired):
            continue
        if result.returncode == 0:
            ok = True
    return ok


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
    idle_inhibited = False
    last_inhibit_poll = 0.0
    greeter_dpms = (screen_off and read_dpms() == "Off"
                    and gdm_only_sessions())
    log(f"started idle_timeout={idle_timeout}s bl_power={read_bl_power()} "
        f"brightness={read_brightness()} suspend_count={last_suspend}")

    def set_screen_off(off):
        nonlocal screen_off, saved_brightness, greeter_dpms
        if off:
            if read_bl_power() == 0:
                write_sysfs(BL / "bl_power", 1)
            if gnome_screensaver_set(True):
                log("gnome screen saver active (DPMS off)")
                if gdm_only_sessions():
                    greeter_dpms = True
            screen_off = True
            log("screen off")
        else:
            if greeter_dpms and gdm_only_sessions():
                # GDM's greeter can leave the login dialog area black after
                # its ScreenSaver has blanked DPMS, even with lock-enabled
                # disabled.  Restart the display manager while the panel is
                # still blank, then bring the new greeter up and only then
                # restore the backlight.  Calling SetActive(false) on the old
                # greeter first makes the panel flash bright -> black -> bright.
                log("restarting gdm to restore greeter UI after DPMS off")
                try:
                    subprocess.run(["systemctl", "restart", "gdm"],
                                   timeout=20, check=False)
                    time.sleep(1.5)
                except (OSError, subprocess.TimeoutExpired) as exc:
                    log(f"gdm restart failed: {exc}")
                if gnome_screensaver_set(False):
                    log("gnome screen saver inactive")
                greeter_dpms = False
            elif gnome_screensaver_set(False):
                log("gnome screen saver inactive")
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
        if now - last_inhibit_poll >= INHIBIT_POLL_INTERVAL:
            inhibited = gnome_idle_inhibited()
            if inhibited != idle_inhibited:
                log("idle inhibitor ON (screen stay-awake)" if inhibited
                    else "idle inhibitor off")
            idle_inhibited = inhibited
            last_inhibit_poll = now
            if idle_inhibited:
                # Keep the idle counter fresh; after the inhibitor clears
                # the user gets a full idle_timeout again.
                last_activity = now

        suspend_count = read_int(SUSPEND_STATS, 0)
        if suspend_count != last_suspend:
            last_suspend = suspend_count
            last_activity = now
            log(f"resume detected (success={suspend_count}); forcing screen on")
            # Set the ignore window *after* the screen-on sequence: the
            # ScreenSaver D-Bus calls can take >2 s, and the wake power-key
            # event is only handled on the next loop iteration.  Starting the
            # window before that let the stale event toggle the freshly lit
            # screen back off ("bright once then black").
            set_screen_off(False)
            ignore_power_until = time.monotonic() + IGNORE_POWER_AFTER_RESUME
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
                ev_sec, ev_usec, etype, code, value = struct.unpack_from(
                    EVENT_FMT, data, off)
                if etype == EV_SYN:
                    continue
                if etype == EV_KEY and code == KEY_POWER:
                    if value == 1:
                        last_activity = now
                        # The power key that woke the SoC has an evdev
                        # timestamp from while the system was still in
                        # s2idle (resume takes ~0.8 s).  If it is handled
                        # before the suspend_stats increment is visible, the
                        # old "ignore after resume" window does not apply
                        # yet and this stale event toggles the just-lit
                        # screen off ("flashes once then black").  Judge by
                        # the event's own timestamp instead of loop timing.
                        # evdev timestamps are CLOCK_REALTIME on this
                        # kernel (verified: 1.798e9 == time.time(), while
                        # time.monotonic() is ~1323).  Comparing them with
                        # time.monotonic() silently made ev_age huge negative
                        # and the stale-key rule never fired.
                        ev_age = time.time() - (ev_sec + ev_usec / 1e6)
                        if ev_age > 0.5:
                            log(f"ignoring stale power key (age={ev_age:.2f}s)")
                        elif now < ignore_power_until:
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

        if should_blank_idle(idle_timeout, screen_off, idle_inhibited,
                             now - last_activity):
            set_screen_off(True)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
