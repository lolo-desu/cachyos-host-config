# uuyc-pw-shim

Fix for NetEase UU Remote (`uuyc-bin`) host screen capture failing on Arch/CachyOS with **PipeWire 1.6+**, **Mutter 51+ (Gala / GNOME)**, and **NVIDIA (`nvidia-open`)**.

## Root Cause
1. `uuyc-bin` bundles PipeWire `1.0.4` (`libpipewire-0.3.so.0.1004.0`, client-node protocol v5, no `SPA_DATA_SyncObj`).
2. `uuyc_server` / `libstreamer.so` requests PipeWire DMA-BUF capture (`SPA_FORMAT_VIDEO_modifier` + `SPA_PARAM_BUFFERS_dataType = 1 << SPA_DATA_DmaBuf = 8`) without explicit sync (`SPA_DATA_SyncObj`).
3. On NVIDIA, Mutter 51 refuses non-explicit-sync DMA-BUF streams, leaving buffer memory type `8` → PipeWire logs `invalid memory type 8` and zeroes buffers → Gala logs `Invalid buffer data` (~1000/s) and remote clients receive 0 video frames.

## Fix
- Routes `uuyc`'s `libpipewire-0.3.so.0`, `pipewire-0.3/`, `spa-0.2/`, and `share/pipewire/` to the host PipeWire (`1.6+`) through a lightweight proxy (`libpipewire-0.3.so.0`) that strips `SPA_FORMAT_VIDEO_modifier` and replaces `SPA_DATA_DmaBuf` with `SPA_DATA_MemFd`.
- `uuyc_server` keeps full CUDA/NVENC hardware encoding on RTX 5070 while receiving clean zero-error `MemFd` frames from Gala.
- Protected across `uuyc-bin` updates via `/etc/pacman.d/hooks/95-uuyc-pipewire-shm-shim.hook`.
