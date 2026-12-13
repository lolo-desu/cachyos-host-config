#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
APP_DIR="${XDG_DATA_HOME:-${HOME}/.local/share}/oopz-electron"
BIN_DIR="${HOME}/.local/bin"
DESKTOP_DIR="${XDG_DATA_HOME:-${HOME}/.local/share}/applications"

echo "==> Installing OOPZ Electron 43 app to ${APP_DIR}..."
mkdir -p "${APP_DIR}" "${BIN_DIR}" "${DESKTOP_DIR}"

install -m 644 "${SCRIPT_DIR}/package.json" "${APP_DIR}/package.json"
install -m 644 "${SCRIPT_DIR}/main.js" "${APP_DIR}/main.js"
install -m 755 "${SCRIPT_DIR}/oopz" "${BIN_DIR}/oopz"

echo "==> Installing desktop entry to ${DESKTOP_DIR}/oopz.desktop..."
sed "s|^Exec=.*|Exec=${BIN_DIR}/oopz %U|" "${SCRIPT_DIR}/oopz.desktop" > "${DESKTOP_DIR}/oopz.desktop"
chmod 644 "${DESKTOP_DIR}/oopz.desktop"

if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "${DESKTOP_DIR}/oopz.desktop"
    echo "    desktop-file-validate: OK"
fi

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${DESKTOP_DIR}"
    echo "    update-desktop-database: OK"
fi

echo "Done! Launch with: ${BIN_DIR}/oopz"
