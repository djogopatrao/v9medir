#!/usr/bin/env bash
# Compila o V9MEDIR.COM com o MSXgl (https://github.com/aoineko-fr/MSXgl).
# A versão gravada no programa é VERSION mais o commit do código-fonte; o
# sufixo -mod indica mudanças no código ainda sem commit.
set -euo pipefail
cd "$(dirname "$0")"
VERSION=1.4
if [[ -z "${MSXGL_ROOT:-}" ]]; then
    echo "Defina MSXGL_ROOT apontando para o checkout do MSXgl." >&2
    exit 2
fi
rev=$(git rev-parse --short=7 HEAD 2>/dev/null || echo semgit)
if [[ -n "$(git status --porcelain -- . ':!bin' ':!out' ':!emul' 2>/dev/null)" ]]; then
    rev="${rev}-mod"
fi
printf '#define V9MEDIR_VERSION "%s-%s"\n' "$VERSION" "$rev" > source/version.h
echo "Versao: $VERSION-$rev"
MSXGL_NODE="${MSXGL_ROOT}/tools/build/Node/node"
[[ -x "${MSXGL_NODE}" ]] || MSXGL_NODE="$(command -v node)"
"${MSXGL_NODE}" "${MSXGL_ROOT}/engine/script/js/build.js" "${1:-rebuild}"
