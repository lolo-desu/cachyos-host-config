#!/usr/bin/env bash
# Reproducible elementary OS Pantheon 8 (Gala / Wingpanel) gsettings setup
# Applies fonts, icon theme, single-tap Super overview, and 8 Win/Super shortcuts.

set -euo pipefail

ICON_THEME="${ICON_THEME:-elementary-pantheon-milo}"

has_schema() {
  gsettings list-schemas | grep -qx "$1"
}

echo "==> Applying system & Pantheon fonts..."
gsettings set org.gnome.desktop.interface font-name 'IBM Plex Sans 10'
gsettings set org.gnome.desktop.interface document-font-name 'IBM Plex Sans 10'
gsettings set org.gnome.desktop.interface monospace-font-name 'Maple Mono NF CN 10'
gsettings set org.gnome.desktop.wm.preferences titlebar-font 'IBM Plex Sans Bold 11'

if has_schema io.elementary.terminal.settings; then
  gsettings set io.elementary.terminal.settings font 'Maple Mono NF CN 10'
fi

if has_schema io.elementary.code.settings; then
  gsettings set io.elementary.code.settings font 'Maple Mono NF CN 10'
  gsettings set io.elementary.code.settings use-system-font true
fi

echo "==> Applying icon theme (${ICON_THEME})..."
gsettings set org.gnome.desktop.interface icon-theme "$ICON_THEME"

echo "==> Configuring single-tap Super -> Multitasking Overview & primary-only workspaces..."
if has_schema org.gnome.mutter; then
  gsettings set org.gnome.mutter overlay-key 'Super_L'
  gsettings set org.gnome.mutter workspaces-only-on-primary true
fi
if has_schema org.gnome.mutter.wayland; then
  # Keep Mutter's native auto HiDPI XWayland scaling (2x / 186 DPI on 1.25x fractional displays)
  # for razor-sharp Fcitx5 ClassicUI text; cursor positioning is fixed by scripts/build-fcitx5-xwayland-scale.sh
  gsettings set org.gnome.mutter.wayland xwayland-scaling-factor 0.0
fi
if has_schema io.elementary.desktop.wm.behavior; then
  gsettings set io.elementary.desktop.wm.behavior overlay-action \
    'dbus-send --session --dest=org.pantheon.gala --print-reply /org/pantheon/gala org.pantheon.gala.PerformAction int32:1'
fi

echo "==> Clearing Super+Space input-source conflict..."
gsettings set org.gnome.desktop.wm.keybindings switch-input-source "[]"
gsettings set org.gnome.desktop.wm.keybindings switch-input-source-backward "[]"

echo "==> Applying built-in Super shortcuts (Q / W / E / Space)..."
# 1. Super+Q -> Close Window
gsettings set org.gnome.desktop.wm.keybindings close "['<Super>q', '<Alt>F4']"

# 2. Super+W -> Web Browser
gsettings set org.gnome.settings-daemon.plugins.media-keys www "['<Super>w', 'XF86WWW']"
gsettings set org.gnome.settings-daemon.plugins.media-keys www-static "[]"

# 3. Super+E -> Files (Home)
gsettings set org.gnome.settings-daemon.plugins.media-keys home "['<Super>e', 'XF86Explorer']"
gsettings set org.gnome.settings-daemon.plugins.media-keys home-static "[]"

# 4. Super+Space -> Applications Menu
gsettings set org.gnome.desktop.wm.keybindings panel-main-menu "[]"
if has_schema io.elementary.desktop.wm.keybindings; then
  gsettings set io.elementary.desktop.wm.keybindings panel-main-menu "['<Super>space', '<Alt>F2']"
fi
if has_schema io.elementary.desktop.wm.behavior; then
  gsettings set io.elementary.desktop.wm.behavior panel-main-menu-action \
    'gdbus call --session --dest org.elementary.wingpanel --object-path /org/elementary/wingpanel --method org.gtk.Actions.Activate toggle-indicator "[<'\''app-launcher'\''>]" "{}"'
fi

echo "==> Configuring Workspace (Super+1..9), Dock (Super+F1..F9), and New Workspace (Super+~)..."
# Clear <Super>F1 conflict from Help media key
gsettings set org.gnome.settings-daemon.plugins.media-keys help "[]"

# Rebind Dock slots 1..9 to Super+F1..F9 (schema defines launch-dock-1..9)
# Small delay avoids async ShellKeyGrabber race in io.elementary.dock
if has_schema io.elementary.dock.keybindings; then
  for i in $(seq 1 9); do
    gsettings set io.elementary.dock.keybindings "launch-dock-${i}" "['<Super>F${i}']"
    sleep 0.1
  done
fi

# Clear GNOME Shell <Super>1..9 bindings if schema is installed
if has_schema org.gnome.shell.keybindings; then
  for i in $(seq 1 9); do
    gsettings set org.gnome.shell.keybindings "switch-to-application-${i}" "[]"
  done
