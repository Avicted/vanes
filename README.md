# vanes

An NES emulator in C11, built as a showcase for the single-header libraries in
[va_c_libs](https://github.com/Avicted/va_c_libs). The headers are vendored unmodified in
`third_party/va/` (see `third_party/va/VERSION` for the commit); `make vendor` refreshes them from
`../va_c_libs`.

Status: milestones 1 to 4 of 5 are done; the last one (accuracy and frontend polish) is largely done, see
`docs/ROADMAP.md`. The cartridge loader (iNES and NES 2.0), NROM, a cycle-counted 6502 with the
stable undocumented opcodes (`make nestest` passes), the PPU (backgrounds, sprites, scrolling, sprite-0
hit, OAM DMA), the controllers, the APU (pulse, triangle, noise, DMC, frame counter and IRQs, mixed and
filtered to 48 kHz) and a raylib window with sound work. Mappers 0 (NROM), 1 (MMC1, with the back-to-back write filter and the PRG-RAM disable bit), 2 (UxROM), 3 (CNROM),
4 (MMC3 with its scanline IRQ), 7 (AxROM), 9 (MMC2), 10 (MMC4), 11 (Color Dreams), 34 (BNROM and NINA-001), 40 (the
NTDEC SMB2 pirate board), 66 (GxROM), 69 (Sunsoft FME-7, without the 5B sound), 71 (Camerica), 79 (NINA-03/06),
180 and 206 (Namco 108) are implemented, and battery-backed PRG-RAM is saved to `<rom>.sav` on exit. Super Mario
Bros. 3 (MMC3 status bar split) and SMB2 Lost Levels (mapper 40) play. MMC5 and the Konami VRC boards are not done.

The CPU ticks the PPU and APU on every bus access (two PPU dots before the access, one after), so register
reads and writes land on the right dot. It does the dummy reads of indexed, implied and branch cycles, polls
interrupts a cycle before an instruction ends (CLI/SEI/PLP latency, NMI hijacking BRK and IRQ, branch and
OAM DMA quirks), and passes `cpu_interrupts_v2`, `cpu_dummy_reads`, the branch timing ROMs, `instr_timing`
`ppu_read_buffer` and all ten `ppu_vbl_nmi` ROMs (the `$2002`/NMI races at vblank, and the odd-frame skip).
The PPU also passes `sprite_hit_tests` (all 11), `sprite_overflow_tests` (all 5, including the diagonal Y-byte bug),
`oam_read`, `oam_stress` and `ppu_open_bus` (the register bus bits decay after about 600 ms). Colour emphasis is
drawn, and a `$2007` access while rendering steps coarse X and Y like the hardware.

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

Default keys, all rebindable in the menu (Input) for two players: player 1 arrows, `Z` = B, `X` = A, `Enter` = Start,
right `Shift` = Select; player 2 `WASD`, `G` = B, `H` = A, `Y` = Start, `T` = Select. The first connected gamepad
is player 1 and the second player 2 (d-pad or left stick, east = A, south or west = B), also when plugged in
mid-game. Other keys: `R` reset, `P` pause, `F5` save state, `F9` load state, `[` and `]` pick the state slot (0 to 9;
slot 0 is `<rom>.state`, the others `<rom>.stateN`), hold `Tab` (or R1/R2) to fast-forward, hold `Backspace` (or
L1/L2) to rewind about 10 seconds, `F3` frame rate, `F11` or `Alt+Enter` fullscreen, `F12` screenshot (next to the ROM, or in
`shots_dir`). Video options: integer, fit or stretch scaling, 8:7 pixel aspect, overscan crop, a CRT shader (curved glass, beam-width scanlines, aperture grille, glow, vignette; the curvature
can be turned off), a smooth filter and a `.pal` palette file. The UI is set in Inter (SIL OFL, `third_party/fonts`).
Frames are paced by vsync: on a 60, 120, 180 or 240 Hz monitor one console frame is shown every n-th vblank, and the
sound follows the picture through a resampler that nudges its rate by up to 0.5 %; on other monitors a timer paces
the frames at 60.10 Hz. F3 shows the frame rate and which of the two is in use.

`vanes-headless ROM.nes` prints what the cartridge is. `--steps N` runs N instructions.
`--frames N` runs N frames, prints a `va_hash` fingerprint of the last picture, and `--ppm out.ppm` also
writes it. `--blargg` runs a test ROM that reports through `$6000` and prints its verdict.
`--wav out.wav` (with `--frames`) writes the sound as a mono 48 kHz WAV.
`--press 300:S,310:,600:RA` (with `--frames`) holds buttons from a frame on (`A B E`=select `S`=start `U D L R`),
which gets real games past their title screens; `tests/run_games.sh OUTDIR ROM...` uses it to boot a pile of
ROMs and write a picture of each.
`--nestest nestest.log` runs the nestest ROM from `$C000` and compares registers and cycles with the
reference log before every instruction (neither file is included; get them from the nestest
distribution).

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

The vendored headers are MPL-2.0. A license for vanes itself has not been chosen yet.
