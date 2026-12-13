# cachyos-pantheon-dotfiles

> **CachyOS (Arch Linux) + NVIDIA RTX 5070 + elementary OS Pantheon 8 (Wayland / Gala / Wingpanel)** desktop dotfiles, fontconfig, GTK 4.24 Wingpanel Bluetooth indicator fix, Sunshine NVENC streaming, hardware fixes, and reproducible `Super` keybindings.
>
> **CachyOS (Arch Linux) + NVIDIA RTX 5070 + elementary OS Pantheon 8 (Wayland / Gala / Wingpanel)** 桌面环境配置文件集合，包含中英字体与等宽 Nerd Font 渲染、GTK 4.24 顶栏蓝牙图标修复、Sunshine NVENC 串流、F1–F12 键盘修复以及可复现的 Pantheon 快捷键脚本。

---

## Companion Repositories / 配套仓库

This dotfiles repo is part of a 4-repository Pantheon 8 on CachyOS suite:

| Repository | Description |
| :--- | :--- |
| **[pantheon-icons-plus](https://github.com/lolo-desu/pantheon-icons-plus)** | Custom `elementary-pantheon-milo` icon theme extending elementary icons for third-party Linux/Wayland apps |
| **[pantheon-tools](https://github.com/lolo-desu/pantheon-tools)** | Native Wayland helper tools for Pantheon 8 (`pantheon-snip` Snipaste-style screenshot tool & `pantheon-clip-ui` clipboard manager) |
| **[agent-desktop](https://github.com/lolo-desu/agent-desktop)** | Desktop automation & AI agent integration for Wayland / Pantheon |
| **[cachyos-pantheon-dotfiles](https://github.com/lolo-desu/cachyos-pantheon-dotfiles)** | *(This repo)* System & user dotfiles, fontconfig, GTK 4.24 CSS workaround, Sunshine, kernel module tweaks, and `gsettings` script |

---

## Environment / 运行环境

- **OS**: CachyOS (Arch Linux, `cachyos` kernel)
- **Desktop**: elementary OS Pantheon 8 (Wayland, `gala` 8.6+, `wingpanel` 8.0+)
- **GPU**: NVIDIA GeForce RTX 5070 (NVENC + KMS capture)
- **IME**: Fcitx5 (`classicui`)
- **Screenshot Annotator**: Satty (`wl-copy`)

---

## Repository Layout / 目录结构

```text
.
├── fcitx5/
│   ├── classicui.conf              # Fcitx5 ClassicUI font & elementary-pantheon light/dark theme
│   ├── quickphrase.conf            # Disable Super+grave QuickPhrase trigger (frees Win+~ for New Workspace)
│   └── ibus-xwayland-scale/        # Fcitx5 module addon: HiDPI 2x XWayland + pixel-exact IBus cursor tracking
├── fontconfig/
│   └── fonts.conf                  # IBM Plex Sans SC + Maple Mono NF CN + BlexMono Nerd Font
├── gtk-4.0/
│   └── gtk.css                     # GTK 4.24+ Wingpanel Bluetooth / Night Light / Mic icon fix
├── modprobe.d/
│   └── hid_apple.conf              # F1–F12 default mode for GS3104T-PRO (05ac:024f) keyboards
├── satty/
│   └── config.toml                 # Wayland screenshot annotator configuration
├── scripts/
│   ├── apply-pantheon-settings.sh      # Reproducible Pantheon gsettings (fonts, icon theme, Super keys)
│   └── install-shorin-netns-direct.sh  # Pacman-safe installer for shorin-proton-wrapper + Mihomo coexistence
├── shorin-netns-direct/                # Pacman-safe pasta/nsenter shims for direct physical NIC + real DNS in netns
├── sunshine/
│   └── sunshine.conf               # Sunshine KMS + NVENC streaming config (zero credentials)
├── sysctl/
│   └── 99-sunshine-ports.conf      # Reserve Moonlight/Sunshine ports from ephemeral allocation
├── LICENSE
└── README.md
```

---

## Highlights & Fixes / 核心配置与问题修复

### 1. Typography & Fontconfig (`fontconfig/fonts.conf`)
- **UI / Sans-serif**: `IBM Plex Sans` + `IBM Plex Sans SC` (strict Simplified Chinese fallback — avoids unintended JP/KR/TC glyphs, maps `PingFang SC` / `Microsoft YaHei` / `微软雅黑` / `Hiragino Sans GB` / `WenQuanYi Micro Hei` cleanly to `IBM Plex Sans SC`).
- **Monospace / Terminal / Code**: `Maple Mono NF CN` + `BlexMono Nerd Font` + `IBM Plex Mono` + `Noto Color Emoji`.
- Required packages / 推荐安装字体：
  ```bash
  sudo pacman -S ttf-ibm-plex ttf-ibm-plex-sans-sc ttf-ibmplex-mono-nerd noto-fonts-cjk noto-fonts-emoji
  # Plus Maple Mono NF CN (from GitHub releases or AUR) into ~/.local/share/fonts/
  ```

### 2. GTK 4.24 Wingpanel Bluetooth / Night Light / Mic Icon Fix (`gtk-4.0/gtk.css`)
- **Problem / 原因**: GTK `4.24+` removed CSS `-gtk-icon-source` rendering on `GtkSpinner`. Pantheon 8's `wingpanel-indicator-bluetooth` (as well as Night Light and Sound microphone indicators) relies on `GtkSpinner` + `-gtk-icon-source`, causing invisible top-bar icons on rolling distros like CachyOS/Arch.
- **Fix / 修复**: Renders the exact embedded symbolic icons (`indicator-bluetooth-*-symbolic`, `indicator-night-light-*-symbolic`, `indicator-microphone-*-symbolic`) via CSS `background-image: -gtk-icontheme(...)` with `animation: none`.

### 2b. Pantheon 8 Volume OSD Blank Icon Fix (`patches/pantheon-notifications-libnotify-image-path.patch`, `scripts/build-pantheon-notifications.sh`)
- **Problem / 原因**: `io.elementary.notifications` (`8.1.2`) advertises Desktop Notifications `spec_version = "1.3"`. Starting with `libnotify 0.8.8+` (`0.8.9` on CachyOS/Arch), `Notify.Notification.update(..., icon)` puts the notification icon into `hints["image-path"]` and leaves `app_icon` empty (`""`) for spec `1.3` servers. `wingpanel-indicator-sound` sends the volume OSD via `libnotify`, but `Notifications.Server.send_confirmation()` only read `app_icon`, leaving a blank 48×48 gap on the left of the volume bar.
- **Fix / 修复**: Patches `src/DBus.vala` in `io.elementary.notifications` so `send_confirmation()` resolves `hints["image-path"]` (and legacy `image_path`) when present while keeping `app_icon` fallback for direct `gala-feedback` OSD callers, and installs the binary to `/usr/local/bin/io.elementary.notifications` (which Gala's `ManagedClient` automatically launches via `PATH` and survives `pacman -Syu`).

### 2c. Gala 8.6.2 Patched Binary & `libgala` (`patches/gala-multitaskingview-mid-animation-restack.patch`, `patches/gala-mru-unmapped-and-local-plugins.patch`, `patches/gala-windowswitcher-clean-concentric-xfce-preview.patch`, `patches/gala-icon-respect-user-theme.patch`, `scripts/build-gala-patched.sh`)
- **Overview Mid-Animation Switch Snap Fix**: Pressing `Super` opens `MultitaskingView` via a ~412 ms `SpringTimeline` (`GestureController.running == true`). Clicking another window before the opening animation finishes skips `start_progress()`, so `windows.sort()` never ran. The patch restacks in `WindowCloneContainer.commit_progress()` when closing (`!opened`), reorders existing `WindowClone` actors in-place via `set_child_at_index()`, and skips no-op `items_changed` emissions in `WindowListModel.sort()`.
- **Fullscreen Launch Dock/Panel 1-Frame Flash Fix & Local Plugin Override**: Skips minimized, hidden, and zero-sized unmapped Wayland windows in `InternalUtils.get_mru_window()`, triggers `workspace_hide_tracker.recalculate_all_workspaces()` on `Meta.Window.shown` in `PanelWindow`, and lets `PluginManager` load `/usr/local/lib/gala/plugins/*.so` overrides before `/usr/lib/gala/plugins/*.so` (enabling `pacman`-safe plugin overrides such as `libwingpanel-interface.so`).
- **Custom Alt+Tab WindowSwitcher (Plan D + Line 1)**: No bottom caption, concentric 16 px / 8 px recessed frosted track + raised 3D tactile keycap selected tile, and 100% hollow double-rim window outline preview (0% interior fill).
- **Custom Icon Theme in Alt+Tab & Overview (`gala-icon-respect-user-theme.patch`)**: Upstream `libgala` (`lib/Widgets/Icon.vala`) hardcodes `Gtk.IconTheme { theme_name = "elementary" }`. The patch reads `org.gnome.desktop.interface icon-theme` (with live reload + `"elementary"` fallback) and installs the patched library to `/usr/local/lib/gala/libgala.so.0` resolved via `/usr/local/bin/gala`'s `RUNPATH` (`/usr/local/lib/gala:/usr/lib/mutter-51`).
- **Deployment**: Installs `/usr/local/bin/gala` + `/usr/local/lib/gala/libgala.so.0` via a `pacman`-safe user systemd drop-in (`~/.config/systemd/user/io.elementary.gala@wayland.service.d/fix-overview-switch.conf`), taking effect on next login/reboot without touching `/usr/lib/libgala.so.0`.

### 2d. Wingpanel 8.0.4 Custom Icon Theme & Wayland Popover Focus Fix (`patches/wingpanel-respect-icon-theme.patch`, `patches/wingpanel-wayland-popover-focus.patch`, `scripts/build-wingpanel-patched.sh`)
- **Custom Icon Theme**: Upstream `io.elementary.wingpanel` (`src/Application.vala`) hardcodes `gtk_settings.gtk_icon_theme_name = "elementary"`, causing the Applications Menu (`libslingshot.so`) to ignore custom user icon themes (such as `elementary-pantheon-milo`). The patch syncs `gtk_settings.gtk_icon_theme_name` from `org.gnome.desktop.interface icon-theme` with live updates and `"elementary"` fallback.
- **Wayland `Super+Space` Popover Reliability & `:backdrop` Gray-Icon Fix**: Upstream Wingpanel 8.0.4-5.1 uses GTK4 `GtkPopover` with `autohide = true` and never calls `desktop_panel.focus()` when opening an indicator via shortcut. On Wayland (Mutter 51), opening via `Super+Space` without a fresh Wayland input serial on Wingpanel either fails `xdg_popup.grab` (silently dismissing the launcher) or leaves `PanelWindow` unfocused (`:backdrop`), dimming all `AppButton` icons via `button:backdrop { filter: opacity(0.5); }`. Backports upstream focus rework (`autohide = false`, `desktop_panel?.focus ()` on open, close on `FOCUSED` state loss and `Escape`, fix missing `indicator_open = false` on toggle-close, single-init guard in `command_line()`), paired with instant D-Bus `panel-main-menu-action` (`gdbus call ... toggle-indicator`) and `:backdrop` CSS safeguard in `gtk-4.0/gtk.css`.
- **Deployment**: Installs `/usr/local/bin/io.elementary.wingpanel` (`pacman`-safe; Gala's `ManagedClient` automatically prefers it via `PATH`).

### 3. Sunshine NVENC + KMS Streaming (`sunshine/sunshine.conf` & `sysctl/99-sunshine-ports.conf`)
- Uses `capture = kms` and `encoder = nvenc` on `DP-4` (RTX 5070 hardware encoding without Wayland portal friction; adjust `output_name` to match your primary monitor).
- `sysctl/99-sunshine-ports.conf` reserves ports `47984,47989-47990,47998-48010` via `net.ipv4.ip_local_reserved_ports` so Linux never allocates ephemeral sockets on top of Moonlight/Sunshine streaming ports.
- *Note*: `sunshine.conf` contains strictly display/encoder/capture parameters and zero credentials or `sunshine_state.json`.

### 4. Keyboard Fn-Key Mode Fix (`modprobe.d/hid_apple.conf`)
- Sets `options hid_apple fnmode=2` for mechanical keyboards exposing Apple USB HID ID `05ac:024f` (such as **GS3104T-PRO**), making `F1`–`F12` act as standard function keys by default and media keys with `Fn`.

### 5. Fcitx5 & Satty (`fcitx5/classicui.conf`, `fcitx5/quickphrase.conf`, `satty/config.toml`)
- **Fcitx5**: Horizontal candidate list, mouse-wheel paging, `IBM Plex Sans` fonts, Wayland fractional scaling enabled, paired with `elementary-pantheon` / `elementary-pantheon-dark` adaptive themes; `quickphrase.conf` disables the `Super+grave` QuickPhrase trigger (`TriggerKey=`) so `Super + ~` cleanly opens a new workspace.
- **Fcitx5 Razor-Sharp HiDPI + Pixel-Exact Cursor Positioning (`fcitx5/ibus-xwayland-scale/`, `scripts/build-fcitx5-xwayland-scale.sh`)**: On Mutter 51 / Gala without `zwp_input_method_v2`, Fcitx5 renders its ClassicUI candidate popup via XWayland (`XcbUI`) while receiving Wayland-logical cursor coordinates over `org.freedesktop.IBus`. Keeping `xwayland-scaling-factor = 0.0` (auto `2×` / `4096×2304` / `186 DPI` on `1.25×` fractional displays) gives razor-sharp HiDPI candidate text, whereas forcing `1.0` causes blurry upscaling; without coordinate mapping, `2×` XWayland halves the popup's `(x, y)` position (`fcitx/fcitx5#1711`). The `pacman`-safe `ibusxwaylandscale` Fcitx5 module addon tracks Wayland logical outputs (`zxdg_output_manager_v1`) and XWayland outputs (`xcb-randr`) dynamically and maps `ibus`-on-`wayland:` cursor rects per-output into XWayland coordinates right before ClassicUI positions the popup, achieving **both razor-sharp 2× HiDPI rendering and pixel-exact cursor tracking** on single and multi-monitor layouts.
- **Satty**: Rounded corners (`12px`), `arrow` initial tool, `wl-copy` integration, and instant copy-and-exit on `Enter` or right-click.

### 6. Pantheon `gsettings` & Custom `Super` Shortcuts (`scripts/apply-pantheon-settings.sh`)
Applies fonts (`IBM Plex Sans 10`, `Maple Mono NF CN 10`, titlebar, Terminal, Code), icon theme (`elementary-pantheon-milo`), single-tap `Super` -> Multitasking Overview, clears the `switch-input-source` `<Super>space` conflict, and sets all 8 `Super` shortcuts:

| Shortcut | Action | Command / Key |
| :--- | :--- | :--- |
| `Super` (tap) | Multitasking Overview | `gala.PerformAction int32:1` |
| `Super + Q` | Close Window | `wm.keybindings close` (`['<Super>q', '<Alt>F4']`) |
| `Super + W` | Web Browser | `media-keys www` |
| `Super + E` | Files (Home) | `media-keys home` |
| `Super + Space` | Applications Menu | `wingpanel --toggle-indicator=app-launcher` |
| `Super + T` | Terminal | `io.elementary.terminal` |
| `Super + Enter` | Terminal | `io.elementary.terminal` |
| `Super + V` | Clipboard Manager | `~/.local/bin/pantheon-clip-ui` *(from `pantheon-tools`)* |
| `Super + Shift + S` | Snipaste Screenshot | `~/.local/bin/pantheon-snip` *(from `pantheon-tools`)* |
| `Super + 1..9` | Switch Virtual Workspace 1–9 | `wm.keybindings switch-to-workspace-1..9` |
| `Super + F1..F9` | Launch / Switch Dock Apps 1–9 | `io.elementary.dock.keybindings launch-dock-1..9` |
| `Super + ~` | New Workspace | `switch-to-workspace-last` (`['<Super>grave', '<Super>End', '<Super>0']`) |

### 7. Shared Windows NTFS SteamLibrary + Proton Setup (`/mnt/win_d`)
- **Proton-Safe `ntfs3` Mount (`/etc/fstab`)**: Mounts the shared internal NVMe Windows D: partition read-write with `uid=1000,gid=1000` ownership and safe boot fallback (`nofail,x-systemd.device-timeout=5s`):
  ```fstab
  UUID=<NTFS_UUID> /mnt/win_d ntfs3 rw,uid=1000,gid=1000,dmask=0022,fmask=0022,iocharset=utf8,noatime,nofail,prealloc,x-systemd.device-timeout=5s 0 0
  ```
- **Valve Proton NTFS Fix**: Symlinks `/mnt/win_d/SteamLibrary/steamapps/{compatdata,shadercache}` to `~/.local/share/Steam/steamapps/{compatdata,shadercache}` so Wine/Proton prefixes and Vulkan shader caches always live on native Linux Btrfs (avoiding NTFS colon-filename and permission issues).
- **Monster Hunter Wilds (`2246340`) Launch Setup**: Paired with `WE-Proton Latest` (`CompatToolMapping` internal ID `WE-Proton-Latest`) and launch options `PROTON_LOCAL_SHADER_CACHE=1 PROTON_DLSS_UPGRADE=1 VKD3D_DISABLE_EXTENSIONS=VK_EXT_descriptor_heap game-performance shorin-proton-wrapper %command%`.

### 8. Mihomo TUN / Fake-IP + Game Accelerator (`shorin-proton-wrapper` `pasta` netns) Seamless Coexistence (`shorin-netns-direct/`, `scripts/install-shorin-netns-direct.sh`)
Allows running Windows game accelerators (e.g. **biubiu加速器**) and games (e.g. **Monster Hunter Wilds**) inside `shorin-proton-wrapper`'s isolated `pasta` network namespace with **real public DNS + direct physical-NIC routing** while keeping the host's Mihomo TUN + Fake-IP proxy 100% active for all other apps:
- **Direct Physical-NIC Bypass (`pasta -o <physical-IPv4>`)**: Auto-detects the active non-TUN IPv4 address from `ip -4 route show default table main` and passes `-o <ip>` to `pasta`. Local sockets bound to the physical NIC IP skip Mihomo's `auto-route` rule (`table 2022` / `Meta` TUN and `dns-hijack: any:53`) completely while preserving `pasta`'s gateway-to-host-loopback mapping (`SteamForward` on `127.0.0.1:57343`).
- **Private Mount-Namespace Real DNS (`enter-mount-ns` + `nsenter -m`)**: Runs the session keeper and every joining process (including Steam Linux Runtime `steamrt4` / Proton / Wine) inside a shared private mount namespace (`unshare -m --propagation slave`, zero extra parent PID) where `/etc/resolv.conf` points to real DNS (`223.5.5.5`, `119.29.29.29`, overridable via `SHORIN_NETNS_DNS`) and `/etc/nsswitch.conf` omits `resolve` (preventing `libnss_resolve` from querying host `systemd-resolved` -> Mihomo Fake-IP `198.18.0.2`). `shorin-proton-wrapper`'s built-in `pin_name_server_routes()` automatically pins `/32` host routes for both DNS servers around the accelerator's WinTUN adapter.
- **Zero Proxy Env Leak inside Netns**: Clears `http_proxy` / `https_proxy` / `all_proxy` only across the `pasta`/`nsenter` netns boundary so host-side `shorin-proton-wrapper --update` / `--install` still uses the host proxy.
- **Defense-in-Depth in Mihomo**: Adds `find-process-mode: strict` and `- 'PROCESS-NAME,pasta,DIRECT'` at the top of `rules:` in `/etc/mihomo/config.yaml` (no credentials or subscription URLs stored in this repo).

---

## Installation / 安装与使用

### User Configs / 用户级配置

```bash
git clone https://github.com/lolo-desu/cachyos-pantheon-dotfiles.git
cd cachyos-pantheon-dotfiles

install -Dm644 fontconfig/fonts.conf    ~/.config/fontconfig/fonts.conf
install -Dm644 gtk-4.0/gtk.css          ~/.config/gtk-4.0/gtk.css
install -Dm644 fcitx5/classicui.conf    ~/.config/fcitx5/conf/classicui.conf
install -Dm644 fcitx5/quickphrase.conf  ~/.config/fcitx5/conf/quickphrase.conf
install -Dm644 sunshine/sunshine.conf   ~/.config/sunshine/sunshine.conf
install -Dm644 satty/config.toml        ~/.config/satty/config.toml

fc-cache -fv
```

### System Configs / 系统级配置（可选，需 `sudo`）

```bash
# Reserve Moonlight/Sunshine ports
sudo install -Dm644 sysctl/99-sunshine-ports.conf /etc/sysctl.d/99-sunshine-ports.conf
sudo sysctl --system

# Fix F1–F12 default mode on GS3104T-PRO / 05ac:024f keyboards
sudo install -Dm644 modprobe.d/hid_apple.conf /etc/modprobe.d/hid_apple.conf
# Reload hid_apple or reboot (and rebuild initramfs if hid_apple is in initramfs)

# Install pacman-safe shorin-proton-wrapper + Mihomo TUN/Fake-IP coexistence shims
./scripts/install-shorin-netns-direct.sh
```

### Apply Pantheon `gsettings` / 应用 Pantheon 桌面与快捷键设置

```bash
chmod +x scripts/apply-pantheon-settings.sh
./scripts/apply-pantheon-settings.sh
```

> Tip: To use a different icon theme instead of `elementary-pantheon-milo`, run `ICON_THEME=elementary ./scripts/apply-pantheon-settings.sh`.

---

## Verification / 效果验证

```bash
fc-match "IBM Plex Sans"
fc-match "sans-serif:lang=zh-cn"
fc-match "monospace"
gsettings get io.elementary.desktop.wm.behavior overlay-action
sysctl net.ipv4.ip_local_reserved_ports
```

---

## License

[MIT](LICENSE) © 2026 [lolo-desu](https://github.com/lolo-desu)