fi

# Bind Super+1..9 -> Virtual Workspaces 1..9
for i in $(seq 1 9); do
  gsettings set org.gnome.desktop.wm.keybindings "switch-to-workspace-${i}" "['<Super>${i}']"
done

# Free Super+grave (~) from switch-group (keep Alt+Above_Tab for same-app window switching)
gsettings set org.gnome.desktop.wm.keybindings switch-group "['<Alt>Above_Tab']"
gsettings set org.gnome.desktop.wm.keybindings switch-group-backward "['<Shift><Alt>Above_Tab']"

# Bind Super+grave (~) -> New Workspace (trailing dynamic workspace)
# Set in both org.gnome (active in Mutter 51) and io.elementary (Switchboard UI parity)
gsettings set org.gnome.desktop.wm.keybindings switch-to-workspace-last "['<Super>grave', '<Super>End', '<Super>0']"
if has_schema io.elementary.desktop.wm.keybindings; then
  gsettings set io.elementary.desktop.wm.keybindings switch-to-workspace-last "['<Super>grave', '<Super>End', '<Super>0']"
fi

echo "==> Applying custom Super shortcuts (T / Return / V / Shift+S)..."
CUSTOM_BASE="/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings"
gsettings set org.gnome.settings-daemon.plugins.media-keys custom-keybindings "[
  '${CUSTOM_BASE}/custom0/',
  '${CUSTOM_BASE}/custom1/',
  '${CUSTOM_BASE}/custom2/',
  '${CUSTOM_BASE}/custom3/'
]"

set_custom() {
  local idx="$1" name="$2" binding="$3" command="$4"
  local schema="org.gnome.settings-daemon.plugins.media-keys.custom-keybinding:${CUSTOM_BASE}/custom${idx}/"
  gsettings set "$schema" name "$name"
  gsettings set "$schema" binding "$binding"
  gsettings set "$schema" command "$command"
}

# 5. Super+T -> Terminal
set_custom 0 'Terminal (Super+T)' '<Super>t' 'io.elementary.terminal'
# 6. Super+Return -> Terminal
set_custom 1 'Terminal (Super+Enter)' '<Super>Return' 'io.elementary.terminal'
# 7. Super+V -> Clipboard Manager (from lolo-desu/pantheon-tools)
set_custom 2 'Clipboard Manager' '<Super>v' "${HOME}/.local/bin/pantheon-clip-ui"
# 8. Super+Shift+S -> Snipaste Screenshot (from lolo-desu/pantheon-tools)
set_custom 3 'Snipaste Screenshot' '<Super><Shift>s' "${HOME}/.local/bin/pantheon-snip"

echo "==> Done! Active summary:"
printf '  font-name:       %s\n' "$(gsettings get org.gnome.desktop.interface font-name)"
printf '  monospace-font:  %s\n' "$(gsettings get org.gnome.desktop.interface monospace-font-name)"
printf '  titlebar-font:   %s\n' "$(gsettings get org.gnome.desktop.wm.preferences titlebar-font)"
printf '  icon-theme:      %s\n' "$(gsettings get org.gnome.desktop.interface icon-theme)"
if has_schema org.gnome.mutter; then
  printf '  workspaces-only-on-primary: %s\n' "$(gsettings get org.gnome.mutter workspaces-only-on-primary)"
fi
if has_schema org.gnome.mutter.wayland; then
  printf '  xwayland-scaling-factor:    %s\n' "$(gsettings get org.gnome.mutter.wayland xwayland-scaling-factor)"
fi
if has_schema io.elementary.desktop.wm.behavior; then
  printf '  overlay-action:  %s\n' "$(gsettings get io.elementary.desktop.wm.behavior overlay-action)"
fi
printf '  close:           %s\n' "$(gsettings get org.gnome.desktop.wm.keybindings close)"
printf '  www:             %s\n' "$(gsettings get org.gnome.settings-daemon.plugins.media-keys www)"
printf '  home:            %s\n' "$(gsettings get org.gnome.settings-daemon.plugins.media-keys home)"
if has_schema io.elementary.desktop.wm.keybindings; then
  printf '  panel-main-menu: %s\n' "$(gsettings get io.elementary.desktop.wm.keybindings panel-main-menu)"
  printf '  workspace-last:  %s\n' "$(gsettings get io.elementary.desktop.wm.keybindings switch-to-workspace-last)"
fi
printf '  workspace-1..9:  %s .. %s\n' \
  "$(gsettings get org.gnome.desktop.wm.keybindings switch-to-workspace-1)" \
  "$(gsettings get org.gnome.desktop.wm.keybindings switch-to-workspace-9)"
if has_schema io.elementary.dock.keybindings; then
  printf '  dock-1..9:       %s .. %s\n' \
    "$(gsettings get io.elementary.dock.keybindings launch-dock-1)" \
    "$(gsettings get io.elementary.dock.keybindings launch-dock-9)"
fi
