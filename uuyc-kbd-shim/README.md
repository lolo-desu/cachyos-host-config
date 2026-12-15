# uuyc-kbd-shim

Upgrade-safe `LD_PRELOAD` shim (`libuuyc_kbd_shim.so`) fixing NetEase UU Remote (`uuyc-bin`) Wayland `text_input` ASCII input in password fields (GDM lockscreen, sudo/polkit prompts, browser password inputs).

## Root Cause
1. When typing from mobile UU Remote's system keyboard (`text_input`), `uuyc_server` converts every codepoint (except Tab/LF/CR) into an IBus `Ctrl+Shift+U + <hex> + Enter` sequence sent via `g_dbus_connection_call_sync` to `org.gnome.Mutter.RemoteDesktop.Session.NotifyKeyboardKeycode("(ub)")` with raw Linux evdev keycodes.
2. In password inputs where IBus Unicode hex composition is disabled, `Ctrl+Shift+U` is ignored and the hex digits + `Enter` are typed literally (e.g. `'a'` -> `61` + `Enter`, producing `••` + auto-submit).
3. `uuyc_service` constructs a curated `envp` when `execve()`'ing `uuyc_server`, stripping `LD_PRELOAD` inherited from systemd unless propagated.

## Fix
- Installed at `/usr/local/lib/uuyc-kbd-shim/libuuyc_kbd_shim.so` and enabled via `/etc/systemd/system/uuyc.service.d/10-kbd-shim.conf` (zero modifications under `/opt/uuyc/`, survives `uuyc-bin` upgrades).
- In `uuyc_service`: async-signal-safe `execve()` wrapper propagates `LD_PRELOAD` only when spawning `.../uuyc_server`.
- In `uuyc_server`: intercepts `NotifyKeyboardKeycode("(ub)")`, recognizes exact 12-event 2-hex-digit bursts (`<= 250 ms` inter-event gap) for printable ASCII (`0x20..0x7E`), and emits a direct US-QWERTY evdev key tap (`[LShift↓,] key↓, key↑ [, LShift↑]`).
- Non-ASCII Unicode (e.g. CJK 4-hex-digit `4e2d`), aborted/manual sequences, interleaved pointer events, and all other processes pass through untouched and losslessly.
