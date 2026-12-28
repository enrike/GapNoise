#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
DPF_COMMIT=b2db699be0a10fb06690313ac5e097bfb4fe5d66
if [ ! -f dpf/Makefile.plugins.mk ]; then
    git init dpf
    if ! git -C dpf remote get-url origin >/dev/null 2>&1; then
        git -C dpf remote add origin https://github.com/DISTRHO/DPF.git
    fi
    git -C dpf fetch --depth 1 origin "$DPF_COMMIT"
    git -C dpf checkout --detach FETCH_HEAD
fi
