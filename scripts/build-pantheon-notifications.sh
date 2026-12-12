#!/usr/bin/env bash
set -euo pipefail

# Build and install patched io.elementary.notifications 8.1.2 into /usr/local/bin
# Fixes blank OSD icons (Volume / Mic) caused by libnotify >= 0.8.8 sending
# notification icons in hints["image-path"] when spec_version >= 1.3.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PATCH_FILE="${SCRIPT_DIR}/../patches/pantheon-notifications-libnotify-image-path.patch"
TAG="${PANTHEON_NOTIFICATIONS_TAG:-8.1.2}"

WORKDIR="$(mktemp -d)"
trap 'rm -rf "$WORKDIR"' EXIT

git clone --depth 1 --branch "$TAG" https://github.com/elementary/notifications.git "$WORKDIR/src"
git -C "$WORKDIR/src" apply "$PATCH_FILE"

meson setup "$WORKDIR/build" "$WORKDIR/src" --prefix=/usr/local --buildtype=release
ninja -C "$WORKDIR/build" io.elementary.notifications

sudo install -Dm755 "$WORKDIR/build/io.elementary.notifications" /usr/local/bin/io.elementary.notifications
echo "Installed /usr/local/bin/io.elementary.notifications (Gala will respawn it automatically if restarted)."
