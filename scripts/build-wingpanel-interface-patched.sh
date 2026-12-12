#!/usr/bin/env bash
set -euo pipefail

# Build and install patched Wingpanel 8.0.4 Gala plugin into /usr/local/lib/gala/plugins/libwingpanel-interface.so
# matching Arch/CachyOS's wingpanel 8.0.4-5.1 (Mutter 51) + no-fullscreen-flash fix.
#
# Installs ONLY to /usr/local/lib/gala/plugins/ so it survives pacman upgrades and does NOT
# touch pacman-owned /usr/lib/gala/plugins/libwingpanel-interface.so or interrupt live Gala.
# Loaded automatically with priority over /usr/lib/gala/plugins by patched /usr/local/bin/gala.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PATCH_FILE="${SCRIPT_DIR}/../patches/wingpanel-interface-no-fullscreen-flash.patch"
TAG="${WINGPANEL_TAG:-8.0.4}"

WORKDIR="$(mktemp -d)"
trap 'rm -rf "$WORKDIR"' EXIT

git clone --depth 1 https://gitlab.archlinux.org/archlinux/packaging/packages/wingpanel.git "$WORKDIR/arch"
git clone --filter=blob:none https://github.com/elementary/wingpanel.git "$WORKDIR/src"
git -C "$WORKDIR/src" checkout "$TAG"

# Apply the exact Arch/CachyOS 8.0.4-5.1 base patches (GTK4 + Mutter 49/50/51 support)
git -C "$WORKDIR/src" cherry-pick -n \
  cd4852e3a28fa5b14dc2ea88810a4754d7e1d226 \
  1958f5d586bc947212c8822e47f22492d41e56d3 \
  8bc5eeb8f97c436494f744211046992d83a5e0b4 \
  8926c60ac819b12b45cca52ee59b63f7158ee403
git -C "$WORKDIR/src" apply -3 "$WORKDIR/arch/wingpanel-mutter51.patch"

# Apply BackgroundManager no-fullscreen-flash fix
git -C "$WORKDIR/src" apply "$PATCH_FILE"

# Configure with --prefix=/usr and stage via --destdir so Meson strips build-tree RPATH
# and sets install_rpath (/usr/lib/mutter-51).
meson setup "$WORKDIR/build" "$WORKDIR/src" \
  --prefix=/usr \
  --libexecdir=lib \
  --sbindir=bin \
  --buildtype=release \
  --auto-features=enabled

meson compile -C "$WORKDIR/build"
meson install -C "$WORKDIR/build" --destdir "$WORKDIR/destdir"

PLUGIN="$WORKDIR/destdir/usr/lib/gala/plugins/libwingpanel-interface.so"
if ldd -r "$PLUGIN" 2>&1 | grep -iE "undefined|not found"; then
  echo "ERROR: Unresolved symbols or missing shared libraries in built libwingpanel-interface.so!" >&2
  exit 1
fi

sudo install -Dm755 "$PLUGIN" /usr/local/lib/gala/plugins/libwingpanel-interface.so

echo "Installed /usr/local/lib/gala/plugins/libwingpanel-interface.so (pacman-safe)."
echo "NOTE: Gala was NOT restarted (restarting terminates Wayland). Re-login or reboot to activate."
