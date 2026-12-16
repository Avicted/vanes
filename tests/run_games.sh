#!/bin/sh
# Boots each ROM headless for a while, taps Start now and then, and writes <out>/<name>.ppm plus a line with the
# picture fingerprint. Look at the pictures (magick x.ppm x.png) to see that a game really got going.
# Usage: tests/run_games.sh OUTDIR ROM...
# A game that is still on the same picture after 1800 frames of mashing is worth a look.
BIN=${BIN:-build/gcc/vanes-headless}
OUT=$1
shift
mkdir -p "$OUT"
for f in "$@"; do
	name=$(basename "$f" .nes | tr -c 'A-Za-z0-9\n' '_')
	printf '%-50s ' "$name"
	timeout 300 "$BIN" "$f" --frames 1800 --ppm "$OUT/$name.ppm" --press 300:S,310:,400:S,410:,600:RA,700:R,800:RA,900:R \
		2>&1 | grep -E 'unsupported|picture|cannot' | tr '\n' ' '
	echo
done
