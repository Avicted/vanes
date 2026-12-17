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
- [ ] Metatile set (16×16) with a solidity table
- [ ] Room format: ASCII map to run-length compressed data (`tools/rooms.py`)
- [ ] Room loader through a VRAM update buffer
- [ ] Screen-flip transitions between rooms
- [ ] Tile collision for the hero
- [ ] Status bar split from the playfield with an MMC3 scanline IRQ
- [ ] Bank switching for room data (grow PRG past 32 KiB)
- [ ] `game-test`: walk through a doorway and check the room changed

## 2. Combat
- [ ] Entity table (about 12 slots) and a metasprite renderer with OAM rotation
- [ ] Hero animation and facing
- [ ] Sword swing (B) with a hitbox
- [ ] Firebolt (A) with a mana cost
- [ ] Slime (wanders), wolf (charges), cultist (ranged)
- [ ] Damage, knockback, invulnerability frames, death
- [ ] Drops: gold, lumber, hearts
- [ ] `game-test`: kill a slime and check the drop

## 3. RPG systems
- [ ] HP, MP, XP, levels and stat growth
- [ ] Gold and lumber counters in the status bar
- [ ] Font, dialog box and string table
- [ ] Status screen (Select)
- [ ] `game-test`: level up from scripted kills

## 4. Outpost and quests
- [ ] Outpost hub room with NPCs
- [ ] Smithy upgrades (3 tiers) and Shrine upgrades (max HP/MP, Heal spell)
- [ ] Quest flags: cull 5 wolves, find the crypt key, defeat the boss
- [ ] Thornwood region (about 10 rooms)
- [ ] Hollow Crypt (about 8 rooms), key, locked door
- [ ] Boss: the Ash Warden, 2 phases
- [ ] `game-test`: scripted run from the outpost to the first quest turn-in

## 5. Audio
- [ ] Sound driver: 2 pulse, triangle, noise, SFX stealing a channel
- [ ] Music compiler from text (`tools/music.py`)
- [ ] Tracks: title, overworld, crypt
- [ ] Sound effects: sword, spell, hit, pickup, level up
- [ ] `game-test`: `--wav` dump is not silent

## 6. Wrap-up
- [ ] Title screen, game over, "slice complete"
- [ ] Battery save and load (rest at the outpost)
- [ ] Balancing pass
- [ ] "Play Emberwatch" entry in the Vanes menu when the ROM is present
- [ ] Check in a second emulator (it should run on real hardware)
