# oopz-app — Electron 43 Wrapper for OOPZ (`web.oopz.cn`)

Clean, minimal local `electron43` desktop wrapper for **OOPZ** (`https://web.oopz.cn/?ch=oopzcn`) designed for hybrid-GPU Arch / CachyOS desktops running Pantheon 8 (Wayland / Gala).

## Highlights

- **AMD Radeon 610M iGPU Offload (`0 MiB` NVIDIA VRAM)**:
  - Pins EGL (`50_mesa.json`), GLX (`mesa`), Vulkan (`radeon_icd.json`), VA-API/VDPAU (`radeonsi`), and Chromium's DRM render node (`--render-node-override=/dev/dri/renderD129`, auto-detected by AMD vendor ID `0x1002`) strictly to the AMD iGPU.
  - Keeps hardware WebGL2 / WebGPU / `dart2wasm` + `skwasm` rendering smooth without consuming discrete RTX GPU VRAM while gaming.
- **Native Wayland + Fcitx5/Rime IME (Hybrid-GPU Safe)**:
  - Electron 43 removed `--ozone-platform-hint`; the launcher explicitly selects `--ozone-platform=wayland --disable-gpu-compositing --enable-wayland-ime --wayland-text-input-version=3` when `WAYLAND_DISPLAY` is active (and falls back cleanly to `--ozone-platform=x11` under X11 / headless tests).
  - `--disable-gpu-compositing` presents Wayland frames via `wl_shm` to prevent cross-GPU `zwp_linux_dmabuf_v1` import aborts when Gala runs on NVIDIA (`renderD128`) while OOPZ renders on AMD (`renderD129`), preserving crisp native fractional scaling and AMD-accelerated WebGL2/2D canvas/VA-API with `0 MiB` NVIDIA VRAM.
- **Persistent Login & Window Geometry**:
  - Stores cookies, audio settings, and window bounds in `~/.config/oopz-electron`.
  - Single-instance lock restores and focuses the existing window on re-launch.
- **Clean Blink User-Agent & Automatic WebRTC Permissions**:
  - Strips `Electron/...` from the User-Agent string so `web.oopz.cn` treats it as standard Chromium/Blink.
  - Auto-grants `media`, `audioCapture`, `mediaKeySystem`, `notifications`, `clipboard-sanitized-write`, `clipboard-read`, `fullscreen`, and `speaker-selection` strictly for `https://*.oopz.cn` origins, with `backgroundThrottling: false` for uninterrupted background voice chat.
  - Opens external non-OOPZ links in the system default browser via `shell.openExternal`.

## Install

```bash
./install.sh
```

Installs:
- App source: `~/.local/share/oopz-electron/{package.json,main.js}`
- Launcher: `~/.local/bin/oopz`
- Desktop entry: `~/.local/share/applications/oopz.desktop`
