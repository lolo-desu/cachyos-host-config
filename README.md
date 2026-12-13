# cachyos-host-config

> **CachyOS (Arch Linux) Host Hardware, Hybrid-GPU & Gaming Configuration** for **NVIDIA GeForce RTX 5070 (Blackwell) + AMD Ryzen 5 9600X (Radeon 610M iGPU)** — covering deterministic GPU/DRM ordering, GDM & dual-monitor HiDPI layouts, AMD iGPU desktop app offload (`0 MiB` dGPU VRAM), `scx_lavd` Gaming scheduler + TCP BBR, Sunshine NVENC KMS streaming, keyboard hardware fixes, and Monster Hunter Wilds / `shorin-proton-wrapper` network namespace routing.
>
> **CachyOS（Arch Linux）宿主机硬件、双显卡分流与游戏/串流配置仓库**（NVIDIA RTX 5070 Blackwell + AMD Ryzen 5 9600X Radeon 610M 核显），涵盖显卡加载顺序与稳定性加固、GDM 与双屏旋转/缩放布局、桌面应用核显分流（`0 MiB` 独显显存占用）、`scx_lavd` 游戏调度器与 BBR、Sunshine NVENC KMS 串流、键盘 `hid_apple` 修复，以及《怪物猎人：荒野》与加速器 `pasta` 网络命名空间共存方案。

