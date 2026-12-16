// Cartridge boards. A mapper decides what the CPU sees at $4020-$FFFF.
#ifndef NES_MAPPERS_H
#define NES_MAPPERS_H

#include "cart.h"

typedef struct nes_cart_s nes_cart_t;

typedef struct nes_mapper_ops_s
{
	const char *name;
	// Allocates the board's state from the arena; false when the arena is full.
	bool (*init)(nes_cart_t *cart, va_arena_t *arena);
	uint8_t (*cpu_read)(nes_cart_t *cart, uint16_t addr, uint8_t open_bus);
	void (*cpu_write)(nes_cart_t *cart, uint16_t addr, uint8_t value);
	// The pattern tables, $0000-$1FFF on the PPU bus.
	uint8_t (*ppu_read)(nes_cart_t *cart, uint16_t addr);
	void (*ppu_write)(nes_cart_t *cart, uint16_t addr, uint8_t value);
	// Optional: sees every PPU bus access below $3000 (pattern and nametable fetches) with the PPU
	// dot it happened on. MMC3 counts rising edges of address line A12 from this.
	void (*ppu_bus)(nes_cart_t *cart, uint16_t addr, uint64_t dot);
	// Optional: called once per CPU cycle (boards with a cycle-counting IRQ).
	void (*cpu_tick)(nes_cart_t *cart);
	// Size of what `cart->state` points at, so save states can copy it.
	size_t state_size;
} nes_mapper_ops_t;

// A loaded cartridge: the parsed header plus private copies of the ROM, so the file buffer can go.
struct nes_cart_s
{
	nes_header_t header; // prg and chr are repointed at the copies below
	uint8_t *prg_ram;	 // header.prg_ram_size bytes
	uint8_t *chr_ram;	 // header.chr_ram_size bytes
	nes_mirror_t mirror; // starts as the header's; a board with mirroring control changes it
	uint64_t cycle;		 // the CPU cycle of the access being handled (set by the console before cpu_write)
	bool irq;			 // the board's IRQ line (level); the console copies it into cpu.irq
	const nes_mapper_ops_t *ops;
	void *state;
};

// mapper number (uint16_t) -> const nes_mapper_ops_t *
void
nes_mappers_init(va_map_t *registry, va_arena_t *arena);

const nes_mapper_ops_t *
nes_mappers_find(va_map_t *registry, uint16_t mapper);

// Copies the image into the arena and wires up its mapper.
nes_err_t
nes_cart_load(nes_cart_t *cart, va_arena_t *arena, va_map_t *registry, const uint8_t *data, size_t len);

#endif
