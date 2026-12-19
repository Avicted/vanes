# Hollowdeep

**Chop a tree. Dig a mine. Wake something at the bottom.**
A top-down mining-and-crafting game for the NES, written in 6502 assembly, plus the emulator it runs on.

![Hollowdeep gameplay](docs/media/hollowdeep.gif)

[Watch 45 seconds with sound](docs/media/hollowdeep.mp4) (a bot plays; the ending is left out)

## The game

- **A world that is different every time.** Forests, lakes and stone outcrops on the surface, a cave network below.
- **Craft your way down.** Wood, stone, iron, then crystal: 13 recipes from a workbench to the crystal pickaxe.
- **Mine, build, survive.** Dig out stone and ore, place blocks anywhere, eat what the grazers drop.
- **Nights bite.** Wolves come out after dusk unless a torch is near. Slimes and spitters wait in the caves.
- **A boss.** Break the sealed gate in the far cave and meet the Core Guardian.
- **Real NES hardware features:** MMC3 cartridge, chiptune music and effects, a battery save that stores every
  change you make to the world.

Hollowdeep is a normal `.nes` ROM. It has only been run on the emulator below, not on hardware or another emulator.

## Play it

You need `gcc`, [raylib](https://www.raylib.com/) and `ca65`/`ld65` (from [cc65](https://cc65.github.io/)).

```sh
make play       # build the game and the emulator, then play
make autoplay   # or watch a bot beat the game
```

| Key | |
|---|---|
| Arrows | walk |
| `Z` (B) | hold facing a block to mine it, swing the sword |
| `X` (A) | place the selected block, eat the selected food |
| Right `Shift` (Select) | next item |
| `Enter` (Start) | crafting page |

A gamepad works too. `Esc` opens the emulator menu (save states, rewind, CRT shader, rebinding).

## Built on vanes

vanes is a cycle-counted NES emulator in C11 with a CPU, PPU and APU that pass the nestest and blargg suites, 17 mappers
(Super Mario Bros. 3 and Lost Levels play), save states, rewind and a CRT shader. It is a showcase for the
single-header libraries in [va_c_libs](https://github.com/Avicted/va_c_libs). Build instructions, options and
status are in [docs/EMULATOR.md](docs/EMULATOR.md); the game's status is in [game/ROADMAP.md](game/ROADMAP.md).

## License

vanes and Hollowdeep are MPL-2.0 (see [LICENSE](LICENSE)), like the vendored va_c_libs headers.
The Inter font is under the SIL OFL ([third_party/fonts/OFL.txt](third_party/fonts/OFL.txt)).
