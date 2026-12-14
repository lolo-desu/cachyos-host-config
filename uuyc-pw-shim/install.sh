#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SHIM_DIR="/usr/local/lib/uuyc-pw-shim"
SHIM_SO="${SHIM_DIR}/libpipewire-0.3.so.0"
UUYC_DIR="/opt/uuyc"

if [[ "${1:-}" != "--relink-only" ]]; then
    echo "[uuyc-pw-shim] Compiling ${SHIM_SO} ..."
    sudo install -d -m 0755 "${SHIM_DIR}"
    gcc -shared -fPIC -O2 -Wall -Wextra \
        -Wl,-soname,libpipewire-0.3.so.0 \
        $(pkg-config --cflags libpipewire-0.3) \
        "${SCRIPT_DIR}/uuyc_pw_shm_shim.c" \
        -o "/tmp/uuyc-libpipewire-0.3.so.0" \
        -ldl -lpthread
    sudo install -m 0755 "/tmp/uuyc-libpipewire-0.3.so.0" "${SHIM_SO}"
    rm -f "/tmp/uuyc-libpipewire-0.3.so.0"
fi

if [[ ! -d "${UUYC_DIR}/lib" ]]; then
    echo "[uuyc-pw-shim] /opt/uuyc/lib not present; skipping relink."
    exit 0
fi

backup_and_link() {
    local target="$1"
    local dest="$2"
    if [[ -L "${target}" && "$(readlink "${target}")" == "${dest}" ]]; then
        return 0
    fi
    if [[ -e "${target}" && ! -L "${target}" ]]; then
        if [[ ! -e "${target}.orig-1.0.4" ]]; then
            sudo mv "${target}" "${target}.orig-1.0.4"
        else
            sudo rm -rf "${target}"
        fi
    elif [[ -L "${target}" ]]; then
        sudo rm -f "${target}"
    fi
    sudo ln -s "${dest}" "${target}"
    echo "[uuyc-pw-shim] Linked ${target} -> ${dest}"
}

backup_and_link "${UUYC_DIR}/lib/libpipewire-0.3.so.0" "${SHIM_SO}"
backup_and_link "${UUYC_DIR}/lib/libpipewire-0.3.so"   "${SHIM_SO}"
backup_and_link "${UUYC_DIR}/lib/pipewire-0.3"         "/usr/lib/pipewire-0.3"
backup_and_link "${UUYC_DIR}/lib/spa-0.2"              "/usr/lib/spa-0.2"
backup_and_link "${UUYC_DIR}/share/pipewire"           "/usr/share/pipewire"

# Install relink script & pacman hook so uuyc-bin upgrades stay patched
sudo install -d -m 0755 /usr/local/libexec /etc/pacman.d/hooks
sudo install -m 0755 "${SCRIPT_DIR}/install.sh" /usr/local/libexec/uuyc-pw-shim-relink.sh
sudo install -m 0644 "${SCRIPT_DIR}/95-uuyc-pipewire-shm-shim.hook" /etc/pacman.d/hooks/95-uuyc-pipewire-shm-shim.hook

echo "[uuyc-pw-shim] Done."
