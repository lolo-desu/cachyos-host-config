// Enable Windows-style middle-click autoscroll drag
user_pref("general.autoScroll", true);
user_pref("middlemouse.paste", false);

// Present Wayland surfaces via wl_shm (Software WebRender) when Firefox is
// offloaded to AMD Radeon 610M iGPU under NVIDIA Gala, preventing cross-GPU
// zwp_linux_dmabuf_v1 import crashes while keeping AMD Mesa EGL/VA-API and
// 0 MiB RTX 5070 VRAM usage.
user_pref("gfx.webrender.software", true);

// Use native XDG Desktop Portal (Pantheon Files) file chooser dialog
user_pref("widget.use-xdg-desktop-portal.file-picker", 1);
