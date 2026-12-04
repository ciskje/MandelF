#!/bin/sh
# Build a distributable tarball for linux-c (local platform only).
# Usage: ./packaging/build.sh [version]  (default: from source/mandelf.c VERSION)
set -eu
cd "$(dirname "$0")/.."
VER=$(sed -n 's/^#define VERSION "\(.*\)"/\1/p' source/mandelf.c | head -n1)
[ -n "${1:-}" ] && VER="$1"
(cd source && make mandelf)
mkdir -p dist staging/MandelF-c
cp source/mandelf staging/MandelF-c/
cp run.sh staging/MandelF-c/
cp README.md CHANGELOG.md ../LICENSE staging/MandelF-c/
OUT="dist/MandelF-c-$VER-linux-x64.tar.gz"
tar czf "$OUT" -C staging MandelF-c
rm -rf staging
ls -la "$OUT"
