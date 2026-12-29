#!/bin/bash
# Run on the Y700 as root. Installs the user service for all local accounts.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"

install -d -m 0755 /usr/local/libexec
install -d -m 0755 /etc/systemd/user
install -d -m 0755 /etc/systemd/user/graphical-session.target.wants
install -m 0755 "$HERE/y700-desktop-orientation.py" /usr/local/libexec/y700-desktop-orientation
install -m 0644 "$HERE/y700-desktop-orientation.service" /etc/systemd/user/y700-desktop-orientation.service
ln -sfn /etc/systemd/user/y700-desktop-orientation.service \
	/etc/systemd/user/graphical-session.target.wants/y700-desktop-orientation.service

echo "installed: y700-desktop-orientation user service"
echo "current desktop session: run 'systemctl --user daemon-reload && systemctl --user start y700-desktop-orientation.service'"
