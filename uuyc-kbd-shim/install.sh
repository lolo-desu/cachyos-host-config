#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SHIM_DIR="/usr/local/lib/uuyc-kbd-shim"
SHIM_SO="${SHIM_DIR}/libuuyc_kbd_shim.so"
DROPIN_DIR="/etc/systemd/system/uuyc.service.d"
DROPIN_FILE="${DROPIN_DIR}/10-kbd-shim.conf"

echo "[uuyc-kbd-shim] Compiling ${SHIM_SO} ..."
sudo install -d -m 0755 "${SHIM_DIR}"
gcc -shared -fPIC -O2 -Wall -Wextra -Werror \
    $(pkg-config --cflags gio-2.0) \
    "${SCRIPT_DIR}/uuyc_kbd_shim.c" \
    -o "/tmp/libuuyc_kbd_shim.so" \
    -ldl -lpthread
sudo install -m 0755 -o root -g root "/tmp/libuuyc_kbd_shim.so" "${SHIM_SO}"
rm -f "/tmp/libuuyc_kbd_shim.so"

echo "[uuyc-kbd-shim] Installing systemd drop-in ${DROPIN_FILE} ..."
sudo install -d -m 0755 "${DROPIN_DIR}"
sudo install -m 0644 -o root -g root "${SCRIPT_DIR}/10-kbd-shim.conf" "${DROPIN_FILE}"
sudo systemctl daemon-reload

echo "[uuyc-kbd-shim] Installed. Restart uuyc.service when ready."
