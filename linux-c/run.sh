#!/bin/sh
# Launch MandelF linux-c (builds first if needed). Args pass through, e.g.:
#   ./run.sh --diag | ./run.sh --bench 8 | ./run.sh --shot out.ppm 960x540
set -eu
cd "$(dirname "$0")/source"
make mandelf
exec ./mandelf "$@"
