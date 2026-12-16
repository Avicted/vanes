#include "nes.h"

#include <stdio.h>
#include <string.h>

#define NES_ARENA_RESERVE ((size_t)256 << 20)
#define NES_ARENA_STEP	  ((size_t)1 << 20)

uint8_t
nes_read(nes_t *nes, uint16_t addr)
{
	if (addr < 0x2000u)
	{
		nes->open_bus = nes->ram[addr & 0x7FFu];
	}
	else if (addr >= 0x4020u)
	{
		nes->open_bus = nes->cart.ops->cpu_read(&nes->cart, addr, nes->open_bus);
	}
	// $2000-$401F (PPU, APU, controllers) arrive in later milestones: they read as open bus.
	return nes->open_bus;
}

void
nes_write(nes_t *nes, uint16_t addr, uint8_t value)
{
	nes->open_bus = value;
	if (addr < 0x2000u)
	{
		nes->ram[addr & 0x7FFu] = value;
	}
	else if (addr >= 0x4020u)
	{
		nes->cart.ops->cpu_write(&nes->cart, addr, value);
	}
}

static uint8_t
bus_read(void *ctx, uint16_t addr)
{
	return nes_read((nes_t *)ctx, addr);
}

static void
bus_write(void *ctx, uint16_t addr, uint8_t value)
{
	nes_write((nes_t *)ctx, addr, value);
}

nes_err_t
nes_create(nes_t **out, const uint8_t *rom, size_t len)
{
	va_arena_t *arena = va_arena_create_reserve(NES_ARENA_RESERVE, NES_ARENA_STEP);
	if (arena == NULL)
	{
		return NES_ERR_NOMEM;
	}
	nes_t *nes = VA_ARENA_PUSH_STRUCT_ZERO(arena, nes_t);
	if (nes == NULL)
	{
		va_arena_destroy(&arena);
		return NES_ERR_NOMEM;
	}
	nes->arena = arena;
	nes_mappers_init(&nes->mappers, arena);

	const nes_err_t err = nes_cart_load(&nes->cart, arena, &nes->mappers, rom, len);
	if (err != NES_OK)
	{
		va_arena_destroy(&arena);
		return err;
	}
	nes->fingerprint = nes_header_fingerprint(&nes->cart.header);

	const nes_bus_t bus = {bus_read, bus_write, nes};
	nes_cpu_power_on(&nes->cpu, bus);
	*out = nes;
	return NES_OK;
}

void
nes_destroy(nes_t *nes)
{
	if (nes != NULL)
	{
		va_arena_t *arena = nes->arena; // nes lives inside the arena
		va_arena_destroy(&arena);
	}
}

void
nes_reset(nes_t *nes)
{
	nes_cpu_reset(&nes->cpu);
}

int
nes_step(nes_t *nes)
{
	return nes_cpu_step(&nes->cpu);
}

nes_err_t
nes_read_file(const char *path, nes_bytes_t *out)
{
	FILE *f = fopen(path, "rb");
	if (f == NULL)
	{
		return NES_ERR_IO;
	}
	// A ROM is a regular file: ask for its size, then read it in one go.
	long size = -1;
	if (fseek(f, 0, SEEK_END) == 0)
	{
		size = ftell(f);
	}
	if (size < 0 || fseek(f, 0, SEEK_SET) != 0)
	{
		(void)fclose(f);
		return NES_ERR_IO;
	}
	if (!VA_VEC_RESIZE(out, (size_t)size))
	{
		(void)fclose(f);
		return NES_ERR_NOMEM;
	}
	const size_t got = size > 0 ? fread(out->data, 1, (size_t)size, f) : 0;
	(void)fclose(f);
	return got == (size_t)size ? NES_OK : NES_ERR_IO;
}
