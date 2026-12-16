#include "nes.h"

#include <stdio.h>
#include <string.h>

#define NES_ARENA_RESERVE ((size_t)256 << 20)
#define NES_ARENA_STEP	  ((size_t)1 << 20)

// Where the CPU's bus access falls inside its cycle: the PPU has run this many of the cycle's 3 dots
// by then, and runs the rest afterwards. 2 is what blargg's interrupt and vblank timing ROMs agree on.
#define DOTS_BEFORE_ACCESS 2

static void
run_dots(nes_t *nes, int dots)
{
	for (int i = 0; i < dots; i++)
	{
		nes_ppu_tick(&nes->ppu);
		nes->cpu.irq = (nes->cpu.irq & ~NES_IRQ_MAPPER) | (nes->cart.irq ? NES_IRQ_MAPPER : 0u);
		if (nes->ppu.nmi)
		{
			nes->ppu.nmi = false;
			nes->cpu.nmi = true;
		}
	}
}

// The CPU's per-cycle hook. A DMC sample fetch (started by the APU tick) stalls the CPU, so the
// cycles it steals run here, on the machine, and count as CPU cycles.
static void
bus_tick(void *ctx, bool second_half)
{
	nes_t *nes = (nes_t *)ctx;
	if (second_half)
	{
		run_dots(nes, 3 - DOTS_BEFORE_ACCESS);
		return;
	}
	nes_apu_tick(&nes->apu);
	nes->cpu.irq = (nes->cpu.irq & ~(NES_IRQ_FRAME | NES_IRQ_DMC)) | nes->apu.irq;
	run_dots(nes, DOTS_BEFORE_ACCESS);
	while (nes->apu.dmc_stall != 0)
	{
		nes->apu.dmc_stall--;
		nes->cpu.cycles++;
		run_dots(nes, 3 - DOTS_BEFORE_ACCESS);
		nes_apu_tick(&nes->apu);
		nes->cpu.irq = (nes->cpu.irq & ~(NES_IRQ_FRAME | NES_IRQ_DMC)) | nes->apu.irq;
		run_dots(nes, DOTS_BEFORE_ACCESS);
	}
}

// A cycle the CPU spends halted (DMA): time passes, the CPU does not run.
static void
stolen_cycle(nes_t *nes)
{
	nes->cpu.cycles++;
	bus_tick(nes, false);
	bus_tick(nes, true);
}

// A PPU access right after vblank began can cancel the NMI that has not been taken yet.
static void
take_back_nmi(nes_t *nes)
{
	if (nes->ppu.nmi_cancel)
	{
		nes->ppu.nmi_cancel = false;
		nes->cpu.nmi = false;
	}
}

// $4014: copies a page into OAM. A halt cycle (and one more to line up with a read cycle when the
// write landed on an odd cycle), then 256 read/write pairs.
static void
oam_dma(nes_t *nes, uint8_t value)
{
	const uint16_t page = (uint16_t)(value << 8);
	const bool nmi_before = nes->cpu.nmi;
	const uint32_t irq_before = nes->cpu.irq;
	stolen_cycle(nes);
	if ((nes->cpu.cycles & 1u) != 0) // the next cycle must be a read cycle (even)
	{
		stolen_cycle(nes);
	}
	for (unsigned i = 0; i < 256; i++)
	{
		stolen_cycle(nes);
		const uint8_t byte = nes_read(nes, (uint16_t)(page + i));
		stolen_cycle(nes);
		nes->ppu.oam[(uint8_t)(nes->ppu.oam_addr + i)] = byte;
	}
	// The CPU does not poll while halted: what rose meanwhile is not seen until the instruction after
	// the one the DMA interrupted has run.
	nes->cpu.late_nmi = nes->cpu.late_nmi || (nes->cpu.nmi && !nmi_before);
	nes->cpu.late_irq |= nes->cpu.irq & ~irq_before;
	nes->cpu.late_keep = true;
	nes->open_bus = value;
}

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
		take_back_nmi(nes);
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
		take_back_nmi(nes);
	}
	else if ((addr >= 0x4000u && addr <= 0x4013u) || addr == 0x4015u || addr == 0x4017u)
	{
		nes_apu_write(&nes->apu, addr, value);
	}
	else if (addr == 0x4014u)
	{
		oam_dma(nes, value);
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

	const nes_bus_t bus = {bus_read, bus_write, nes, bus_tick};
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
	const uint64_t before = nes->cpu.cycles;
	(void)nes_cpu_step(&nes->cpu);
	return (int)(nes->cpu.cycles - before);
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