> [!NOTE]
> **Formerly `cachyos-pantheon-dotfiles`:** All **Pantheon 8** desktop customizations (Gala/Wingpanel/Notifications patches, GTK3/GTK4 CSS, `gala-kimpanel`, `gala-rounded-corners`, `wingpanel-tray`, `pantheon-clip`/`snip`/`pin`, icon theme, fontconfig, Fcitx5, Satty, and Arch + Debian portable installer) have been decoupled and consolidated into **[pantheon-plus](https://github.com/lolo-desu/pantheon-plus)**.
>
> **原 `cachyos-pantheon-dotfiles` 已解耦拆分**：所有 **Pantheon 8** 桌面定制（Gala/Wingpanel/Notifications 补丁、GTK CSS、核原生插件、小工具、图标主题、字体与输入法配置，支持 Arch 与 Debian）均已整合迁移至 **[pantheon-plus](https://github.com/lolo-desu/pantheon-plus)**；本仓库仅保留 CachyOS 宿主机硬件、双显卡、游戏与串流配置。

---

## Companion Repositories / 配套仓库

| Repository | Description |
| :--- | :--- |
| **[pantheon-plus](https://github.com/lolo-desu/pantheon-plus)** | Complete portable Pantheon 8 desktop customization suite (Arch & Debian) — Gala/Wingpanel plugins & patches, GTK4 utilities, icon theme, fontconfig, Fcitx5, and `gsettings` |
| **[agent-desktop](https://github.com/lolo-desu/agent-desktop)** | Isolated headless AI GUI desktop (`agent-gui` on Xvnc `:99` + Openbox + private session D-Bus) |
| **[cachyos-host-config](https://github.com/lolo-desu/cachyos-host-config)** | *(This repo)* CachyOS host hardware, RTX 5070 + Ryzen 9600X hybrid-GPU offload, GDM/monitors, `scx_lavd`, Sunshine, and gaming/netns setup |

---

## Host Hardware & Environment / 宿主机硬件环境

- **OS**: CachyOS (Arch Linux, `cachyos` kernel)
- **CPU / iGPU**: AMD Ryzen 5 9600X (integrated **Radeon 610M** — `/dev/dri/renderD129`, PCI `0000:10:00.0`)
- **dGPU**: NVIDIA GeForce RTX 5070 (Blackwell, `nvidia-open` — `/dev/dri/renderD128`, PCI `0000:01:00.0`)
- **Displays**:
  - Primary (`DP-1`): `SKY G27Q Pro` — `2560×1440 @ 200 Hz`, `1.25×` fractional scale
  - Secondary (`HDMI-2`): `RTK HDMI` — `2560×1600 @ 130 Hz`, `1.25×` fractional scale, `upside_down` rotation (`x=2048`)
- **Scheduler & Networking**: `scx_lavd` (`Gaming` mode) + `fq` + `tcp_bbr`
- **Streaming**: Sunshine (`capture = kms`, `encoder = nvenc`, `output_name = DP-1`)

---

## Repository Layout / 目录结构

```text
cachyos-host-config/
├── gdm/
│   ├── 00-display                          # GDM dconf display & scaling overrides
│   └── dconf-profile-gdm                   # GDM dconf profile (/etc/dconf/profile/gdm)
├── igpu-offload/
│   ├── README.md                           # Cross-GPU Wayland wl_shm offload guide
│   ├── discord-igpu & discord.desktop      # Discord (Electron) on AMD Radeon 610M iGPU
│   ├── firefox-igpu & firefox.desktop      # Firefox on AMD Radeon 610M iGPU
│   ├── firefox-user.js                     # Software WebRender wl_shm override for Firefox
│   └── qq-igpu & qq.desktop                # LinuxQQ (Electron) on AMD Radeon 610M iGPU
├── modprobe.d/
│   ├── hid_apple.conf                      # F1–F12 default mode for GS3104T-PRO (05ac:024f)
│   └── nvidia-fix.conf                     # RTX 5070 Blackwell stability + nvidia-drm before amdgpu
├── modules-load.d/
│   └── 99-tcp-bbr.conf                     # Load tcp_bbr kernel module at boot
├── oopz-app/                               # Standalone Electron 43 wrapper for OOPZ on AMD iGPU
│   ├── README.md
│   ├── install.sh
│   ├── main.js
│   ├── oopz
│   ├── oopz.desktop
│   └── package.json
├── scripts/
│   └── install-shorin-netns-direct.sh      # Pacman-safe installer for shorin-proton-wrapper netns shims
├── scx/
│   └── scx_loader.toml                     # scx_lavd Gaming CPU scheduler configuration
├── shorin-netns-direct/                    # Direct physical-NIC pasta/nsenter + Capcom policy routes
│   ├── apply-capcom-policy-routes
│   ├── enter-mount-ns
│   ├── mh-wilds-uu-launch
│   ├── nsenter
│   ├── pasta
│   ├── shorin-capcom-policy-routes.service
│   └── shorin-proton-wrapper
├── sunshine/
│   └── sunshine.conf                       # Sunshine KMS + NVENC streaming config (zero credentials)
├── sysctl/
│   ├── 99-cachyos-gaming-net.conf          # fq qdisc + BBR congestion control
│   └── 99-sunshine-ports.conf              # Reserve Moonlight/Sunshine ports from ephemeral allocation
├── udev/
│   └── 80-nvidia-pm-and-primary.rules      # Disable RTX 5070 D3cold + Mutter primary DRM tag
├── monitors.xml                            # Dual-monitor 200Hz DP-1 + upside_down HDMI-2 layout
├── LICENSE
└── README.md
```

---

## Highlights & Configurations / 核心配置说明

### 1. RTX 5070 Blackwell Stability & Deterministic GPU Ordering (`modprobe.d/nvidia-fix.conf`, `udev/80-nvidia-pm-and-primary.rules`)
- **Disable Dynamic D3 / D3cold**: Disables `NVreg_DynamicPowerManagement=0x00` and locks `power/control=on` + `d3cold_allowed=0` on the RTX 5070 (`01:00.0`), HDA audio (`01:00.1`), and PCIe root port (`00:01.1`) across `add|bind|change` events to prevent `NV_ERR_GPU_IN_FULLCHIP_RESET`.
- **Deterministic DRM Ordering**: Enforces `softdep amdgpu pre: nvidia-drm` and `options nvidia_drm modeset=1 fbdev=1` so the RTX 5070 always takes over `simpledrm` cleanly and gets `DP-1` / `HDMI-1` deterministically (preventing connector shifts that break `monitors.xml` and Sunshine `output_name = DP-1`).
- **Mutter Primary GPU Tag**: Applies `TAG+="mutter-device-preferred-primary"` strictly to the real NVIDIA `drm_minor` (excluding `simple-framebuffer`) so GDM and the Wayland compositor always bind to the RTX 5070.

### 2. GDM & Dual-Monitor Layout (`gdm/`, `monitors.xml`)
- **`monitors.xml`**: Live dual-monitor `1.25×` HiDPI layout with primary `DP-1` (`2560×1440 @ 200 Hz`) and secondary `HDMI-2` (`2560×1600 @ 130 Hz`, `upside_down` rotation at `x=2048`), plus fallback configurations for alternate connector mappings.
- **`gdm/00-display` & `gdm/dconf-profile-gdm`**: Disables the GDM screen magnifier and keeps clean scaling defaults on the login screen.

### 3. AMD Radeon 610M iGPU Offload (`igpu-offload/`, `oopz-app/`)
Offloads everyday desktop apps to the Ryzen 5 9600X integrated Radeon 610M (`/dev/dri/renderD129`), keeping **`0 MiB` NVIDIA RTX 5070 VRAM** consumed in the background while gaming:
- **`igpu-offload/`**: Native Wayland + Fcitx5 IME launchers and `.desktop` overrides for **Discord**, **Firefox**, and **QQ (LinuxQQ)** using `wl_shm` presentation (`--disable-gpu-compositing` / `gfx.webrender.software`) to avoid cross-GPU NVIDIA↔AMD `zwp_linux_dmabuf_v1` import errors while keeping Mesa/AMD acceleration on `renderD129`. See [`igpu-offload/README.md`](igpu-offload/README.md).
- **`oopz-app/`**: Minimal local `electron43` desktop wrapper for **OOPZ** (`web.oopz.cn`) pinned to the AMD Radeon 610M iGPU with WebRTC auto-permissions, background voice persistence, and Wayland/X11 auto-detection. See [`oopz-app/README.md`](oopz-app/README.md).

### 4. CPU Scheduler, Networking & Keyboard (`scx/`, `sysctl/`, `modules-load.d/`, `modprobe.d/hid_apple.conf`)
- **`scx/scx_loader.toml`**: Runs `scx_lavd` in `Gaming` mode via `scx_loader`.
- **`sysctl/99-cachyos-gaming-net.conf` & `modules-load.d/99-tcp-bbr.conf`**: Enables `fq` queuing discipline and `bbr` TCP congestion control at boot.
- **`modprobe.d/hid_apple.conf`**: Sets `options hid_apple fnmode=2` for mechanical keyboards exposing USB HID ID `05ac:024f` (e.g. **GS3104T-PRO**) so `F1`–`F12` act as standard function keys by default.

### 5. Sunshine NVENC + KMS Streaming (`sunshine/sunshine.conf`, `sysctl/99-sunshine-ports.conf`)
- Uses `capture = kms` and `encoder = nvenc` on `DP-1` for low-latency hardware streaming with zero Wayland portal friction (contains zero credentials or state files).
- Reserves ports `47984,47989-47990,47998-48010` via `net.ipv4.ip_local_reserved_ports` so ephemeral sockets never collide with Moonlight/Sunshine.

### 6. Shared Windows NTFS SteamLibrary & Monster Hunter Wilds Netns (`shorin-netns-direct/`, `scripts/install-shorin-netns-direct.sh`)
- **Proton-Safe `ntfs3` Mount (`/etc/fstab`)**: Mounts the shared Windows NVMe partition read-write with `uid=1000,gid=1000` and safe boot fallback (`nofail,x-systemd.device-timeout=5s`), symlinking `compatdata` and `shadercache` back onto native Linux Btrfs (`~/.local/share/Steam/steamapps/`).
- **Monster Hunter Wilds (`2246340`)**: Paired with `WE-Proton-Latest` and `PROTON_LOCAL_SHADER_CACHE=1 PROTON_DLSS_UPGRADE=1 VKD3D_DISABLE_EXTENSIONS=VK_EXT_descriptor_heap game-performance shorin-proton-wrapper %command%`.
- **Mihomo TUN / Fake-IP + Game Accelerator Coexistence (`shorin-netns-direct/`)**: Pacman-safe `pasta` / `nsenter` / `enter-mount-ns` shims + Capcom policy routing service so Windows game accelerators (e.g. Biubiu / UU) inside `shorin-proton-wrapper`'s `pasta` netns get direct physical-NIC routing (`pasta -o <physical-IPv4>`) and real public DNS (`223.5.5.5`, `119.29.29.29`) while the host's Mihomo TUN + Fake-IP proxy remains 100% active for all other apps.

---

## Installation / 安装与使用

### System Hardware & Tuning (requires `sudo`) / 系统级硬件与调优配置

```bash
git clone https://github.com/lolo-desu/cachyos-host-config.git
cd cachyos-host-config

# RTX 5070 Blackwell stability, GPU ordering, and keyboard Fn-key mode
sudo install -Dm644 modprobe.d/nvidia-fix.conf               /etc/modprobe.d/nvidia-fix.conf
sudo install -Dm644 modprobe.d/hid_apple.conf                /etc/modprobe.d/hid_apple.conf
sudo install -Dm644 udev/80-nvidia-pm-and-primary.rules      /etc/udev/rules.d/80-nvidia-pm-and-primary.rules

# GDM display profile
sudo install -Dm644 gdm/00-display                           /etc/dconf/db/gdm.d/00-display
sudo install -Dm644 gdm/dconf-profile-gdm                    /etc/dconf/profile/gdm
sudo dconf update

# CPU scheduler (scx_lavd), TCP BBR, and Sunshine port reservation
sudo install -Dm644 scx/scx_loader.toml                      /etc/scx_loader.toml
sudo install -Dm644 modules-load.d/99-tcp-bbr.conf           /etc/modules-load.d/99-tcp-bbr.conf
sudo install -Dm644 sysctl/99-cachyos-gaming-net.conf        /etc/sysctl.d/99-cachyos-gaming-net.conf
sudo install -Dm644 sysctl/99-sunshine-ports.conf            /etc/sysctl.d/99-sunshine-ports.conf
sudo sysctl --system

# Gaming netns shims (shorin-proton-wrapper + Mihomo coexistence)
./scripts/install-shorin-netns-direct.sh
```

> Rebuild your initramfs (e.g. `sudo mkinitcpio -P` or `sudo limine-mkinitcpio`) after updating `/etc/modprobe.d/` or `/etc/udev/rules.d/`.

### User Configs & AMD iGPU Offload / 用户级配置与核显分流

```bash
# Dual-monitor layout & Sunshine streaming config
install -Dm644 monitors.xml           ~/.config/monitors.xml
install -Dm644 sunshine/sunshine.conf ~/.config/sunshine/sunshine.conf

# AMD Radeon 610M iGPU offload launchers (Discord, Firefox, QQ)
install -Dm755 igpu-offload/discord-igpu    ~/.local/bin/discord-igpu
install -Dm644 igpu-offload/discord.desktop ~/.local/share/applications/discord.desktop
install -Dm755 igpu-offload/firefox-igpu    ~/.local/bin/firefox-igpu
install -Dm644 igpu-offload/firefox.desktop ~/.local/share/applications/firefox.desktop
install -Dm755 igpu-offload/qq-igpu         ~/.local/bin/qq-igpu
install -Dm644 igpu-offload/qq.desktop      ~/.local/share/applications/qq.desktop
# Copy igpu-offload/firefox-user.js into ~/.config/mozilla/firefox/<profile>/user.js

# OOPZ Electron 43 wrapper (AMD iGPU offload)
(cd oopz-app && ./install.sh)
```

---

## Verification / 效果验证

```bash
# Verify GPU power management & DRM primary tag
cat /sys/bus/pci/devices/0000:01:00.0/power/control
udevadm info -q property -n /dev/dri/card1 | grep mutter-device-preferred-primary

# Verify scx_lavd, TCP BBR, and Sunshine reserved ports
systemctl status scx_loader.service --no-pager
sysctl net.core.default_qdisc net.ipv4.tcp_congestion_control net.ipv4.ip_local_reserved_ports
```

---

## License

[MIT](LICENSE) © 2026 [lolo-desu](https://github.com/lolo-desu)
