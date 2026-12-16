#include "mappers.h"

#include <string.h>

// ---- mapper 0: NROM --------------------------------------------------------------------------

static bool
nrom_init(nes_cart_t *cart, va_arena_t *arena)
{
	(void)cart;
	(void)arena;
	return true;
}

static uint8_t
nrom_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	if (addr >= 0x8000u)
	{
		// 16 KiB images are mirrored into both halves.
		return cart->header.prg[(size_t)(addr & 0x7FFFu) % cart->header.prg_size];
	}
	if (addr >= 0x6000u && cart->header.prg_ram_size != 0)
	{
		return cart->prg_ram[(size_t)(addr - 0x6000u) % cart->header.prg_ram_size];
	}
	return open_bus;
}

static void
nrom_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if (addr >= 0x6000u && addr < 0x8000u && cart->header.prg_ram_size != 0)
	{
		cart->prg_ram[(size_t)(addr - 0x6000u) % cart->header.prg_ram_size] = value;
	}
}

static uint8_t
nrom_ppu_read(nes_cart_t *cart, uint16_t addr)
{
	if (cart->header.chr_size != 0)
	{
		return cart->header.chr[addr % cart->header.chr_size];
	}
	return cart->chr_ram[addr % cart->header.chr_ram_size];
}

static void
nrom_ppu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if (cart->header.chr_size == 0)
	{
		cart->chr_ram[addr % cart->header.chr_ram_size] = value;
	}
}

static const nes_mapper_ops_t nrom = {"NROM", nrom_init, nrom_cpu_read, nrom_cpu_write, nrom_ppu_read, nrom_ppu_write};

// ---- the registry ----------------------------------------------------------------------------

void
nes_mappers_init(va_map_t *registry, va_arena_t *arena)
{
	va_map_init(registry, sizeof(uint16_t), sizeof(const nes_mapper_ops_t *), NULL, NULL);
	va_map_use_arena(registry, arena);
	const struct
	{
		uint16_t id;
		const nes_mapper_ops_t *ops;
	} boards[] = {{0, &nrom}};
	for (size_t i = 0; i < sizeof boards / sizeof boards[0]; i++)
	{
		const bool ok = va_map_put(registry, &boards[i].id, (const void *)&boards[i].ops);
		(void)ok; // the arena was just created; a failure here shows up as an unsupported mapper
	}
}

const nes_mapper_ops_t *
nes_mappers_find(va_map_t *registry, uint16_t mapper)
{
	const nes_mapper_ops_t *const *found = (const nes_mapper_ops_t *const *)va_map_get(registry, &mapper);
	return found != NULL ? *found : NULL;
}

// ---- loading ---------------------------------------------------------------------------------

static uint8_t *
copy_bytes(va_arena_t *arena, const uint8_t *src, size_t len)
{
	uint8_t *dst = (uint8_t *)va_arena_alloc(arena, len);
	if (dst != NULL && len != 0)
	{
		memcpy(dst, src, len);
	}
	return dst;
}

nes_err_t
nes_cart_load(nes_cart_t *cart, va_arena_t *arena, va_map_t *registry, const uint8_t *data, size_t len)
{
	nes_header_t header;
	const nes_err_t err = nes_header_parse(data, len, &header);
	if (err != NES_OK)
	{
		return err;
	}
	const nes_mapper_ops_t *ops = nes_mappers_find(registry, header.mapper);
	if (ops == NULL)
	{
		return NES_ERR_MAPPER;
	}

	memset(cart, 0, sizeof *cart);
	cart->header = header;
	cart->mirror = header.mirror;
	cart->ops = ops;
	uint8_t *prg = copy_bytes(arena, header.prg, header.prg_size);
	uint8_t *chr = header.chr != NULL ? copy_bytes(arena, header.chr, header.chr_size) : NULL;
	cart->prg_ram = (uint8_t *)va_arena_alloc_zero(arena, header.prg_ram_size);
	cart->chr_ram = (uint8_t *)va_arena_alloc_zero(arena, header.chr_ram_size);
	if (prg == NULL || (header.chr != NULL && chr == NULL) || cart->prg_ram == NULL || cart->chr_ram == NULL)
	{
		return NES_ERR_NOMEM;
	}
	cart->header.prg = prg;
	cart->header.chr = chr;
	return ops->init(cart, arena) ? NES_OK : NES_ERR_NOMEM;
}
