# Hollowdeep

An original top-down mining and crafting game for Vanes. It replaced the earlier Emberwatch action-RPG (still in git
history). ca65 assembly, MMC3 cartridge with battery RAM.

Build and test: `make game`, `make play`, `make game-test` (from the repo root); `make video` renders the README clips from the bot's run. To look at the art without a window:
`tools/preview.py` renders the CHR in the game's palettes, `tools/ppm2png.py` turns the headless runner's screenshots into PNGs. `make -C game START=n` starts in
row n of the world grid (a debug aid for screenshots).

## Controls
D-pad walk. Hold B facing a block to mine it (B also swings the sword at creatures). A places the selected block or eats
the selected food. Select cycles the selected item. Start opens the crafting page (up/down, A crafts, B or Start closes).
Stairs (a stone block with steps) lead between the surface and the caves.

## How a run goes
Chop trees by hand, craft planks and a workbench, make a wood pickaxe, mine stone and coal, make a stone pickaxe, mine iron,
build a furnace (stand near it) to smelt bars, make an iron pickaxe, find crystal in the deep caves, craft the crystal
pickaxe (3 gems, 2 bars, 2 planks) and break the sealed gate in the far cave. The Core Guardian waits behind it.
Nights are dangerous on the surface: wolves come out unless a torch is within five blocks. Meat from grazers heals,
cooked at a furnace (with wood) it heals more.

## Done
- [x] World generator (`tools/world.py`): seeded terrain, caves, ores by depth; the seed is retried until iron, coal,
      stone and crystal can be mined from where the hero can walk, and the stairs are not on a screen edge
- [x] The world lives in battery PRG-RAM, edits are permanent and saved; autosave on every change
- [x] 19 hand-placed blocks (`tools/blocks.py`: cobbles, a shaded round tree, bevelled planks...), redrawn hero, slime,
      cultist and grazer sprites (`assets/chr/tiles.txt`)
- [x] Mixed-case 8x8 font with a drop shadow (`tools/font.py`, tile = ASCII code); `wrap_line` / `print_wrap` in `util.s`
      break text at word ends (`|` forces a break, a long word is cut) and centre it; framed boxes (`draw_box`)
- [x] Framed status bar in tile rows 26-29 (screens are 16x13 blocks): sprite hearts with half hearts, the selected item,
      pick and sword tiers, the day, the stock of resources; a message takes the stock row for a moment
- [x] Pages: title with a warm logo and a framed menu, crafting (names, station, a live cost and status panel for
      the selected recipe, icon inventory), game over and victory with wrapped text
- [x] Mining with tool tiers and crack stages, placing, eating
- [x] Crafting page with 13 recipes and workbench/furnace proximity
- [x] Day, dusk, night, dawn with palettes; night wolves; torches keep them away
- [x] Grazers, cave slimes, wolves, spitters, the Core Guardian, the win screen (play on afterwards)
- [x] Music for day, night and caves, the boss track, sound effects for digging, breaking, placing
- [x] `make game-test`: movement, screen edge, chopping, crafting, placing, tool tiers, workbench, food, night, torches,
      stairs, the gate, the boss, save and continue, audio

## Not done
- [ ] Screen changes are hard cuts (no fade); the world scrolls one screen at a time
- [ ] No second cave creature palette, no dark caves; wolf, boss and item sprites are the older art
- [ ] Balancing: nobody has played a full run; mining times, damage and night length are first guesses
- [ ] Untested in a second emulator or on hardware
