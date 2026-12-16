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
	else if (addr < 0x4000u)
	{
		nes->open_bus = nes_ppu_reg_read(&nes->ppu, addr & 7u);
	}
	else if (addr == 0x4015u)
	{
		// Bit 5 is open bus, and reading the status does not refresh the bus.
		return (uint8_t)(nes_apu_read_status(&nes->apu) | (nes->open_bus & 0x20u));
	}
	else if (addr == 0x4016u || addr == 0x4017u)
	{
		const unsigned pad = addr & 1u;
		unsigned bit = 0;
		if (nes->pad_strobe)
		{
			bit = nes->pad[pad] & 1u; // still reloading: always button A
		}
		else
		{
			bit = nes->pad_shift[pad] & 1u;
			nes->pad_shift[pad] = (uint8_t)(0x80u | (nes->pad_shift[pad] >> 1)); // a real pad then reads 1s
		}
		nes->open_bus = (uint8_t)((nes->open_bus & 0xE0u) | bit);
	}
	else if (addr >= 0x4020u)
	{
		nes->open_bus = nes->cart.ops->cpu_read(&nes->cart, addr, nes->open_bus);
	}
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
	else if (addr < 0x4000u)
	{
		nes_ppu_reg_write(&nes->ppu, addr & 7u, value);
	}
	else if ((addr >= 0x4000u && addr <= 0x4013u) || addr == 0x4015u || addr == 0x4017u)
	{
		nes_apu_write(&nes->apu, addr, value);
	}
	else if (addr == 0x4014u)
	{
		const uint16_t page = (uint16_t)(value << 8);
		for (unsigned i = 0; i < 256; i++)
		{
			nes->ppu.oam[(uint8_t)(nes->ppu.oam_addr + i)] = nes_read(nes, (uint16_t)(page + i));
		}
		nes->open_bus = value;
		nes->dma_stall = 513u + (unsigned)(nes->cpu.cycles & 1u);
	}
	else if (addr == 0x4016u)
	{
		nes->pad_strobe = (value & 1u) != 0;
		nes->pad_shift[0] = nes->pad[0];
		nes->pad_shift[1] = nes->pad[1];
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
	nes_ppu_init(&nes->ppu, &nes->cart);
	nes_apu_init(&nes->apu, NES_SAMPLE_RATE, bus_read, nes);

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
	nes_ppu_reset(&nes->ppu);
	nes_apu_reset(&nes->apu);
}

int
nes_step(nes_t *nes)
{
	int cycles = nes_cpu_step(&nes->cpu);
	if (nes->dma_stall != 0)
	{
		cycles += (int)nes->dma_stall;
		nes->cpu.cycles += nes->dma_stall;
		nes->dma_stall = 0;
	}
	// The APU runs a cycle at a time; a DMC fetch steals CPU cycles that the APU and PPU then also see.
	for (int left = cycles; left > 0; left--)
	{
		nes_apu_tick(&nes->apu);
		if (nes->apu.dmc_stall != 0)
		{
			left += (int)nes->apu.dmc_stall;
			cycles += (int)nes->apu.dmc_stall;
			nes->cpu.cycles += nes->apu.dmc_stall;
			nes->apu.dmc_stall = 0;
		}
	}
	nes->cpu.irq = (nes->cpu.irq & ~(NES_IRQ_FRAME | NES_IRQ_DMC)) | nes->apu.irq;
	for (int i = 0; i < cycles * 3; i++)
	{
		nes_ppu_tick(&nes->ppu);
		// The cartridge may raise its IRQ in the middle of this batch of dots; the CPU samples it
		// before the next instruction, so one copy per dot is enough and cheap.
		nes->cpu.irq = (nes->cpu.irq & ~NES_IRQ_MAPPER) | (nes->cart.irq ? NES_IRQ_MAPPER : 0u);
		if (nes->ppu.nmi)
		{
			nes->ppu.nmi = false;
			nes->cpu.nmi = true;
		}
	}
	return cycles;
}

void
nes_run_frame(nes_t *nes)
{
	nes->ppu.frame_ready = false;
	while (!nes->ppu.frame_ready)
	{
		nes_step(nes);
	}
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

bool
nes_save_path(const char *rom_path, char *out, size_t cap)
{
	const int n = snprintf(out, cap, "%s.sav", rom_path);
	return n > 0 && (size_t)n < cap;
}

nes_err_t
nes_load_save(nes_t *nes, const char *path)
{
	const size_t size = nes->cart.header.prg_ram_size;
	if (!nes->cart.header.battery || size == 0)
	{
		return NES_OK;
	}
	nes_bytes_t bytes = VA_VEC_INIT;
	nes_err_t err = nes_read_file(path, &bytes);
	if (err == NES_OK)
	{
		if (bytes.len == size)
		{
			memcpy(nes->cart.prg_ram, bytes.data, size);
		}
		else
		{
			err = NES_ERR_SIZE;
		}
	}
	else if (err == NES_ERR_IO)
	{
		err = NES_OK; // no save yet
	}
	VA_VEC_DESTROY(&bytes);
	return err;
}

nes_err_t
nes_write_save(const nes_t *nes, const char *path)
{
	const size_t size = nes->cart.header.prg_ram_size;
	if (!nes->cart.header.battery || size == 0)
	{
		return NES_OK;
	}
	FILE *f = fopen(path, "wb");
	if (f == NULL)
	{
		return NES_ERR_IO;
	}
	const size_t put = fwrite(nes->cart.prg_ram, 1, size, f);
	return (fclose(f) == 0 && put == size) ? NES_OK : NES_ERR_IO;
}
