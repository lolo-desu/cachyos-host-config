#!/usr/bin/env bash
# Build and install the pacman-safe `ibusxwaylandscale` Fcitx5 module addon.
# Fixes fcitx/fcitx5#1711 on Mutter 51 / Gala Wayland fractional scaling while
# keeping XWayland at native HiDPI 2x (xwayland-scaling-factor = 0.0) for
# razor-sharp candidate text AND pixel-exact cursor positioning.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="${SCRIPT_DIR}/../fcitx5/ibus-xwayland-scale"
BUILD_DIR="$(mktemp -d /tmp/fcitx5-ibus-xwayland-scale.XXXXXX)"
trap 'rm -rf "$BUILD_DIR"' EXIT

echo "==> Generating xdg-output-unstable-v1 Wayland client protocol..."
wayland-scanner client-header \
  "${SRC_DIR}/xdg-output-unstable-v1.xml" \
  "${BUILD_DIR}/xdg-output-unstable-v1-client-protocol.h"
wayland-scanner private-code \
  "${SRC_DIR}/xdg-output-unstable-v1.xml" \
  "${BUILD_DIR}/xdg-output-unstable-v1-protocol.c"

echo "==> Compiling libibusxwaylandscale.so..."
gcc -O2 -fPIC -c \
  "${BUILD_DIR}/xdg-output-unstable-v1-protocol.c" \
  -o "${BUILD_DIR}/xdg-output-protocol.o" \
  $(pkg-config --cflags wayland-client)

g++ -std=c++20 -O2 -Wall -Wextra -fPIC -shared \
  -I"${BUILD_DIR}" \
  -I/usr/include/Fcitx5/Module \
  "${SRC_DIR}/ibusxwaylandscale.cpp" \
  "${BUILD_DIR}/xdg-output-protocol.o" \
  $(pkg-config --cflags --libs Fcitx5Core Fcitx5Utils xcb xcb-randr wayland-client) \
  -o "${BUILD_DIR}/libibusxwaylandscale.so"

echo "==> Installing to /usr/local/lib/fcitx5 and /usr/local/share/fcitx5/addon..."
sudo install -Dm755 "${BUILD_DIR}/libibusxwaylandscale.so" \
  /usr/local/lib/fcitx5/libibusxwaylandscale.so
sudo install -Dm644 "${SRC_DIR}/ibusxwaylandscale.conf" \
  /usr/local/share/fcitx5/addon/ibusxwaylandscale.conf

echo "==> Configuring FCITX_ADDON_DIRS for user session..."
mkdir -p "${HOME}/.config/environment.d"
cat << 'EOF' > "${HOME}/.config/environment.d/20-fcitx5-local-addons.conf"
# Load pacman-safe local Fcitx5 addons (e.g. libibusxwaylandscale.so) before /usr/lib/fcitx5
FCITX_ADDON_DIRS=/usr/local/lib/fcitx5:/usr/lib/fcitx5
EOF

if [[ -f "${HOME}/.config/autostart/org.fcitx.Fcitx5.desktop" ]]; then
  sed -i 's|^Exec=.*|Exec=env FCITX_ADDON_DIRS=/usr/local/lib/fcitx5:/usr/lib/fcitx5 /usr/bin/fcitx5|' \
    "${HOME}/.config/autostart/org.fcitx.Fcitx5.desktop"
fi

echo "==> Build and installation complete."
ls -la /usr/local/lib/fcitx5/libibusxwaylandscale.so /usr/local/share/fcitx5/addon/ibusxwaylandscale.conf
