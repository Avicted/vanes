# vanes roadmap

The five milestones are done: CPU, cartridge, PPU, controllers and the raylib window (1 to 2), APU and sound (3),
mappers and battery saves (4), and cycle-interleaved timing plus the frontend (5). What is left is a list of
leftovers, below. The test ROMs live in `third_party/nes-test-roms` (a checkout of github.com/christopherpow/nes-test-roms, not vendored; or set `ROMS=`).

Check the state with `make test asan analyze format-check nestest`, then `make headless` and
`tests/run_roms.sh $(cd third_party/nes-test-roms; ls ppu_vbl_nmi/rom_singles/*.nes)` (any ROM
paths work; `result 00` is a pass). Every change keeps those green.

## Status

| Area | Passing |
|---|---|
| CPU | `nestest`, `cpu_interrupts_v2` (all five), `cpu_dummy_reads`, `cpu_dummy_writes_*`, `branch_timing_tests`, `instr_timing`, `instr_test-v5` except 03 and 07 (unstable opcodes) |
| PPU | all ten `ppu_vbl_nmi`, `ppu_read_buffer`, `sprite_hit_tests` (11), `sprite_overflow_tests` (5), `oam_read`, `oam_stress`, `ppu_open_bus` |
| APU and DMA | `apu_test` 1 to 8, `blargg_apu_2005` 01 to 11, `dma_4016_read`, `dma_2007_write`, `read_write_2007`, `dma_2007_read` (CRC 5E3DF9C4 is one of the two valid), `double_2007_read` (CRC 85CFD627) |
| Mappers | `mmc3_test_2` 1 to 5 and `4-scanline_timing`, `mmc3_irq_tests` 1 to 3 (rev B; 6 is rev A, which contradicts 5), MMC1 back-to-back write filter and PRG-RAM disable bit |
| Mapper numbers | 0, 1, 2, 3, 4, 7, 9, 10, 11, 34, 40, 66, 69 (no 5B sound), 71, 79, 180, 206 |
| Games (headless) | SMB3 (MMC3 status bar split), SMB2 Lost Levels (mapper 40) |
| Frontend | menu with file browser, recent ROMs, state slots with thumbnails, rewind, fast-forward, two players with rebindable keys and pads, CRT shader, vsync-locked pacing with rate-controlled audio, `vanes.ini` |

`blargg_apu_2005` and `dmc_tests` report on screen or by sound only (`dmc_tests` cannot be checked headless), and
`apu_reset` and `apu_mixer` need a human, so those are unchecked.

## Open

