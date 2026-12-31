#!/bin/bash
# Disable the saved CS35L45 DSP1 preload switches so alsa-restore does not
# load the speaker-protection firmware during boot. The firmware still loads
# normally on the first playback (and is protected by the DAPM power sequence).
# Run as root on the device, then reboot or run alsactl restore.
set -e
state=/var/lib/alsa/asound.state
[ -f "$state" ] || { echo "missing $state" >&2; exit 1; }
python3 - "$state" <<'PY'
import sys
from pathlib import Path
p = Path(sys.argv[1])
t = p.read_text()
for name in ("SPK1 DSP1 Preload Switch", "SPK2 DSP1 Preload Switch"):
    old = f"name '{name}'\n\t\tvalue true"
    new = f"name '{name}'\n\t\tvalue false"
    if old in t:
        t = t.replace(old, new, 1)
p.write_text(t)
PY
echo "DSP1 preload switches set to false in $state"
