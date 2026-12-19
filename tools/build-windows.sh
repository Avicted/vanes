#!/bin/sh
# Cross-builds vanes.exe (the emulator, plus the bundled Hollowdeep ROM) for 64-bit Windows with mingw-w64.
# Usage: tools/build-windows.sh [exe|zip]   (default zip). Output: build/win/vanes.exe, build/dist/vanes-windows.zip
set -eu
cd "$(dirname "$0")/.."

RAYLIB_TAG=${RAYLIB_TAG:-6.2}
CC=${WIN_CC:-x86_64-w64-mingw32-gcc}
AR=${WIN_AR:-x86_64-w64-mingw32-ar}
W=build/win
RL=$W/raylib

if [ ! -f "$RL/src/libraylib.a" ]; then
	mkdir -p "$W"
	rm -rf "$RL"
	git clone --quiet --depth 1 --branch "$RAYLIB_TAG" https://github.com/raysan5/raylib.git "$RL"
	make -C "$RL/src" PLATFORM=PLATFORM_DESKTOP OS=Windows_NT CC="$CC" AR="$AR" RAYLIB_LIBTYPE=STATIC -j"$(nproc)"
fi

make game
mkdir -p build/gen
(cd third_party/fonts && xxd -i Inter-Medium.ttf && xxd -i Inter-SemiBold.ttf) > build/gen/inter_fonts.h

WARN="-Wall -Wextra -Werror -Wpedantic -Wshadow -Wformat=2 -Wundef -Wcast-qual -Wstrict-prototypes -Wmissing-prototypes -Wdouble-promotion"
CORE=$(ls src/*.c | grep -v '/main_')
# shellcheck disable=SC2086
"$CC" -std=c11 -O2 $WARN -D_DEFAULT_SOURCE -D__USE_MINGW_ANSI_STDIO=1 -Isrc -Ithird_party/va -Isrc/frontend \
	-Ibuild/gen -I"$RL/src" src/frontend/*.c $CORE -o "$W/vanes.exe" -L"$RL/src" -static -mwindows \
	-lraylib -lopengl32 -lgdi32 -lwinmm -lm

[ "${1:-zip}" = exe ] && exit 0

D=build/dist/vanes-windows
rm -rf "$D" && mkdir -p "$D"
cp "$W/vanes.exe" build/game/hollowdeep.nes "$D/"
cat > "$D/README.txt" <<'TXT'
vanes - an NES emulator.  Double-click vanes.exe.

Load a game:  press Esc -> "Open ROM...", or drag a .nes file onto the window or onto vanes.exe.
Hollowdeep (a game made for this emulator) is included: Esc -> "Play Hollowdeep".

Keys:  Arrows = move   X = A   Z = B   Enter = Start   Right Shift = Select.   Gamepads work.
       Esc = menu (save states, rewind, CRT shader, rebinding).

Windows may warn "Windows protected your PC" because the program is not signed:
click "More info" -> "Run anyway".
TXT
(cd build/dist && rm -f vanes-windows.zip && zip -qr vanes-windows.zip vanes-windows)
echo "built build/dist/vanes-windows.zip"
