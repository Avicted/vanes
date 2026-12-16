// The console: CPU, bus and cartridge. Everything hangs off nes_t, so a program (or a test) can
// run any number of machines.
#ifndef NES_H
#define NES_H

#include "cart.h"
#include "cpu.h"
#include "mappers.h"

typedef struct nes_s
{
	va_arena_t *arena; // owns this struct and everything below
	va_map_t mappers;
	nes_cart_t cart;
	nes_cpu_t cpu;
	uint8_t ram[2048];
	uint8_t open_bus;
	uint64_t fingerprint; // of the PRG and CHR data
} nes_t;

// Builds a console around a ROM image (the bytes are copied; the caller keeps its buffer).
nes_err_t
nes_create(nes_t **out, const uint8_t *rom, size_t len);

void
nes_destroy(nes_t *nes);

void
nes_reset(nes_t *nes);

// One CPU instruction. Returns the CPU cycles it took.
int
nes_step(nes_t *nes);

uint8_t
nes_read(nes_t *nes, uint16_t addr);

void
nes_write(nes_t *nes, uint16_t addr, uint8_t value);

// Reads a whole file into the vector (which the caller destroys with VA_VEC_DESTROY).
typedef VA_VEC_T(uint8_t) nes_bytes_t;

nes_err_t
nes_read_file(const char *path, nes_bytes_t *out);

#endif
