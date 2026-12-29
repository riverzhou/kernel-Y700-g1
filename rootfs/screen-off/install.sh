#!/bin/bash
# Run on the Y700 as root from the deployed rootfs/screen-off directory.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"

install -d -m 0755 /usr/local/libexec
install -d -m 0755 /usr/local/share/applications
install -d -m 0755 /usr/share/icons/hicolor/scalable/apps
install -d -m 0750 /etc/sudoers.d

install -m 0755 "$HERE/y700-screen-off-ctl" /usr/local/libexec/y700-screen-off-ctl
install -m 0755 "$HERE/y700-screen-off" /usr/local/bin/y700-screen-off
install -m 0644 "$HERE/y700-screen-off.desktop" /usr/local/share/applications/y700-screen-off.desktop
install -m 0644 "$HERE/y700-screen-off.svg" /usr/share/icons/hicolor/scalable/apps/y700-screen-off.svg

SUDOERS=/etc/sudoers.d/y700-screen-off
install -m 0440 "$HERE/y700-screen-off.sudoers" "$SUDOERS"
visudo -cf "$SUDOERS"

command -v update-desktop-database >/dev/null 2>&1 &&
	update-desktop-database /usr/local/share/applications || true
command -v gtk-update-icon-cache >/dev/null 2>&1 &&
	gtk-update-icon-cache -f -t /usr/share/icons/hicolor >/dev/null 2>&1 || true

echo "installed: y700-screen-off app, helper, desktop entry and sudoers rule"
