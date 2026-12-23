#!/bin/bash
# Run on the Y700 as root.  `y700-cam` must be the aarch64 static helper
# produced from y700-cam.c (see README.md).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"

if [ ! -x "$HERE/y700-cam" ]; then
	echo "missing static helper $HERE/y700-cam" >&2
	echo "build it with: aarch64-linux-gnu-gcc -O2 -static -o y700-cam y700-cam.c -lm" >&2
	exit 1
fi

install -m 0755 "$HERE/y700-cam" /usr/local/bin/y700-cam
install -m 0755 "$HERE/y700_camera.py" /usr/local/bin/y700-camera
install -m 0644 "$HERE/y700-camera.desktop" /usr/local/share/applications/y700-camera.desktop
command -v update-desktop-database >/dev/null 2>&1 &&
	update-desktop-database /usr/local/share/applications || true
echo "installed: y700-cam, y700-camera and Y700 相机 desktop entry"
