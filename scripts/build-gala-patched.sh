#!/usr/bin/env bash
set -euo pipefail

# Build and install patched Gala 8.6.2 binary into /usr/local/bin/gala
# matching Arch/CachyOS's gala 8.6.2-4.1 (Mutter 51) + custom fixes:
#   1. MultitaskingView mid-animation window-switch restack fix
#   2. Ignore unmapped/zero-sized Wayland windows in get_mru_window() + recalculate on window.shown
#   3. Load /usr/local/lib/gala/plugins overrides before /usr/lib/gala/plugins
#   4. Semi-skeuomorphic Pantheon 8 Alt+Tab WindowSwitcher (Plan D + Line 1): no bottom caption,
#      concentric 16px/8px recessed frosted dock track + raised 3D tactile keycap selected tile,
#      and 100% hollow pure-line double-rim window outline preview (0% interior fill)
#   5. Gala.Icon respects org.gnome.desktop.interface icon-theme (with live reload and "elementary"
#      fallback) via patched /usr/local/lib/gala/libgala.so.0 resolved through /usr/local/bin/gala's
#      RUNPATH, so Alt+Tab & Overview icons match Pantheon Dock without touching /usr/lib/libgala.so.0.
#
# Installs a user-level systemd drop-in for io.elementary.gala@wayland.service so it survives
# pacman upgrades and does NOT touch system /usr/lib/libgala.so.0 or interrupt the live Wayland session.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PATCH_OVERVIEW="${SCRIPT_DIR}/../patches/gala-multitaskingview-mid-animation-restack.patch"
PATCH_MRU_PLUGINS="${SCRIPT_DIR}/../patches/gala-mru-unmapped-and-local-plugins.patch"
PATCH_WINDOW_SWITCHER="${SCRIPT_DIR}/../patches/gala-windowswitcher-clean-concentric-xfce-preview.patch"
PATCH_ICON_THEME="${SCRIPT_DIR}/../patches/gala-icon-respect-user-theme.patch"
TAG="${GALA_TAG:-8.6.2}"
DROPIN_DIR="${HOME}/.config/systemd/user/io.elementary.gala@wayland.service.d"
DROPIN_FILE="${DROPIN_DIR}/fix-overview-switch.conf"

WORKDIR="$(mktemp -d)"
trap 'rm -rf "$WORKDIR"' EXIT

git clone --depth 1 https://gitlab.archlinux.org/archlinux/packaging/packages/gala.git "$WORKDIR/arch"
git clone --filter=blob:none https://github.com/elementary/gala.git "$WORKDIR/src"
git -C "$WORKDIR/src" checkout "$TAG"

# Apply the exact Arch/CachyOS 8.6.2-4.1 base patches (including Mutter 51 support)
git -C "$WORKDIR/src" cherry-pick -n \
  736331b205c8c02b333d4ba6d0310a5b33ff84fe \
  8d33bc9cecc19f260957d31618746faf11278921 \
  89e217eb1b1e17071520fc5d73573e73e6043495 \
  7aefbba6b7c35cc5b16efc8d5ea24bc2c6e682ea \
  0fa3daaa43ac8c832952d45acb558266d96bd3db
git -C "$WORKDIR/src" apply "$WORKDIR/arch/gala-fix-logout-crash.patch"
git -C "$WORKDIR/src" apply "$WORKDIR/arch/gala-mutter51.patch"

# Apply custom Gala fixes
git -C "$WORKDIR/src" apply "$PATCH_OVERVIEW"
git -C "$WORKDIR/src" apply "$PATCH_MRU_PLUGINS"
git -C "$WORKDIR/src" apply "$PATCH_WINDOW_SWITCHER"
git -C "$WORKDIR/src" apply "$PATCH_ICON_THEME"

# Configure with --prefix=/usr so PLUGINDIR (/usr/lib/gala/plugins) and LOCALEDIR (/usr/share/locale)
# match system Gala, then stage via --destdir so Meson strips build-tree RPATH and sets install_rpath.
meson setup "$WORKDIR/build" "$WORKDIR/src" \
  --prefix=/usr \
  --libexecdir=lib \
  --sbindir=bin \
  --buildtype=release \
  --auto-features=enabled \
  -Db_pie=true

meson compile -C "$WORKDIR/build"
meson install -C "$WORKDIR/build" --destdir "$WORKDIR/destdir"

BIN="$WORKDIR/destdir/usr/bin/gala"
LIB="$WORKDIR/destdir/usr/lib/libgala.so.0.0.0"

sudo install -Dm755 "$LIB" /usr/local/lib/gala/libgala.so.0.0.0
sudo ln -sfn libgala.so.0.0.0 /usr/local/lib/gala/libgala.so.0

if ldd -r /usr/local/lib/gala/libgala.so.0 2>&1 | grep -E "undefined|not found"; then
  echo "ERROR: Unresolved symbols or missing shared libraries in built libgala.so.0!" >&2
  exit 1
fi

if ldd -r "$BIN" 2>&1 | grep -E "undefined|not found"; then
  echo "ERROR: Unresolved symbols or missing shared libraries in built gala binary!" >&2
  exit 1
fi

if ! ldd "$BIN" | grep -q "libgala.so.0 => /usr/local/lib/gala/libgala.so.0"; then
  echo "ERROR: Built gala binary does not resolve libgala.so.0 from /usr/local/lib/gala/!" >&2
  ldd "$BIN" | grep libgala >&2 || true
  exit 1
fi

sudo install -Dm755 "$BIN" /usr/local/bin/gala

mkdir -p "$DROPIN_DIR"
cat > "$DROPIN_FILE" <<'EOF'
[Service]
ExecStart=
ExecStart=/usr/local/bin/gala
EOF

systemctl --user daemon-reload

echo "Installed /usr/local/bin/gala and systemd drop-in $DROPIN_FILE."
echo "NOTE: Gala was NOT restarted (restarting terminates Wayland). Re-login or reboot to activate."
