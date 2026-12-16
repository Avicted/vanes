# vanes

An NES emulator in C11, built as a showcase for the single-header libraries in
[va_c_libs](https://github.com/Avicted/va_c_libs). The headers are vendored unmodified in
`third_party/va/` (see `third_party/va/VERSION` for the commit); `make vendor` refreshes them from
`../va_c_libs`.

Status: milestone 1 of 5 (`make nestest` passes: all 8991 instructions match the reference log). The cartridge loader (iNES and NES 2.0), NROM and a cycle-counted 6502 with
the stable undocumented opcodes work and are tested. There is no PPU, APU or window yet.

## Build

```sh
make test       # unit tests, gcc and clang
make asan       # the same under ASan + UBSan
make valgrind   # in the va_c_libs dev image (valgrind crashes natively on some new CPUs)
make analyze    # gcc -fanalyzer and clang-tidy
make format     # clang-format
make headless   # build/gcc/vanes-headless
```

`vanes-headless ROM.nes` prints what the cartridge is. `--steps N` runs N instructions.
`--nestest nestest.log` runs the nestest ROM from `$C000` and compares registers and cycles with the
reference log before every instruction (neither file is included; get them from the nestest
distribution).

## Which library does what

| Library | Use |
|---|---|
| `va_arena` | The whole machine (the console, cartridge copies, mapper registry) lives in one arena that `nes_destroy` frees. |
| `va_bits` | Status flags, iNES header fields, little-endian operands and vectors. |
| `va_hash` | ROM fingerprint over PRG and CHR (the header is left out). |
| `va_map` | Mapper number to board table. |
| `va_vec` | ROM file bytes. |
| `va_string` | The nestest log parser. |
| `va_test` | `tests/test_nes.c`. |
| `va_dsp` | Planned: the APU output chain (milestone 3). |

## License

The vendored headers are MPL-2.0. A license for vanes itself has not been chosen yet.
