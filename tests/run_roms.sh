#!/bin/sh
# Runs test ROMs through vanes-headless --blargg and prints one line each (the $6000 verdict and message).
# Usage: tests/run_roms.sh ROM... (paths relative to $ROMS, default: the probe collection)
# "result 00" is a pass. "no verdict" means the ROM reports on screen only: use --frames N --ppm out.ppm.
ROMS=${ROMS:-/home/avic/projects/probe/nes-test-roms}
BIN=${BIN:-build/gcc/vanes-headless}
for f in "$@"; do
	printf '%-58s ' "$f"
	timeout 120 "$BIN" "$ROMS/$f" --blargg 2>&1 | grep -v fingerprint | tr '\n' ' ' | cut -c1-110
	echo
done
