# vanes roadmap

Milestones 1 to 4 are done (CPU, cartridge, PPU, controllers, raylib window, APU and sound, mappers and saves). The README
counts five milestones, so 3 to 5 are below. The test ROMs live in `/home/avic/projects/probe/nes-test-roms`.

## Milestone 3: APU and sound (done)
- `src/apu.c/.h`: two pulse channels (sweep, envelope, length counter), triangle, noise, DMC. Frame
  counter at `$4017` (4-step and 5-step, with its IRQ). Registers `$4000-$4017`, status at `$4015`.
- Clocked from `nes_step` once per CPU cycle (APU cycle is every 2nd). DMC sample fetches take CPU
  cycles and raise the DMC IRQ. Wire `cpu.irq` bits (this is the first user of the IRQ line).
- Mixing: the nonlinear mixer formula for the 5 channels, then the `va_dsp` output chain (resample
  from ~1.79 MHz to 48 kHz, high-pass 37 Hz / 14 Hz and low-pass 14 kHz like the real console).
- Frontend: raylib `AudioStream` with a ring buffer. Pacing moves from `SetTargetFPS(60)` to the audio
  buffer fill level, so the 60.10 Hz NTSC rate is exact.
- Core stays raylib-free: the APU writes `int16_t` samples into a buffer the frontend drains.
- Tests: `apu_test`, `apu_mixer`, `blargg_apu_2005`, `dmc_tests`, `apu_reset` ROMs; unit tests for the
  length table, the frame counter timing and the mixer. `--wav out.wav` in headless for listening.
- Done when: the APU test ROMs pass and a game has correct sound.

## Milestone 4: more mappers, saves (done)
- Mapper interface already has CPU and PPU hooks and a mirroring mode. Add an IRQ hook and a
  per-PPU-A12 notification for MMC3.
- In order: UxROM (2), CNROM (3), AxROM (7), MMC1 (1), MMC3 (4, with its scanline IRQ), then GxROM (66)
  and a few small ones as wanted. That covers most of the library.
- Battery saves: write PRG-RAM to `<rom>.sav` on exit and load it on start (`header.battery`).
- Tests: `ppu_read_buffer`, `ppu_vbl_nmi` (needs mapper 1), `MMC1_A12`, `mmc3_test_2`, `mmc3_irq_tests`.
  Unit tests for banking and mirroring control with in-memory images.
- Done when: the mapper test ROMs pass and a game from each of the mappers boots.

## Milestone 5: accuracy and polish
- Replace the instruction-then-catch-up loop with cycle-interleaved CPU and PPU/APU so reads and writes
  land on the right PPU dot. This needs the CPU to call a `tick` on every bus access. It fixes
  `vbl_clear_time`, `ppu_vbl_nmi`, `nmi_sync`, `cpu_interrupts_v2`, `oam_stress`, and sprite overflow's
  diagonal bug.
- CPU: dummy reads and writes (`cpu_dummy_reads/writes`), exact IRQ and NMI polling, branch timing.
- PPU: exact `$2002` and NMI races, OAM read behaviour while rendering, `$2007` during rendering,
  open bus decay, colour emphasis bits.
- Frontend: fullscreen toggle, gamepad support, pause, screenshot, window title with ROM name, save states
  (the whole machine lives in one arena, so a state is mostly a struct copy plus mapper state).
- Optional: PAL timing, a `--ppm` regression suite that compares picture fingerprints, a CI target running
  every test ROM that has a `$6000` verdict.
- Done when: the instr, cpu, ppu and apu test sets in `probe/nes-test-roms` pass.

## Where we are (resume here)
Branch `feat/cycle-interleaved-bus`, all committed, nothing half-done. Milestone 5 steps 1 to 3 are in; 4 to 7 remain.
Check the state with `make test asan analyze format-check nestest`, then `make headless` and
`tests/run_roms.sh $(cd /home/avic/projects/probe/nes-test-roms; ls ppu_vbl_nmi/rom_singles/*.nes)` (any ROM
paths work; `result 00` is a pass).

How the timing works now, since later steps build on it:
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

