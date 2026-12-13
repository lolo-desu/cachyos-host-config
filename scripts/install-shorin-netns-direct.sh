#!/usr/bin/env bash
# Install pacman-safe shorin-proton-wrapper coexistence shims so --netns (pasta)
# sessions (e.g. Biubiu + Monster Hunter Wilds) get real DNS and direct physical
# NIC routing without disabling the host's Mihomo TUN / Fake-IP proxy.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$(cd "$SCRIPT_DIR/../shorin-netns-direct" && pwd)"

sudo install -d -m 755 /usr/local/lib/shorin-netns-direct/bin
sudo install -m 755 "$SRC_DIR/shorin-proton-wrapper" /usr/local/bin/shorin-proton-wrapper
sudo install -m 755 "$SRC_DIR/enter-mount-ns"        /usr/local/lib/shorin-netns-direct/enter-mount-ns
sudo install -m 755 "$SRC_DIR/pasta"                 /usr/local/lib/shorin-netns-direct/bin/pasta
sudo install -m 755 "$SRC_DIR/nsenter"               /usr/local/lib/shorin-netns-direct/bin/nsenter

echo "Installed shorin-netns-direct shims to /usr/local/bin/shorin-proton-wrapper and /usr/local/lib/shorin-netns-direct/"
echo "Remember to also add \"- 'PROCESS-NAME,pasta,DIRECT'\" at the top of rules: in /etc/mihomo/config.yaml as defense-in-depth."
