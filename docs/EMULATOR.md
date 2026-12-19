# vanes: the emulator

Details for the emulator behind [Hollowdeep](../README.md).

An NES emulator in C11, built as a showcase for the single-header libraries in
[va_c_libs](https://github.com/Avicted/va_c_libs). The headers are vendored unmodified in
`third_party/va/` (see `third_party/va/VERSION` for the commit); `make vendor` refreshes them from
`../va_c_libs`.

Status: all five milestones are done; [ROADMAP.md](ROADMAP.md) lists what passes and what is left. There is a cartridge
loader (iNES and NES 2.0), a cycle-counted 6502 with the stable undocumented opcodes (`make nestest` passes), the PPU,
the controllers, the APU (pulse, triangle, noise, DMC, frame counter and IRQs, mixed and filtered to 48 kHz) and a
raylib window with sound. Mappers 0, 1 (MMC1), 2, 3, 4 (MMC3 with its scanline IRQ), 7, 9, 10, 11, 34, 40, 66, 69
(without the 5B sound), 71, 79, 180 and 206 are implemented, and battery-backed PRG-RAM is saved to `<rom>.sav` on
exit. Super Mario Bros. 3 (MMC3 status bar split) and SMB2 Lost Levels (mapper 40) play. MMC5 and the Konami VRC
boards are not done.

The CPU ticks the PPU and APU on every bus access (two PPU dots before the access, one after), so register reads and
writes land on the right dot. The blargg and nestest suites for the CPU, PPU, interrupts, sprites and DMA pass, except
the few listed under "Open" in the roadmap.

## Build

```sh
make test       # unit tests, gcc and clang
make asan       # the same under ASan + UBSan
make valgrind   # in the va_c_libs dev image (valgrind crashes natively on some new CPUs)
make analyze    # gcc -fanalyzer and clang-tidy
make format     # clang-format
make headless   # build/gcc/vanes-headless
make window     # build/gcc/vanes, the raylib frontend
```

`build/gcc/vanes [ROM.nes]` opens a window; without a ROM, press `O` or drop a `.nes` file on it (dropping another
file later switches games and writes the battery save first). `Esc` (or the pad's Guide button) opens the menu:
open ROM (a file browser), recent ROMs, save states with a slot picker and thumbnail, reset, video, input, audio
and gameplay settings, quit. Settings and the recent list live in `$XDG_CONFIG_HOME/vanes/vanes.ini`
(`~/.config/vanes/vanes.ini`).

Keys, all rebindable in the menu (Input):

| Key | |
|---|---|
| Arrows, `Z` = B, `X` = A, `Enter` = Start, right `Shift` = Select | player 1 |
| `WASD`, `G` = B, `H` = A, `Y` = Start, `T` = Select | player 2 |
| `R` / `P` | reset / pause |
| `F5` / `F9` | save / load state |
| `[` `]` | pick the state slot (0 to 9; slot 0 is `<rom>.state`, the others `<rom>.stateN`) |
| hold `Tab` (or R1/R2) | fast-forward |
| hold `Backspace` (or L1/L2) | rewind about 10 seconds |
| `F3` | frame rate and pacing mode |
| `F11` or `Alt+Enter` | fullscreen |
| `F8` | screenshot (next to the ROM, or in `shots_dir`) |

The first connected gamepad is player 1 and the second player 2 (d-pad or left stick, east = A, south or west = B),
also when plugged in mid-game.

Video options: integer, fit or stretch scaling, 8:7 pixel aspect, overscan crop, a CRT shader (curved glass,
beam-width scanlines, aperture grille, glow, vignette; the curvature can be turned off), a smooth filter and a `.pal`
palette file. The UI is set in Inter (SIL OFL, `third_party/fonts`).

Frames are paced by vsync: on a 60, 120, 180 or 240 Hz monitor one console frame is shown every n-th vblank, and the
sound follows the picture through a resampler that nudges its rate by up to 0.5 %. On other monitors a timer paces
the frames at 60.10 Hz. F3 shows which of the two is in use.

## Headless runner

`vanes-headless ROM.nes` prints what the cartridge is. Options:

| Option | |
|---|---|
| `--steps N` | run N instructions |
| `--frames N` | run N frames and print a `va_hash` fingerprint of the last picture |
| `--ppm out.ppm` | with `--frames`, also write the last picture |
| `--blargg` | run a test ROM that reports through `$6000` and print its verdict |
| `--wav out.wav` | with `--frames`, write the sound as a mono 48 kHz WAV |
| `--replay FILE` | with `--frames`, take player 1's buttons from FILE, one byte per frame (the window has `--replay` too) |
| `--rgb out.rgb` | append every frame as raw 256x240 RGB24 (how `make video` records) |
| `--press 300:S,310:,600:RA` | with `--frames`, hold buttons from a frame on (`A B E`=select `S`=start `U D L R`) |
| `--poke 25:6c=5,40:70=1` | with `--frames`, write CPU memory at the start of a frame (hexadecimal) |
| `--peek 6c,70` | print memory after the run (hexadecimal) |
| `--nestest nestest.log` | run the nestest ROM from `$C000` and compare registers and cycles with the reference log before every instruction (neither file is included; get them from the nestest distribution) |

`--press` gets real games past their title screens; `tests/run_games.sh OUTDIR ROM...` uses it to boot a pile of ROMs
and write a picture of each. `game/test.sh` uses `--poke` and `--peek` to script and check the bundled game.

## Hollowdeep

The bundled game lives in `game/` and is described in the [README](../README.md) and `game/ROADMAP.md`. `make game`
builds `build/game/hollowdeep.nes` (needs ca65/ld65), `make play` opens it, `make game-test` runs the scripted checks,
`make autoplay` watches a bot beat it and `make video` renders the clips in `docs/media/`.

## Which library does what

| Library | Use |
|---|---|
| `va_arena` | The whole machine (the console, cartridge copies, mapper registry) lives in one arena that `nes_destroy` frees. |
| `va_bits` | Status flags, iNES header fields, little-endian operands and vectors. |
| `va_hash` | ROM fingerprint over PRG and CHR (the header is left out); picture fingerprint in `--frames`. |
| `va_map` | Mapper number to board table. |
| `va_vec` | ROM file bytes. |
| `va_string` | The nestest log parser. |
| `va_test` | `tests/test_nes.c`. |
| `va_dsp` | The APU output chain: high-pass 37 Hz and 14 Hz, low-pass 14 kHz, clip and float to int16. |

## License

MPL-2.0, see [LICENSE](../LICENSE). The vendored headers are MPL-2.0 too.
