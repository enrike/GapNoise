#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
bash fetch-dpf.sh
make -C src -j"${JOBS:-2}" all
make -C dpf/utils/lv2-ttl-generator
bash dpf/utils/generate-ttl.sh bin
