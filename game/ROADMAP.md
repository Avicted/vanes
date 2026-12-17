# Emberwatch roadmap

An original NES action-RPG for Vanes: rebuild the Emberwatch outpost and push back the corruption in the
Thornwood. ca65 assembly, MMC3 cartridge. Target for the first release is a vertical slice of about 15 minutes.

Build and test: `make game`, `make play`, `make game-test` (from the repo root).
Every milestone ends in a playable ROM, a scripted check added to `game-test`, and a commit.

## 0. Skeleton
- [x] ca65/ld65 build, MMC3 memory map (`cfg/mmc3.cfg`)
- [x] Text pixel grids to CHR (`tools/chr.py`)
- [x] NMI loop, controller read, OAM DMA
- [x] Hero sprite moves with the d-pad
- [x] `make play` and `make game-test`

## 1. World
- [x] Metatile set (16×16) with a solidity table
- [x] Room format: ASCII map to run-length compressed data (`tools/rooms.py`), with spawns, warps and a world grid
- [x] Room loader: decoded into `room_buf`, drawn with rendering off; later tile patches (door opening) and the status bar go through the NMI VRAM queue
- [x] Screen-flip transitions between rooms (a hard cut at the screen edge, no scrolling)
- [x] Tile collision for the hero
- [x] Status bar: two tile rows under the 16×14 playfield. Nothing scrolls, so no scanline IRQ is needed; the MMC3 IRQ stays off
- [x] Bank switching: not needed, the ROM uses about 12 of 32 KiB of PRG; revisit if content outgrows it
- [x] `game-test`: walk through a doorway and check the room changed

## 2. Combat
- [x] Entity table (12 slots) and a metasprite renderer with OAM rotation
- [x] Hero animation and facing
- [x] Sword swing (B) with a hitbox
- [x] Firebolt (A) with a mana cost
- [x] Slime (wanders), wolf (charges), cultist (ranged)
- [x] Damage, knockback, invulnerability frames, death
- [x] Drops: gold, lumber, hearts
- [x] `game-test`: kill a slime and check the drop

## 3. RPG systems
- [x] HP, MP, XP, levels and stat growth (level cap 9)
- [x] Gold and lumber counters in the status bar
- [x] Font, dialog box (the status bar rows) and string table
- [x] Status screen (Select) on nametable 1
- [x] `game-test`: level up from scripted kills

## 4. Outpost and quests
- [x] Outpost hub room with NPCs (captain, smith, priestess)
- [x] Smithy upgrades (3 tiers) and Shrine upgrades (Heal spell, max HP and MP)
- [x] Quest flags: cull 5 wolves, find the crypt key, defeat the boss
- [x] Thornwood region (10 rooms)
- [x] Hollow Crypt (8 rooms), key, locked door
- [x] Boss: the Ash Warden, 2 phases
- [x] `game-test`: quest turn-in (the wolf count is poked; walking there, talking and the payout are scripted) and the boss kill

## 5. Audio
- [x] Sound driver: 2 pulse, triangle, noise, SFX stealing pulse 2 or the noise channel
- [x] Music compiler from text (`tools/music.py`)
- [x] Tracks: title, overworld, crypt, boss
- [x] Sound effects: sword, spell, hit, kill, pickup, level up, hurt, heal, door, death
- [x] `game-test`: `--wav` dump is not silent

## 6. Wrap-up
- [x] Title screen, game over, "slice complete"
- [x] Battery save and load (rest at the priestess, Select on the title screen to continue)
- [ ] Balancing pass (enemy HP, damage and prices are first guesses; nobody has played a full run yet)
- [x] "Play Emberwatch" entry in the Vanes menu when the ROM is present
- [ ] Check in a second emulator (it should run on real hardware): none installed here, untested

## Controls
D-pad move, B sword, A firebolt (2 MP), Start heal spell (4 MP, learned at the shrine), Select status page.
Standing next to an NPC, B or A talks. In shops A buys, B leaves. The priestess lets you rest and save with B.

## Testing
`make game-test` runs `game/test.sh`: headless runs with button scripts, memory pokes (`--poke`) and memory reads
(`--peek`) against symbols from `build/game/labels.txt`. The checks cover movement, doorways, combat, drops,
levelling, the quest turn-in, the boss, both shops, the status page, save and continue, and audio.
