#!/usr/bin/env bash
# Compila o V9MEDIR.COM com o MSXgl (https://github.com/aoineko-fr/MSXgl).
set -euo pipefail
cd "$(dirname "$0")"
if [[ -z "${MSXGL_ROOT:-}" ]]; then
    echo "Defina MSXGL_ROOT apontando para o checkout do MSXgl." >&2
    exit 2
fi
MSXGL_NODE="${MSXGL_ROOT}/tools/build/Node/node"
[[ -x "${MSXGL_NODE}" ]] || MSXGL_NODE="$(command -v node)"
"${MSXGL_NODE}" "${MSXGL_ROOT}/engine/script/js/build.js" "${1:-rebuild}"
