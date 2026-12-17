#include "nes.h"

#include <stdio.h>
#include <stdlib.h>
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

static void
cart_tick(nes_t *nes)
{
	if (nes->cart.ops->cpu_tick != NULL)
	{
		nes->cart.ops->cpu_tick(&nes->cart);
		nes->cpu.irq = (nes->cpu.irq & ~NES_IRQ_MAPPER) | (nes->cart.irq ? NES_IRQ_MAPPER : 0u);
	}
}

// The first half of a cycle, up to the bus access: the APU, the mapper and the PPU dots before it.
static void
cycle_first_half(nes_t *nes)
{
	nes_apu_tick(&nes->apu);
	cart_tick(nes);
	nes->cpu.irq = (nes->cpu.irq & ~(NES_IRQ_FRAME | NES_IRQ_DMC)) | nes->apu.irq;
	run_dots(nes, DOTS_BEFORE_ACCESS);
}

// A cycle the CPU spends halted (DMA): time passes, the CPU does not run.
static void
stolen_cycle(nes_t *nes)
{
	nes->cpu.cycles++;
	cycle_first_half(nes);
	run_dots(nes, 3 - DOTS_BEFORE_ACCESS);
}

// The DMC's sample fetch. It halts the CPU at its next read cycle (a write makes it wait). The halt cycle is
// that read cycle itself, then comes a dummy cycle, an alignment cycle when the get would land on a put
// cycle, and the get: 3 or 4 cycles stolen. The halted cycles repeat the CPU's read, so a register with side
// effects is read 2 or 3 times before the real access; the controllers only see consecutive reads of their
// address as one.
static void
dmc_dma(nes_t *nes)
{
	nes_cpu_t *c = &nes->cpu;
	const uint16_t addr = c->access_addr;
	const bool repeat = c->access_real;
	const bool controller = addr == 0x4016u || addr == 0x4017u;
	const unsigned steal = ((c->cycles - 1u) & 1u) == 0 ? 3u : 4u;
	for (unsigned k = 0; k < steal; k++)
	{
		if (k + 1 == steal)
		{
			nes_apu_dmc_complete(&nes->apu);
		}
		else if (repeat && (!controller || k == 0))
		{
			(void)nes_read(nes, addr);
		}
		run_dots(nes, 3 - DOTS_BEFORE_ACCESS);
		c->cycles++;
		cycle_first_half(nes);
	}
}

