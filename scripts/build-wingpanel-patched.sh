#!/usr/bin/env bash
set -euo pipefail

# Build and install patched io.elementary.wingpanel 8.0.4 binary into /usr/local/bin/io.elementary.wingpanel
# matching Arch/CachyOS's wingpanel 8.0.4-5.1 (GTK4 + Mutter 51) + custom fix:
#   - Follow org.gnome.desktop.interface icon-theme (with live reload and "elementary" fallback)
#     instead of hardcoding gtk_settings.gtk_icon_theme_name = "elementary", so the Applications
#     Menu (libslingshot.so) and all Wingpanel indicators use the user's custom icon theme
#     (e.g. elementary-pantheon-milo) just like Pantheon Dock.
#
# Installed to /usr/local/bin/io.elementary.wingpanel (before /usr/bin in Gala's PATH), so it
# survives pacman upgrades without touching /usr/bin/io.elementary.wingpanel or /usr/lib/libwingpanel-9.so.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PATCH_ICON_THEME="${SCRIPT_DIR}/../patches/wingpanel-respect-icon-theme.patch"
PATCH_POPOVER_FOCUS="${SCRIPT_DIR}/../patches/wingpanel-wayland-popover-focus.patch"
TAG="${WINGPANEL_TAG:-8.0.4}"

WORKDIR="$(mktemp -d)"
trap 'rm -rf "$WORKDIR"' EXIT

git clone --depth 1 https://gitlab.archlinux.org/archlinux/packaging/packages/wingpanel.git "$WORKDIR/arch"
git clone --filter=blob:none https://github.com/elementary/wingpanel.git "$WORKDIR/src"
git -C "$WORKDIR/src" checkout "$TAG"

# Apply the exact Arch/CachyOS 8.0.4-5.1 base patches (Mutter 49/50/51 + GTK4 port)
git -C "$WORKDIR/src" cherry-pick -n \
  cd4852e3a28fa5b14dc2ea88810a4754d7e1d226 \
  1958f5d586bc947212c8822e47f22492d41e56d3 \
  8bc5eeb8f97c436494f744211046992d83a5e0b4 \
  8926c60ac819b12b45cca52ee59b63f7158ee403
git -C "$WORKDIR/src" apply -3 "$WORKDIR/arch/wingpanel-mutter51.patch"

# Apply custom fixes (icon theme + Wayland popover focus / Super+Space reliability)
git -C "$WORKDIR/src" apply "$PATCH_ICON_THEME"
git -C "$WORKDIR/src" apply "$PATCH_POPOVER_FOCUS"

# Configure with --prefix=/usr so indicator search dir (/usr/lib/wingpanel-9) and locale dir match system Wingpanel
meson setup "$WORKDIR/build" "$WORKDIR/src" \
  --prefix=/usr \
  --libexecdir=lib \
  --sbindir=bin \
  --buildtype=release \
  --auto-features=enabled \
  -Db_pie=true

meson compile -C "$WORKDIR/build"
meson install -C "$WORKDIR/build" --destdir "$WORKDIR/destdir"

BIN="$WORKDIR/destdir/usr/bin/io.elementary.wingpanel"
if ldd -r "$BIN" 2>&1 | grep -E "undefined|not found"; then
  echo "ERROR: Unresolved symbols or missing shared libraries in built wingpanel binary!" >&2
  exit 1
fi

sudo install -Dm755 "$BIN" /usr/local/bin/io.elementary.wingpanel
echo "Installed /usr/local/bin/io.elementary.wingpanel."
echo "Restart wingpanel (e.g. 'pkill -x io.elementary.wingpanel' — Gala respawns it automatically) to activate."