Done since: the frontend is complete (save states with F5/F9, drop a ROM on the window, gamepad hot-plug, east = A),
the common mappers (9, 10, 11, 34, 40, 69, 71, 79, 180, 206), MMC1 write filtering and the PRG-RAM disable bit.
Mappers get a per-CPU-cycle `cpu_tick` hook (cycle IRQs of 40 and 69) and `state_size` (for save states: the
blob is raw struct copies, so it only loads into the same build; the cart's `state` must stay pointer-free).
Real games that boot and play headless: SMB3, SMB2 Lost Levels. Out of scope so far: MMC5, VRC2/4/6, the unstable
opcodes, open bus decay (`ppu_open_bus` #3), MMC3 rev A, player 2 from a second gamepad.

DMC DMA is now a request (`apu.dmc_request`) served on the bus: `dmc_dma` in `src/nes.c` halts the CPU at its next
read cycle (a write makes it wait), repeats the CPU's read on the halt, dummy and alignment cycles (controllers see
those as one read), then does the get: 3 or 4 stolen cycles. During OAM DMA it takes a get slot and costs 2. The CPU
exposes the cycle's bus access as `access_addr/write/real`. `vanes-headless --blargg` now reads the screen text when
there is no `$6000` verdict (`Passed`, `Failed`, or the 2005 ROMs' `$01`).
Passing: `dma_4016_read`, `dma_2007_write`, `read_write_2007`, `dma_2007_read` (CRC 5E3DF9C4 is one of the two valid).
Open:
- `sprdma_and_dmc_dma{,_512}` fail: the table has a 532 spike at T+0C in the 512 variant, so the OAM/DMC overlap edge
  cases (DMC at the start and end of OAM DMA) are wrong. I had no reference for the expected values.
- `double_2007_read` needs the PPU's back-to-back `$2007` read quirk (not DMC related).
- `blargg_apu_2005` 09, 10, 11 fail (`$4017` write delay and reset timing). 01 to 08 pass.
- `dmc_tests` report by sound only, so they cannot be checked headless.
Next: those, then the PPU leftovers (`$2007` and OAM reads while rendering, open bus decay, emphasis bits).

## What's next
Each step keeps `make test asan analyze format-check nestest` green.

Done: the cycle-interleaved bus (the PPU runs 2 dots before the CPU's bus access and 1 after; `DOTS_BEFORE_ACCESS`
in `src/nes.c` is the value blargg's ROMs agree on), CPU dummy reads, and interrupt polling. `cpu_interrupts_v2`
(all five), `cpu_dummy_reads`, `cpu_dummy_writes_*`, `branch_timing_tests`, `instr_timing`, `ppu_read_buffer`,
all of `ppu_vbl_nmi`, and `mmc3_test_2/4-scanline_timing` pass.

3. **PPU races (mostly done).** All of `ppu_vbl_nmi` passes. Left: `$2007` during rendering, OAM reads while
   rendering, open bus decay, colour emphasis bits.
4. **Mapper leftovers.** MMC1 back-to-back write filtering, PRG-RAM enable/protect bits, the rev A MMC3 behaviour
   behind an option (`mmc3_test_2/6-MMC3_alt`).
5. **APU accuracy.** The real DMC DMA cost (3 to 4 cycles depending on alignment, plus the dummy reads:
   `dmc_dma_during_read4`, `sprdma_and_dmc_dma`), the exact `$4017` write delay, and the on-screen-only
   `blargg_apu_2005` and `dmc_tests` ROMs (a `--ppm` fingerprint would let those run unattended).
6. **Frontend.** Fullscreen, gamepad, pause, screenshot, window title, save states.
7. **Optional.** PAL timing, a CI target running every ROM with a `$6000` verdict, a licence for vanes. The
   unstable opcodes (ATX, SYA and friends) are no-ops, which is why `instr_test-v5` 03 and 07 fail.

## Order and notes
- 3 and 4 are independent, so either can go first. 4 first gets more games running; 3 first makes them
  playable with sound. 5 comes last because the rewrite touches everything.
- After each milestone: `make test asan analyze format-check nestest` stay green, the README status and
  library table are updated, and it is committed on its own.
- No licence is chosen for vanes yet (the README says so). Decide before publishing.

Milestone 3 notes: `apu_test` singles 1 to 8 pass. The 2005 blargg ROMs and `dmc_tests` report on screen only,
and `apu_reset` and `apu_mixer` need a human (reset button, listening), so those are unchecked. DMC fetches steal a
flat 4 cycles and the frame counter's $4017 delay is approximate; both belong to milestone 5.

Milestone 4 notes: `mmc3_test_2` 1, 2, 3 and 5 pass (6 is the MMC3 rev A behaviour, which contradicts 5; rev B is
implemented), `mmc3_irq_tests` 1 to 3 pass. `mmc3_test_2/4-scanline_timing` and `ppu_read_buffer` failed here and pass since the
cycle-interleaved bus. Not done: MMC1 ignoring back-to-back writes,
PRG-RAM enable/protect bits, and no real game of each mapper was available to boot (only the test ROMs).
