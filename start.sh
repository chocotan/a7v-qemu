#!/bin/sh
set -eu
cd -- "$(dirname -- "$0")"
if [ "$#" -eq 0 ]; then
    set -- boot
fi
exec python3 tools/a7m5.py "$@"