- **`sprdma_and_dmc_dma{,_512}` fail.** Reference tables (from the pinky/AprNes reports; CRC FBADA48D and F1A58F55):
  time=0:   527 528 527 528 527 526 525 526 525 526 525 526 525 526 525 526
  time=512: 525 526 525 526 524 525 526 527 527 528 526 527 527 528 527 528
  Ours: 528 x5 then 526 x11, and `526 526 526 526 526 526 526 528 528 528 526 528 532 528 528 528`.
  The ROM (koute/pinky `nes-testsuite/roms/sprdma_and_dmc_dma/source`, `common/dma_timing.inc`) starts a one-byte
  DMC sample at the slowest rate, delays so that its next fetch falls T cycles around the `$4014` write, and times the
  region with the DMC timer, so every stolen cycle counts. Our trace shows the fetch landing inside the OAM DMA in
  every row. Working back from the tables, the real OAM DMA length with the DMC inside is 515 for every row at time=0
  (a flat +2 for odd start parity, +1 for even), and near the end (time=512) +1,+1,0 (odd start) and +2,+2,+1 (even
  start), so the cost is not a flat 2. Tried and rejected: sprite read/write locked to get/put parity (current, +2
  always), free-running alternation after the first get (+1 on even starts, right for odd), and an extra idle cycle
  keyed on the request's arrival parity (the request always arrives on the same parity, so it changes nothing).
  Likely the real rule involves where the alignment cycle at the start of an even-start DMA goes.
  Also tried: `oam_dma` is now one cycle loop where any DMA cycle counts toward the DMC's halt and dummy (`dma_cycle`,
  `dmc_wait`), the DMC get goes ahead of the copy once both are served. Same table as before, and the result does not
  change for any initial wait of 0 to 3 (pending at `$4014` or raised mid-copy), so the wait is not what differs.
  Our rows never alternate with the start parity (the reference's do, 527/528), so look at how the ROM's timed region
  and its start parity interact with our `$4014` write cycle (halt/alignment accounting) before touching the DMC rule.
- MMC3 rev A behind an option (`mmc3_test_2/6-MMC3_alt`).
- The unstable opcodes (ATX, SYA and friends) are no-ops, which is why `instr_test-v5` 03 and 07 fail.
- Mappers: MMC5, VRC2/4/6, the 5B sound of mapper 69.
- PPU: OAM reads while rendering (no ROM needs them), `power_up_palette` (varies by console).
- APU: the exact `$4017` write delay; `dmc_dma_during_read4` has not been checked since the DMC DMA rewrite.
- Frontend: turbo buttons.
- Optional: PAL timing, a `--ppm` fingerprint suite so the screen-only ROMs run unattended, a CI target running every
  ROM that has a `$6000` verdict.
- A licence for vanes. None is chosen yet (the README says so); decide before publishing.

## Timing notes

How the timing works, since later changes build on it:
- `src/cpu.c` runs every bus access as a cycle in two halves (`tick(c, false)`, access, `tick(c, true)`). Cycles an
  instruction does not spend on the bus are padded by `finish()`.
- `src/nes.c`: `bus_tick` runs the APU and `DOTS_BEFORE_ACCESS` (2) PPU dots in the first half, the other dot in
  the second. OAM DMA and DMC fetches run as stolen cycles in place.
- Interrupt polling: lines that rose in the last cycle are `late_nmi`/`late_irq` and wait for the next instruction.
  CLI/SEI/PLP use the old I flag (`i_valid`/`i_prev`), the interrupt entry marks everything late so the handler's
  first instruction runs, taken non-crossing branches also ignore the cycle before (`late_keep`), and OAM DMA marks
  what rose during it as late.
- `src/ppu.c`: `vbl_skip` (read the dot before vblank), `nmi_cancel` (read or `$2000` write 1 to 3 dots after; the
  console clears the pending CPU NMI in `take_back_nmi`), `skip_next` (odd-frame skip, decided at dot 338).
- The constants (`DOTS_BEFORE_ACCESS`, the dot windows, the dot-338 decision) were calibrated against blargg's
  ROMs, not derived from documentation. If a later change breaks one of them, rerun `cpu_interrupts_v2` and
  `ppu_vbl_nmi` first.
- DMC DMA is a request (`apu.dmc_request`) served on the bus: `dmc_dma` in `src/nes.c` halts the CPU at its next
  read cycle (a write makes it wait), repeats the CPU's read on the halt, dummy and alignment cycles (controllers see
  those as one read), then does the get: 3 or 4 stolen cycles. During OAM DMA it takes a get slot and costs 2. The CPU
  exposes the cycle's bus access as `access_addr/write/real`.
- APU: the halt flag and length reload writes land after the next cycle's length clock (`halt_pending`,
  `reload_pending`); the power-up frame counter starts at 7 (the ROM accepts 6 to 8).
- `$2007`: the buffer refill lands `RB_DELAY` = 4 dots after the read. The register bus bits decay after
  `DECAY_DOTS` = 3.2M dots. Sprite overflow walks the evaluation (`scan_overflow`: 2 dots per sprite out of range, 8
  in range, then the diagonal Y-byte search). Emphasis bits are kept per pixel in `fb` (bits 6-8) and applied in
  `nes_ppu_rgb`.
- Mappers get a per-CPU-cycle `cpu_tick` hook (cycle IRQs of 40 and 69) and `state_size`. Save states are raw struct
  copies, so a state only loads into the same build; the cart's `state` must stay pointer-free.
- `vanes-headless --blargg` reads the screen text when there is no `$6000` verdict (`Passed`, `Failed`, or the 2005
  ROMs' `$01`).

## Frontend layout

`src/frontend/`: `main.c` (loop, pacing, the status overlay and splash), `menu.c` (overlay, file browser, binding
capture), `config.c` (`vanes.ini`), `input.c` (keyboard and pads), `video.c` (scaling, crop, CRT shader, palette
table), `ui.c` (Inter font cache, text, panels, toast), `audio.c` (ring buffer and resampler) and `game.c` (ROM,
battery save, state slots, the rewind ring). The core never includes raylib. It exposes `nes_state_path(rom, slot,
...)`, `nes_state_size` and `nes_save_state_into` for the frontend's states and rewind.
