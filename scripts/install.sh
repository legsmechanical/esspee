#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
archive="$root/dist/esspee-module.tar.gz"
"$root/tests/test_package.sh" "$archive"
python3 "$root/scripts/install_move.py" "$archive" "$root/build/esspee-move-test" "${MOVE_HOST:-move.local}"
