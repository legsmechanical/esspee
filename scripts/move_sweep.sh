#!/usr/bin/env bash
# Cross-compile the scatter probe for ARM64 and run parameter sweeps
# ON the Ableton Move, using the same DSP source that ships in esspee.so.
# Fully digital loopback: no audio cables, no capture chain gain.
#
# Usage: scripts/move_sweep.sh [move_host]
set -euo pipefail

move_host="${1:-${MOVE_HOST:-movedevice}}"
script_dir="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$script_dir/.." && pwd)"
image="esspee-builder"
remote_dir="/data/UserData/schwung/tmp/esspee-sweep"

echo "== Cross-compiling scatter_probe for ARM64 =="
docker build -t "$image" -f "$root/scripts/Dockerfile" "$root" >/dev/null
container_id="$(docker create "$image" bash -c '
    set -e
    mkdir -p /build/dist
    aarch64-linux-gnu-gcc -O2 -std=c11 -static \
      -Wall -Wextra -Wpedantic -Werror -march=armv8-a -mtune=cortex-a72 \
      -I /build/src/dsp -o /build/dist/scatter_probe_arm64 \
      /build/tests/scatter_probe.c -lm
    file /build/dist/scatter_probe_arm64
')"
cleanup() { docker rm "$container_id" >/dev/null 2>&1 || true; }
trap cleanup EXIT
docker start -a "$container_id"
mkdir -p "$root/dist"
docker cp "$container_id:/build/dist/scatter_probe_arm64" "$root/dist/scatter_probe_arm64"

echo "== Pushing probe to Move ($move_host) =="
ssh "ableton@$move_host" "mkdir -p '$remote_dir'"
scp "$root/dist/scatter_probe_arm64" "ableton@$move_host:$remote_dir/scatter_probe"
ssh "ableton@$move_host" "chmod +x '$remote_dir/scatter_probe'"

echo "== Probe deployed to $remote_dir/scatter_probe =="
echo "Run sweeps with: measurements/move_sweep.py"
