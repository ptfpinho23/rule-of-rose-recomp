#!/usr/bin/env bash
# Linux, no disc or generated files required.
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# plat_posix.c provides its own __dso_handle for builds without crtbegin.o.
cc -O2 -ffunction-sections -Wl,--gc-sections -D__dso_handle=mc_test_dso_handle \
   -Irecomp/rt recomp/tools/mc_test.c recomp/rt/plat_posix.c -o "$work/mc_test"
unset ROR_NO_MC
export ROR_MC_DIR="$work/test card"
for game in BESLES-54218 BASLUS-21448; do
    "$work/mc_test" "$game" write
    "$work/mc_test" "$game" read
done
echo "Memory card tests passed"
