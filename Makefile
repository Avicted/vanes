# vanes: an NES emulator on the va_c_libs headers. Native toolchain: gcc, clang, valgrind,
# clang-format, clang-tidy (and raylib for the windowed build).
JOBS ?= $(shell n=$$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2); [ $$n -gt 1 ] && echo $$((n - 1)) || echo 1)
MAKEFLAGS += -j$(JOBS) --output-sync=target

VA_C_LIBS ?= ../va_c_libs

# Keep compile_flags.txt (clangd) in sync with WARN and CFLAGS below.
WARN   := -Wall -Wextra -Werror -Wpedantic -Wshadow -Wformat=2 -Wundef -Wcast-qual \
          -Wstrict-prototypes -Wmissing-prototypes -Wdouble-promotion
CFLAGS := -std=c11 -g -O2 $(WARN) -D_DEFAULT_SOURCE -Isrc -Ithird_party/va
SAN    := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

CORE    := $(filter-out src/main_%.c,$(wildcard src/*.c))
HEADERS := $(wildcard src/*.h) $(wildcard third_party/va/*.h)
FIRST_PARTY := src/*.c src/*.h src/frontend/*.c src/frontend/*.h tests/*.c

VARIANTS := gcc clang gcc-asan clang-asan
cc_gcc := gcc
cc_clang := clang
cc_gcc-asan := gcc
cc_clang-asan := clang
fl_gcc :=
fl_clang :=
fl_gcc-asan := $(SAN)
fl_clang-asan := $(SAN)
ENV_gcc-asan := ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
ENV_clang-asan := $(ENV_gcc-asan)

define VARIANT_RULES
build/$(1)/test_nes: tests/test_nes.c $(CORE) $(HEADERS)
	@mkdir -p $$(@D)
	$(cc_$(1)) $(CFLAGS) $(fl_$(1)) tests/test_nes.c $(CORE) -o $$@ -lm

build/$(1)/vanes-headless: src/main_headless.c $(CORE) $(HEADERS)
	@mkdir -p $$(@D)
	$(cc_$(1)) $(CFLAGS) $(fl_$(1)) src/main_headless.c $(CORE) -o $$@ -lm

.PHONY: run-$(1)
run-$(1): build/$(1)/test_nes build/$(1)/vanes-headless
	@echo "== $(1): test_nes"; $(ENV_$(1)) build/$(1)/test_nes
endef
$(foreach v,$(VARIANTS),$(eval $(call VARIANT_RULES,$(v))))

.DEFAULT_GOAL := help

## help: list the targets (this menu, alphabetical)
.PHONY: help
help:
	@printf '\033[1mvanes\033[0m: make <target>\n\n'
	@grep -hE '^## [A-Za-z0-9_-]+: ' Makefile | LC_ALL=C sort -t: -k1,1 | \
		awk -F': ' '{ name = substr($$1, 4); d = $$0; sub(/^[^:]*: /, "", d); \
		printf "  \033[36m%-14s\033[0m %s\n", name, d }'

# The bot's playthrough of Hollowdeep as a replay file (one button byte per frame); cached until the ROM changes.
.PHONY: replay
replay: game headless
	@set -e; d=build/game/autoplay; mkdir -p $$d; \
	if [ ! -s build/game/autoplay.replay ] || [ build/game/hollowdeep.nes -nt build/game/autoplay.replay ]; then \
		echo "recording the bot's playthrough..."; cp build/game/hollowdeep.nes $$d/rec.nes; \
		python3 game/tools/bot.py $$d/rec.nes build/game/labels.txt build/gcc/vanes-headless build/game/world.inc \
			build/game/autoplay.replay; \
	fi

## autoplay: a bot plays Hollowdeep from the title to the ending in the window, silently (replay cached in build/game/)
.PHONY: autoplay
autoplay: replay window
	cp build/game/hollowdeep.nes build/game/autoplay/play.nes
	build/gcc/vanes build/game/autoplay/play.nes --replay build/game/autoplay.replay

## video: render the README clips (docs/media/hollowdeep.mp4 and .gif) from the bot's playthrough (needs ffmpeg)
.PHONY: video
video: replay
	game/tools/video.sh build/game/hollowdeep.nes build/game/autoplay.replay build/gcc/vanes-headless build/game/video docs/media

## game: build the Hollowdeep NES game into build/game/hollowdeep.nes (needs ca65/ld65, see game/Makefile)
.PHONY: game
game:
	$(MAKE) -C game

## play: build the game and the window frontend, then play Hollowdeep
.PHONY: play
play: game window
	build/gcc/vanes build/game/hollowdeep.nes

## game-test: build the game and run it headless with scripted input; fails if the picture does not change
.PHONY: game-test
game-test: game headless
	@game/test.sh build/game/hollowdeep.nes build/game/labels.txt build/gcc/vanes-headless build/game-test

## headless: build build/gcc/vanes-headless (no window, no raylib)
.PHONY: headless
headless: build/gcc/vanes-headless

## test: unit tests with gcc and clang
.PHONY: test
test: run-gcc run-clang

## asan: the unit tests under ASan + UBSan with gcc and clang
.PHONY: asan
asan: run-gcc-asan run-clang-asan

## valgrind: the test binary under valgrind, in the va_c_libs dev image (valgrind dies with SIGILL natively on some new CPUs)
DEV_IMAGE ?= va-c-libs-dev
.PHONY: valgrind
valgrind:
	docker run --rm --user $$(id -u):$$(id -g) -v "$$PWD":/work -w /work $(DEV_IMAGE) sh -c \
		'mkdir -p build/docker && gcc $(CFLAGS) tests/test_nes.c $(CORE) -o build/docker/test_nes -lm && \
		echo "== valgrind: test_nes" && valgrind -q --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all \
		--error-exitcode=1 build/docker/test_nes | tail -1'

## window: build build/gcc/vanes, the raylib frontend (needs raylib; pkg-config finds it)
.PHONY: window
window: build/gcc/vanes

FRONTEND := $(wildcard src/frontend/*.c)

# The UI font is compiled into the binary as a C array.
FONT_HEADER := build/gen/inter_fonts.h
$(FONT_HEADER): third_party/fonts/Inter-Medium.ttf third_party/fonts/Inter-SemiBold.ttf
	@mkdir -p $(@D)
	cd third_party/fonts && xxd -i Inter-Medium.ttf > ../../$@ && xxd -i Inter-SemiBold.ttf >> ../../$@

build/gcc/vanes: $(FRONTEND) $(wildcard src/frontend/*.h) $(CORE) $(HEADERS) $(FONT_HEADER)
	@mkdir -p $(@D)
	gcc $(CFLAGS) -Isrc/frontend -Ibuild/gen $(FRONTEND) $(CORE) -o $@ -lm $$(pkg-config --cflags --libs raylib)

## nestest: run nestest against its log; ROMS=dir holding nestest.nes and nestest.log (default: third_party/nes-test-roms/other, a git-ignored checkout of christopherpow/nes-test-roms)
ROMS ?= third_party/nes-test-roms/other
.PHONY: nestest
nestest: build/gcc/vanes-headless
	build/gcc/vanes-headless $(ROMS)/nestest.nes --nestest $(ROMS)/nestest.log

## analyze: gcc -fanalyzer and clang-tidy over src/ and tests/
ANALYZE_SRCS := $(CORE) $(FRONTEND) src/main_headless.c tests/test_nes.c
.PHONY: analyze $(addprefix analyze-gcc-,$(ANALYZE_SRCS)) $(addprefix analyze-tidy-,$(ANALYZE_SRCS))
analyze: $(FONT_HEADER) $(addprefix analyze-gcc-,$(ANALYZE_SRCS)) $(addprefix analyze-tidy-,$(ANALYZE_SRCS))
$(addprefix analyze-gcc-,$(ANALYZE_SRCS)): analyze-gcc-%:
	@echo "analyze: gcc -fanalyzer $*"
	@gcc $(CFLAGS) -Isrc/frontend -Ibuild/gen -fanalyzer -c -o /dev/null $*
$(addprefix analyze-tidy-,$(ANALYZE_SRCS)): analyze-tidy-%:
	@echo "analyze: clang-tidy $*"
	@clang-tidy --quiet $* -- $(CFLAGS) -Isrc/frontend -Ibuild/gen

## format: clang-format the first-party sources in place
.PHONY: format
format:
	clang-format -i $(FIRST_PARTY)

## format-check: fail if a first-party source is not formatted
.PHONY: format-check
format-check:
	clang-format --dry-run --Werror $(FIRST_PARTY)

## vendor: re-copy the va_c_libs headers from $(VA_C_LIBS) and restamp third_party/va/VERSION
.PHONY: vendor
vendor:
	cp $(VA_C_LIBS)/include/va_*.h third_party/va/
	echo "https://github.com/Avicted/va_c_libs $$(git -C $(VA_C_LIBS) rev-parse HEAD) ($$(date +%F))" > third_party/va/VERSION

## windows: cross-build build/win/vanes.exe with mingw-w64 (builds raylib for Windows on first run)
.PHONY: windows
windows:
	tools/build-windows.sh exe

## dist-windows: the zip for Windows friends: build/dist/vanes-windows.zip (vanes.exe + Hollowdeep + README)
.PHONY: dist-windows
dist-windows:
	tools/build-windows.sh zip

## clean: remove build/
.PHONY: clean
clean:
	rm -rf build

## new-version: tag and push a release, which triggers the release workflow. Usage: make new-version VERSION=v0.1.0
.PHONY: new-version
new-version:
	@case "$(VERSION)" in v[0-9]*) ;; *) echo "usage: make new-version VERSION=vX.Y.Z"; exit 1;; esac
	@test -z "$$(git status --porcelain)" || { echo "working tree not clean"; exit 1; }
	$(MAKE) test
	git tag -a $(VERSION) -m "vanes $(VERSION)"
	git push origin HEAD $(VERSION)
