# AMD Radeon 610M iGPU Offload (`renderD129` -> `0 MiB` RTX 5070 VRAM)

Launchers and profile overrides to offload desktop apps to the AMD Radeon 610M iGPU (`/dev/dri/renderD129`, PCI `0000:10:00.0`) on CachyOS Pantheon (Gala Wayland running on NVIDIA RTX 5070 `/dev/dri/renderD128`).

## Cross-GPU Wayland Rule (NVIDIA Gala + AMD iGPU)
When Gala renders on NVIDIA (`renderD128`) and a Wayland client renders on AMD (`renderD129`), submitting AMD dmabufs via `zwp_linux_dmabuf_v1` triggers:
`libwayland: error 7: failed to import supplied dmabufs: Could not bind the given EGLImage to a CoglTexture2D`.

To stay on native Wayland (HiDPI fractional scaling + Fcitx5/Rime IME) with `0 MiB` RTX 5070 VRAM and zero crashes, Wayland window presentation must use `wl_shm`:
- **Discord (Electron 44 / Chromium 152)**: `--ozone-platform=wayland --disable-gpu-compositing --enable-wayland-ime --wayland-text-input-version=3 --render-node-override=/dev/dri/renderD129`
- **Firefox (161+)**: `MOZ_ENABLE_WAYLAND=1`, `MOZ_DRM_DEVICE=/dev/dri/renderD129`, plus `user_pref("gfx.webrender.software", true);` in `<profile>/user.js` (Software WebRender `wl_shm` presentation while Mesa/AMD `libdrm_amdgpu`/`libEGL_mesa`/`libgallium` still handles EGL/WebGL/VA-API on AMD iGPU).

## Files
- `discord-igpu` -> `~/.local/bin/discord-igpu` (`0755`)
- `discord.desktop` -> `~/.local/share/applications/discord.desktop`
- `firefox-igpu` -> `~/.local/bin/firefox-igpu` (`0755`)
- `firefox.desktop` -> `~/.local/share/applications/firefox.desktop`
- `firefox-user.js` -> `~/.config/mozilla/firefox/<profile>/user.js`