// The CPU's per-cycle hook.
static void
bus_tick(void *ctx, bool second_half)
{
	nes_t *nes = (nes_t *)ctx;
	if (second_half)
	{
		run_dots(nes, 3 - DOTS_BEFORE_ACCESS);
		return;
	}
	cycle_first_half(nes);
	if (nes->apu.dmc_request && !nes->cpu.access_write)
	{
		dmc_dma(nes);
	}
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

// One cycle of OAM DMA. A DMC request that is already pending counts the cycle toward its own halt and dummy
// cycles (`dmc_wait` of them), whatever the cycle is; one that rises during it starts counting at the next.
static void
dma_cycle(nes_t *nes, unsigned *dmc_wait)
{
	const bool pending = nes->apu.dmc_request;
	if (pending && *dmc_wait > 0)
	{
		(*dmc_wait)--;
	}
	stolen_cycle(nes);
	if (!pending && nes->apu.dmc_request)
	{
		*dmc_wait = 2;
	}
}

// $4014: copies a page into OAM. A halt cycle (and one more to line up with a read cycle when the write landed
// on an odd cycle), then read (get) and write (put) cycles. A DMC fetch that has served its halt and dummy
// cycles (any DMA cycle counts) takes the next get slot; the copy then idles one put cycle to line up again.
static void
oam_dma(nes_t *nes, uint8_t value)
{
	const uint16_t page = (uint16_t)(value << 8);
	const bool nmi_before = nes->cpu.nmi;
	const uint32_t irq_before = nes->cpu.irq;
	unsigned dmc_wait = nes->apu.dmc_request ? 2u : 0u;
	dma_cycle(nes, &dmc_wait);
	if ((nes->cpu.cycles & 1u) != 0) // the next cycle must be a read cycle (even)
	{
		dma_cycle(nes, &dmc_wait);
	}
	unsigned i = 0;
	bool held = false;
	uint8_t byte = 0;
	while (i < 256 || held || nes->apu.dmc_request)
	{
		if ((nes->cpu.cycles & 1u) == 0) // a get cycle
		{
			if (nes->apu.dmc_request && dmc_wait == 0)
			{
				nes_apu_dmc_complete(&nes->apu);
				dma_cycle(nes, &dmc_wait);
			}
			else if (i < 256 && !held)
			{
				dma_cycle(nes, &dmc_wait);
				byte = nes_read(nes, (uint16_t)(page + i));
				held = true;
			}
			else
			{
				dma_cycle(nes, &dmc_wait);
			}
		}
		else
		{
			dma_cycle(nes, &dmc_wait);
			if (held)
			{
				nes->ppu.oam[(uint8_t)(nes->ppu.oam_addr + i)] = byte;
				held = false;
				i++;
			}
		}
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
		nes->cart.cycle = nes->cpu.cycles;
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

bool
nes_state_path(const char *rom_path, int slot, char *out, size_t cap)
{
	const int n =
		slot <= 0 ? snprintf(out, cap, "%s.state", rom_path) : snprintf(out, cap, "%s.state%d", rom_path, slot);
	return n > 0 && (size_t)n < cap;
}

nes_err_t
nes_write_file(const char *path, const uint8_t *data, size_t len)
{
	FILE *f = fopen(path, "wb");
	if (f == NULL)
	{
		return NES_ERR_IO;
	}
	const size_t put = fwrite(data, 1, len, f);
	return (fclose(f) == 0 && put == len) ? NES_OK : NES_ERR_IO;
}

// ---- save states -----------------------------------------------------------------------------

#define STATE_MAGIC	  0x53534E56u // "VNSS"
#define STATE_VERSION 1u

typedef struct state_header_s
{
	uint32_t magic;
	uint32_t version;
	uint64_t fingerprint;
	uint32_t sizes[7]; // cpu, ppu, apu, cart state, PRG-RAM, CHR-RAM, console bits
} state_header_t;

// What the console keeps outside the chips (the controllers, the bus latch, the cartridge's lines).
typedef struct state_console_s
{
	uint8_t ram[2048];
	uint8_t pad[2];
	uint8_t pad_shift[2];
	uint8_t open_bus;
	bool pad_strobe;
	bool cart_irq;
	nes_mirror_t mirror;
} state_console_t;

static void
state_sizes(const nes_t *nes, uint32_t sizes[7])
{
	sizes[0] = (uint32_t)sizeof nes->cpu;
	sizes[1] = (uint32_t)sizeof nes->ppu;
	sizes[2] = (uint32_t)sizeof nes->apu;
	sizes[3] = (uint32_t)nes->cart.ops->state_size;
	sizes[4] = (uint32_t)nes->cart.header.prg_ram_size;
	sizes[5] = (uint32_t)nes->cart.header.chr_ram_size;
	sizes[6] = (uint32_t)sizeof(state_console_t);
}

// The pieces in blob order: pointer and size of each.
static size_t
state_pieces(const nes_t *nes, const void *piece[7], size_t size[7], state_console_t *console)
{
	memcpy(console->ram, nes->ram, sizeof console->ram);
	memcpy(console->pad, nes->pad, sizeof console->pad);
	memcpy(console->pad_shift, nes->pad_shift, sizeof console->pad_shift);
	console->open_bus = nes->open_bus;
	console->pad_strobe = nes->pad_strobe;
	console->cart_irq = nes->cart.irq;
	console->mirror = nes->cart.mirror;
	uint32_t sizes[7];
	state_sizes(nes, sizes);
	piece[0] = &nes->cpu;
	piece[1] = &nes->ppu;
	piece[2] = &nes->apu;
	piece[3] = nes->cart.state;
	piece[4] = nes->cart.prg_ram;
	piece[5] = nes->cart.chr_ram;
	piece[6] = console;
	size_t total = 0;
	for (size_t i = 0; i < 7; i++)
	{
		size[i] = sizes[i];
		total += sizes[i];
	}
	return total;
}

size_t
nes_state_size(const nes_t *nes)
{
	uint32_t sizes[7];
	state_sizes(nes, sizes);
	size_t total = sizeof(state_header_t);
	for (size_t i = 0; i < 7; i++)
	{
		total += sizes[i];
	}
	return total;
}

nes_err_t
nes_save_state_into(const nes_t *nes, uint8_t *buf, size_t cap, size_t *len)
{
	state_console_t console;
	memset(&console, 0, sizeof console);
	const void *piece[7];
	size_t size[7];
	const size_t total = state_pieces(nes, piece, size, &console);
	if (cap < sizeof(state_header_t) + total)
	{
		return NES_ERR_SIZE;
	}
	state_header_t head;
	memset(&head, 0, sizeof head);
	head.magic = STATE_MAGIC;
	head.version = STATE_VERSION;
	head.fingerprint = nes->fingerprint;
	state_sizes(nes, head.sizes);
	memcpy(buf, &head, sizeof head);
	size_t at = sizeof head;
	for (size_t i = 0; i < 7; i++)
	{
		if (size[i] != 0)
		{
			memcpy(buf + at, piece[i], size[i]);
		}
		at += size[i];
	}
	*len = at;
	return NES_OK;
}

nes_err_t
nes_save_state(const nes_t *nes, uint8_t **out, size_t *len)
{
	const size_t cap = nes_state_size(nes);
	uint8_t *blob = (uint8_t *)malloc(cap);
	if (blob == NULL)
	{
		return NES_ERR_NOMEM;
	}
	const nes_err_t err = nes_save_state_into(nes, blob, cap, len);
	if (err != NES_OK)
	{
		free(blob);
		return err;
	}
	*out = blob;
	return NES_OK;
}

nes_err_t
nes_load_state(nes_t *nes, const uint8_t *data, size_t len)
{
	state_header_t head;
	if (len < sizeof head)
	{
		return NES_ERR_STATE;
	}
	memcpy(&head, data, sizeof head);
	uint32_t want[7];
	state_sizes(nes, want);
	if (head.magic != STATE_MAGIC || head.version != STATE_VERSION || head.fingerprint != nes->fingerprint ||
		memcmp(head.sizes, want, sizeof want) != 0)
	{
		return NES_ERR_STATE;
	}
	size_t total = sizeof head;
	for (size_t i = 0; i < 7; i++)
	{
		total += want[i];
	}
	if (total != len)
	{
		return NES_ERR_STATE;
	}

	// The chips hold pointers into this machine; keep the live ones.
	const nes_bus_t bus = nes->cpu.bus;
	nes_cart_t *cart = nes->ppu.cart;
	uint8_t (*apu_read)(void *, uint16_t) = nes->apu.read;
	void *apu_ctx = nes->apu.read_ctx;

	state_console_t console;
	const uint8_t *at = data + sizeof head;
	memcpy(&nes->cpu, at, want[0]);
	at += want[0];
	memcpy(&nes->ppu, at, want[1]);
	at += want[1];
	memcpy(&nes->apu, at, want[2]);
	at += want[2];
	if (want[3] != 0)
	{
		memcpy(nes->cart.state, at, want[3]);
	}
	at += want[3];
	if (want[4] != 0)
	{
		memcpy(nes->cart.prg_ram, at, want[4]);
	}
	at += want[4];
	if (want[5] != 0)
	{
		memcpy(nes->cart.chr_ram, at, want[5]);
	}
	at += want[5];
	memcpy(&console, at, sizeof console);

	nes->cpu.bus = bus;
	nes->ppu.cart = cart;
	nes->apu.read = apu_read;
	nes->apu.read_ctx = apu_ctx;
	nes->apu.tail = nes->apu.head; // old audio would play after the jump
	memcpy(nes->ram, console.ram, sizeof nes->ram);
	memcpy(nes->pad_shift, console.pad_shift, sizeof nes->pad_shift);
	nes->open_bus = console.open_bus;
	nes->pad_strobe = console.pad_strobe;
	nes->cart.irq = console.cart_irq;
	nes->cart.mirror = console.mirror;
	return NES_OK;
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
