#include "mappers.h"

#include <string.h>

// ---- helpers ---------------------------------------------------------------------------------

static uint8_t
prg_byte(const nes_cart_t *c, size_t bank, size_t bank_size, unsigned offset)
{
	return c->header.prg[(bank * bank_size + offset) % c->header.prg_size];
}

static const uint8_t *
chr_mem(const nes_cart_t *c, size_t *len)
{
	if (c->header.chr_size != 0)
	{
		*len = c->header.chr_size;
		return c->header.chr;
	}
	*len = c->header.chr_ram_size;
	return c->chr_ram;
}

static uint8_t
chr_byte(const nes_cart_t *c, size_t bank, size_t bank_size, unsigned offset)
{
	size_t len = 0;
	const uint8_t *mem = chr_mem(c, &len);
	return mem[(bank * bank_size + offset) % len];
}

static void
chr_store(nes_cart_t *c, uint16_t addr, uint8_t value)
{
	if (c->header.chr_size == 0)
	{
		c->chr_ram[addr % c->header.chr_ram_size] = value;
	}
}

// $6000-$7FFF, the same on every board here.
static bool
ram_read(const nes_cart_t *c, uint16_t addr, uint8_t *out)
{
	if (addr >= 0x6000u && addr < 0x8000u && c->header.prg_ram_size != 0)
	{
		*out = c->prg_ram[(size_t)(addr - 0x6000u) % c->header.prg_ram_size];
		return true;
	}
	return false;
}

static void
ram_write(nes_cart_t *c, uint16_t addr, uint8_t value)
{
	if (addr >= 0x6000u && addr < 0x8000u && c->header.prg_ram_size != 0)
	{
		c->prg_ram[(size_t)(addr - 0x6000u) % c->header.prg_ram_size] = value;
	}
}

static bool
init_none(nes_cart_t *cart, va_arena_t *arena)
{
	(void)cart;
	(void)arena;
	return true;
}

// Boards whose whole state is a few bytes keep them here.
typedef struct simple_state_s
{
	unsigned prg;  // selected PRG bank
	unsigned chr;  // selected CHR bank
	unsigned chr1; // second CHR bank, on the boards that have two
} simple_state_t;

static bool
init_simple(nes_cart_t *cart, va_arena_t *arena)
{
	cart->state = VA_ARENA_PUSH_STRUCT_ZERO(arena, simple_state_t);
	return cart->state != NULL;
}

static uint8_t
ppu_read_chr8(nes_cart_t *cart, uint16_t addr)
{
	return chr_byte(cart, ((const simple_state_t *)cart->state)->chr, NES_CHR_BANK, addr);
}

static void
ppu_write_chr(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	chr_store(cart, addr, value);
}

// ---- mapper 0: NROM --------------------------------------------------------------------------

static uint8_t
nrom_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	if (addr >= 0x8000u)
	{
		// 16 KiB images are mirrored into both halves.
		return cart->header.prg[(size_t)(addr & 0x7FFFu) % cart->header.prg_size];
	}
	ram_read(cart, addr, &open_bus);
	return open_bus;
}

static void
nrom_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	ram_write(cart, addr, value);
}

static uint8_t
nrom_ppu_read(nes_cart_t *cart, uint16_t addr)
{
	return chr_byte(cart, 0, NES_CHR_BANK, addr);
}

static const nes_mapper_ops_t nrom = {
	"NROM", init_none, nrom_cpu_read, nrom_cpu_write, nrom_ppu_read, ppu_write_chr, NULL, NULL, 0};

// ---- mapper 2: UxROM -------------------------------------------------------------------------

static uint8_t
uxrom_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	const simple_state_t *s = (const simple_state_t *)cart->state;
	if (addr >= 0xC000u)
	{
		return prg_byte(cart, cart->header.prg_size / NES_PRG_BANK - 1, NES_PRG_BANK, addr & 0x3FFFu);
	}
	if (addr >= 0x8000u)
	{
		return prg_byte(cart, s->prg, NES_PRG_BANK, addr & 0x3FFFu);
	}
	ram_read(cart, addr, &open_bus);
	return open_bus;
}

static void
uxrom_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if (addr >= 0x8000u)
	{
		((simple_state_t *)cart->state)->prg = value;
	}
	else
	{
		ram_write(cart, addr, value);
	}
}

static const nes_mapper_ops_t uxrom = {"UxROM",		  init_simple, uxrom_cpu_read, uxrom_cpu_write,		  nrom_ppu_read,
									   ppu_write_chr, NULL,		   NULL,		   sizeof(simple_state_t)};

// ---- mapper 3: CNROM -------------------------------------------------------------------------

static void
cnrom_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if (addr >= 0x8000u)
	{
		((simple_state_t *)cart->state)->chr = value;
	}
	else
	{
		ram_write(cart, addr, value);
	}
}

static const nes_mapper_ops_t cnrom = {"CNROM",		  init_simple, nrom_cpu_read, cnrom_cpu_write,		 ppu_read_chr8,
									   ppu_write_chr, NULL,		   NULL,		  sizeof(simple_state_t)};

// ---- mapper 7: AxROM -------------------------------------------------------------------------

static uint8_t
axrom_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	if (addr >= 0x8000u)
	{
		return prg_byte(cart, ((const simple_state_t *)cart->state)->prg, 2 * NES_PRG_BANK, addr & 0x7FFFu);
	}
	ram_read(cart, addr, &open_bus);
	return open_bus;
}

static void
axrom_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if (addr >= 0x8000u)
	{
		((simple_state_t *)cart->state)->prg = value & 7u;
		cart->mirror = (value & 0x10u) != 0 ? NES_MIRROR_SINGLE_HI : NES_MIRROR_SINGLE_LO;
	}
	else
	{
		ram_write(cart, addr, value);
	}
}

static const nes_mapper_ops_t axrom = {"AxROM",		  init_simple, axrom_cpu_read, axrom_cpu_write,		  nrom_ppu_read,
									   ppu_write_chr, NULL,		   NULL,		   sizeof(simple_state_t)};

// ---- mapper 66: GxROM ------------------------------------------------------------------------

static void
gxrom_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if (addr >= 0x8000u)
	{
		simple_state_t *s = (simple_state_t *)cart->state;
		s->prg = (value >> 4) & 3u;
		s->chr = value & 3u;
	}
	else
	{
		ram_write(cart, addr, value);
	}
}

static const nes_mapper_ops_t gxrom = {"GxROM",		  init_simple, axrom_cpu_read, gxrom_cpu_write,		  ppu_read_chr8,
									   ppu_write_chr, NULL,		   NULL,		   sizeof(simple_state_t)};

// ---- mapper 1: MMC1 --------------------------------------------------------------------------

typedef struct mmc1_s
{
	uint8_t shift; // collects five bits, LSB first; bit 7 marks an empty register
	uint8_t count;
	uint8_t control;
	uint8_t chr0;
	uint8_t chr1;
	uint8_t prg;
	uint64_t last_write; // CPU cycle of the previous write to $8000-$FFFF
} mmc1_t;

static bool
mmc1_init(nes_cart_t *cart, va_arena_t *arena)
{
	mmc1_t *m = VA_ARENA_PUSH_STRUCT_ZERO(arena, mmc1_t);
	if (m == NULL)
	{
		return false;
	}
	m->control = 0x0C; // PRG mode 3: first bank switchable, last bank fixed
	cart->state = m;
	return true;
}

static uint8_t
mmc1_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	const mmc1_t *m = (const mmc1_t *)cart->state;
	if (addr < 0x8000u)
	{
		if ((m->prg & 0x10u) == 0) // PRG-RAM disable (MMC1B)
		{
			ram_read(cart, addr, &open_bus);
		}
		return open_bus;
	}
	// SUROM boards (512 KiB) take the 256 KiB half from bit 4 of a CHR register.
	const size_t outer = cart->header.prg_size > 262144u ? (size_t)(m->chr0 & 0x10u) : 0;
	const size_t last = (cart->header.prg_size > 262144u ? 262144u : cart->header.prg_size) / NES_PRG_BANK - 1;
	const size_t sel = m->prg & 0x0Fu;
	const unsigned mode = (m->control >> 2) & 3u;
	const unsigned off = addr & 0x3FFFu;
	size_t bank = 0;
	if (mode < 2)
	{
		bank = (sel & ~(size_t)1) + ((addr >= 0xC000u) ? 1u : 0u); // 32 KiB: the low bit is ignored
	}
	else if (mode == 2)
	{
		bank = addr >= 0xC000u ? sel : 0; // first bank fixed at $8000
	}
	else
	{
		bank = addr >= 0xC000u ? last : sel; // last bank fixed at $C000
	}
	return prg_byte(cart, outer + bank, NES_PRG_BANK, off);
}

static void
mmc1_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	mmc1_t *m = (mmc1_t *)cart->state;
	if (addr < 0x8000u)
	{
		if ((m->prg & 0x10u) == 0)
		{
			ram_write(cart, addr, value);
		}
		return;
	}
	// A read-modify-write instruction writes twice in a row; the chip only sees the first.
	const bool back_to_back = cart->cycle - m->last_write < 2;
	m->last_write = cart->cycle;
	if (back_to_back)
	{
		return;
	}
	if ((value & 0x80u) != 0)
	{
		m->shift = 0;
		m->count = 0;
		m->control |= 0x0C;
		return;
	}
	m->shift = (uint8_t)((m->shift >> 1) | ((value & 1u) << 4));
	if (++m->count < 5)
	{
		return;
	}
	const uint8_t v = m->shift;
	m->shift = 0;
	m->count = 0;
	switch ((addr >> 13) & 3u)
	{
	case 0:
		m->control = v;
		switch (v & 3u)
		{
		case 0:
			cart->mirror = NES_MIRROR_SINGLE_LO;
			break;
		case 1:
			cart->mirror = NES_MIRROR_SINGLE_HI;
			break;
		case 2:
			cart->mirror = NES_MIRROR_VERTICAL;
			break;
		default:
			cart->mirror = NES_MIRROR_HORIZONTAL;
			break;
		}
		break;
	case 1:
		m->chr0 = v;
		break;
	case 2:
		m->chr1 = v;
		break;
	default:
		m->prg = v;
		break;
	}
}

static uint8_t
mmc1_ppu_read(nes_cart_t *cart, uint16_t addr)
{
	const mmc1_t *m = (const mmc1_t *)cart->state;
	if ((m->control & 0x10u) == 0)
	{
		return chr_byte(cart, m->chr0 >> 1, NES_CHR_BANK, addr); // 8 KiB mode ignores the low bit
	}
	return chr_byte(cart, addr < 0x1000u ? m->chr0 : m->chr1, 4096, addr & 0x0FFFu);
}

static const nes_mapper_ops_t mmc1 = {"MMC1",		 mmc1_init, mmc1_cpu_read, mmc1_cpu_write, mmc1_ppu_read,
									  ppu_write_chr, NULL,		NULL,		   sizeof(mmc1_t)};

// ---- mapper 4: MMC3 --------------------------------------------------------------------------

#define MMC3_A12_FILTER 9u // PPU dots A12 must stay low before a rise counts (3 CPU cycles)

typedef struct mmc3_s
{
	uint8_t select;
	uint8_t reg[8];
	uint8_t latch;
	uint8_t counter;
	bool reload;
	bool irq_enable;
	bool a12_high;
	uint64_t low_since; // PPU dot at which A12 was first seen low
} mmc3_t;

static bool
mmc3_init(nes_cart_t *cart, va_arena_t *arena)
{
	mmc3_t *m = VA_ARENA_PUSH_STRUCT_ZERO(arena, mmc3_t);
	if (m == NULL)
	{
		return false;
	}
	m->reg[6] = 0;
	m->reg[7] = 1;
	cart->state = m;
	return true;
}

static uint8_t
mmc3_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	const mmc3_t *m = (const mmc3_t *)cart->state;
	if (addr < 0x8000u)
	{
		ram_read(cart, addr, &open_bus);
		return open_bus;
	}
	const size_t banks = cart->header.prg_size / 8192u;
	const bool swap = (m->select & 0x40u) != 0;
	size_t bank = 0;
	switch ((addr >> 13) & 3u)
	{
	case 0:
		bank = swap ? banks - 2 : m->reg[6];
		break;
	case 1:
		bank = m->reg[7];
		break;
	case 2:
		bank = swap ? m->reg[6] : banks - 2;
		break;
	default:
		bank = banks - 1;
		break;
	}
	return prg_byte(cart, bank, 8192, addr & 0x1FFFu);
}

static void
mmc3_clock_irq(nes_cart_t *cart, mmc3_t *m)
{
	if (m->counter == 0 || m->reload)
	{
		m->counter = m->latch;
		m->reload = false;
	}
	else
	{
		m->counter--;
	}
	if (m->counter == 0 && m->irq_enable)
	{
		cart->irq = true;
	}
}

static void
mmc3_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	mmc3_t *m = (mmc3_t *)cart->state;
	if (addr < 0x8000u)
	{
		ram_write(cart, addr, value);
		return;
	}
	const bool odd = (addr & 1u) != 0;
	switch ((addr >> 13) & 3u)
	{
	case 0:
		if (odd)
		{
			m->reg[m->select & 7u] = value;
		}
		else
		{
			m->select = value;
		}
		break;
	case 1:
		if (!odd && cart->header.mirror != NES_MIRROR_FOUR)
		{
			cart->mirror = (value & 1u) != 0 ? NES_MIRROR_HORIZONTAL : NES_MIRROR_VERTICAL;
		}
		break; // odd: PRG-RAM protect, not emulated
	case 2:
		if (odd)
		{
			m->counter = 0;
			m->reload = true;
		}
		else
		{
			m->latch = value;
		}
		break;
	default:
		m->irq_enable = odd;
		if (!odd)
		{
			cart->irq = false;
		}
		break;
	}
}

static uint8_t
mmc3_ppu_read(nes_cart_t *cart, uint16_t addr)
{
	const mmc3_t *m = (const mmc3_t *)cart->state;
	// Inversion swaps the two halves of the pattern space.
	const unsigned a = (m->select & 0x80u) != 0 ? (unsigned)addr ^ 0x1000u : addr;
	const unsigned slot = a >> 10; // 1 KiB slots 0-7
	size_t bank = 0;
	if (slot < 4)
	{
		bank = (size_t)(m->reg[slot >> 1] & 0xFEu) + (slot & 1u); // R0 and R1 are 2 KiB: low bit ignored
	}
	else
	{
		bank = m->reg[slot - 2];
	}
	return chr_byte(cart, bank, 1024, a & 0x3FFu);
}

static void
mmc3_ppu_bus(nes_cart_t *cart, uint16_t addr, uint64_t dot)
{
	mmc3_t *m = (mmc3_t *)cart->state;
	if ((addr & 0x1000u) != 0 && addr < 0x2000u)
	{
		if (!m->a12_high && dot - m->low_since >= MMC3_A12_FILTER)
		{
			mmc3_clock_irq(cart, m);
		}
		m->a12_high = true;
	}
	else if (m->a12_high)
	{
		m->a12_high = false;
		m->low_since = dot;
	}
}

static const nes_mapper_ops_t mmc3 = {"MMC3",		 mmc3_init,	   mmc3_cpu_read, mmc3_cpu_write, mmc3_ppu_read,
									  ppu_write_chr, mmc3_ppu_bus, NULL,		  sizeof(mmc3_t)};

// ---- mapper 11: Color Dreams -----------------------------------------------------------------

static void
colordreams_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if (addr >= 0x8000u)
	{
		simple_state_t *s = (simple_state_t *)cart->state;
		s->prg = value & 3u;
		s->chr = value >> 4;
	}
	else
	{
		ram_write(cart, addr, value);
	}
}

static const nes_mapper_ops_t colordreams = {
	"Color Dreams", init_simple, axrom_cpu_read, colordreams_cpu_write, ppu_read_chr8,
	ppu_write_chr,	NULL,		 NULL,			 sizeof(simple_state_t)};

// ---- mapper 34: BNROM and NINA-001 -----------------------------------------------------------

// BNROM has CHR-RAM and a 32 KiB PRG register at $8000-$FFFF. NINA-001 has CHR-ROM, PRG-RAM, and its
// registers overlap the top of the RAM: $7FFD PRG, $7FFE and $7FFF the two 4 KiB CHR banks.
static void
bnrom_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	simple_state_t *s = (simple_state_t *)cart->state;
	if (cart->header.chr_size == 0)
	{
		if (addr >= 0x8000u)
		{
			s->prg = value;
		}
		else
		{
			ram_write(cart, addr, value);
		}
		return;
	}
	ram_write(cart, addr, value);
	if (addr == 0x7FFDu)
	{
		s->prg = value;
	}
	else if (addr == 0x7FFEu)
	{
		s->chr = value;
	}
	else if (addr == 0x7FFFu)
	{
		s->chr1 = value;
	}
}

static uint8_t
bnrom_ppu_read(nes_cart_t *cart, uint16_t addr)
{
	const simple_state_t *s = (const simple_state_t *)cart->state;
	if (cart->header.chr_size == 0)
	{
		return chr_byte(cart, 0, NES_CHR_BANK, addr);
	}
	return chr_byte(cart, addr < 0x1000u ? s->chr : s->chr1, 4096, addr & 0x0FFFu);
}

static const nes_mapper_ops_t bnrom = {
	"BNROM",	   init_simple, axrom_cpu_read, bnrom_cpu_write,	   bnrom_ppu_read,
	ppu_write_chr, NULL,		NULL,			sizeof(simple_state_t)};

// ---- mapper 71: Camerica ---------------------------------------------------------------------

static void
camerica_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if (addr >= 0xC000u)
	{
		((simple_state_t *)cart->state)->prg = value;
	}
	else if (addr >= 0x9000u && addr < 0xA000u) // Fire Hawk only
	{
		cart->mirror = (value & 0x10u) != 0 ? NES_MIRROR_SINGLE_HI : NES_MIRROR_SINGLE_LO;
	}
	else if (addr < 0x8000u)
	{
		ram_write(cart, addr, value);
	}
}

static const nes_mapper_ops_t camerica = {
	"Camerica",	   init_simple, uxrom_cpu_read, camerica_cpu_write,	   nrom_ppu_read,
	ppu_write_chr, NULL,		NULL,			sizeof(simple_state_t)};

// ---- mapper 79: NINA-03 and NINA-06 ----------------------------------------------------------

static void
nina_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	if ((addr & 0xE100u) == 0x4100u)
	{
		simple_state_t *s = (simple_state_t *)cart->state;
		s->prg = (value >> 3) & 1u;
		s->chr = value & 7u;
	}
	else if (addr >= 0x6000u && addr < 0x8000u)
	{
		ram_write(cart, addr, value);
	}
}

static const nes_mapper_ops_t nina = {"NINA-03/06",	 init_simple, axrom_cpu_read, nina_cpu_write,		 ppu_read_chr8,
									  ppu_write_chr, NULL,		  NULL,			  sizeof(simple_state_t)};

// ---- mapper 180: UNROM with the switchable bank at $C000 -------------------------------------

static uint8_t
unrom180_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	if (addr >= 0xC000u)
	{
		return prg_byte(cart, ((const simple_state_t *)cart->state)->prg, NES_PRG_BANK, addr & 0x3FFFu);
	}
	if (addr >= 0x8000u)
	{
		return prg_byte(cart, 0, NES_PRG_BANK, addr & 0x3FFFu);
	}
	ram_read(cart, addr, &open_bus);
	return open_bus;
}

static const nes_mapper_ops_t unrom180 = {
	"UNROM (180)", init_simple, unrom180_cpu_read,	   uxrom_cpu_write, nrom_ppu_read, ppu_write_chr,
	NULL,		   NULL,		sizeof(simple_state_t)};

// ---- mapper 9 and 10: MMC2 and MMC4 ----------------------------------------------------------

typedef struct mmc2_s
{
	uint8_t prg;
	uint8_t chr[2][2]; // [half][0: latch $FD, 1: latch $FE]
	uint8_t latch[2];  // which of the two the half uses now
	bool four_k_prg;   // MMC4: 16 KiB PRG banks
} mmc2_t;

static bool
mmc2_init(nes_cart_t *cart, va_arena_t *arena)
{
	mmc2_t *m = VA_ARENA_PUSH_STRUCT_ZERO(arena, mmc2_t);
	if (m == NULL)
	{
		return false;
	}
	m->latch[0] = 1;
	m->latch[1] = 1;
	m->four_k_prg = cart->header.mapper == 10;
	cart->state = m;
	return true;
}

static uint8_t
mmc2_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	const mmc2_t *m = (const mmc2_t *)cart->state;
	if (addr < 0x8000u)
	{
		ram_read(cart, addr, &open_bus);
		return open_bus;
	}
	if (m->four_k_prg)
	{
		const size_t bank = addr >= 0xC000u ? cart->header.prg_size / NES_PRG_BANK - 1 : m->prg;
		return prg_byte(cart, bank, NES_PRG_BANK, addr & 0x3FFFu);
	}
	const size_t banks = cart->header.prg_size / 8192u;
	const size_t bank = addr < 0xA000u ? m->prg : banks - 3 + ((addr - 0xA000u) >> 13);
	return prg_byte(cart, bank, 8192, addr & 0x1FFFu);
}

static void
mmc2_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	mmc2_t *m = (mmc2_t *)cart->state;
	if (addr < 0x8000u)
	{
		ram_write(cart, addr, value);
		return;
	}
	switch ((addr >> 12) & 7u)
	{
	case 2:
		m->prg = value & 0x0Fu;
		break;
	case 3:
		m->chr[0][0] = value & 0x1Fu;
		break;
	case 4:
		m->chr[0][1] = value & 0x1Fu;
		break;
	case 5:
		m->chr[1][0] = value & 0x1Fu;
		break;
	case 6:
		m->chr[1][1] = value & 0x1Fu;
		break;
	case 7:
		cart->mirror = (value & 1u) != 0 ? NES_MIRROR_HORIZONTAL : NES_MIRROR_VERTICAL;
		break;
	default:
		break;
	}
}

// The fetch of the tile's second plane ($xFD8-$xFDF, $xFE8-$xFEF) flips the latch for the NEXT fetch.
static uint8_t
mmc2_ppu_read(nes_cart_t *cart, uint16_t addr)
{
	mmc2_t *m = (mmc2_t *)cart->state;
	const unsigned half = (addr >> 12) & 1u;
	const uint8_t value = chr_byte(cart, m->chr[half][m->latch[half]], 4096, addr & 0x0FFFu);
	const unsigned tile = addr & 0x0FF8u;
	if (tile == 0x0FD8u)
	{
		m->latch[half] = 0;
	}
	else if (tile == 0x0FE8u)
	{
		m->latch[half] = 1;
	}
	return value;
}

static const nes_mapper_ops_t mmc2 = {"MMC2/MMC4",	 mmc2_init, mmc2_cpu_read, mmc2_cpu_write, mmc2_ppu_read,
									  ppu_write_chr, NULL,		NULL,		   sizeof(mmc2_t)};

// ---- mapper 206: Namco 108 (MMC3 without IRQ, mirroring and modes) ---------------------------

static void
namco108_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	mmc3_t *m = (mmc3_t *)cart->state;
	if (addr < 0x8000u)
	{
		ram_write(cart, addr, value);
	}
	else if (addr < 0xA000u)
	{
		if ((addr & 1u) != 0)
		{
			m->reg[m->select & 7u] = value;
		}
		else
		{
			m->select = value & 7u; // no PRG or CHR mode bits
		}
	}
}

static const nes_mapper_ops_t namco108 = {"Namco 108",	 mmc3_init, mmc3_cpu_read, namco108_cpu_write, mmc3_ppu_read,
										  ppu_write_chr, NULL,		NULL,		   sizeof(mmc3_t)};

// ---- mapper 40: NTDEC 2722 (the SMB2 pirate cartridge) ---------------------------------------

typedef struct ntdec_s
{
	uint8_t bank; // 8 KiB bank at $C000
	bool irq_enable;
	uint16_t counter; // counts CPU cycles up to 4096
} ntdec_t;

static bool
ntdec_init(nes_cart_t *cart, va_arena_t *arena)
{
	cart->state = VA_ARENA_PUSH_STRUCT_ZERO(arena, ntdec_t);
	return cart->state != NULL;
}

static uint8_t
ntdec_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	const ntdec_t *m = (const ntdec_t *)cart->state;
	size_t bank = 0;
	switch ((addr >> 13) & 7u)
	{
	case 3: // $6000
		bank = 6;
		break;
	case 4:
		bank = 4;
		break;
	case 5:
		bank = 5;
		break;
	case 6:
		bank = m->bank;
		break;
	case 7:
		bank = 7;
		break;
	default:
		return open_bus;
	}
	return prg_byte(cart, bank, 8192, addr & 0x1FFFu);
}

static void
ntdec_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	ntdec_t *m = (ntdec_t *)cart->state;
	switch ((addr >> 13) & 7u)
	{
	case 4: // $8000: acknowledge and stop
		m->irq_enable = false;
		m->counter = 0;
		cart->irq = false;
		break;
	case 5: // $A000: start
		m->irq_enable = true;
		break;
	case 7: // $E000: the switchable bank
		m->bank = value & 7u;
		break;
	default:
		break;
	}
}

static void
ntdec_tick(nes_cart_t *cart)
{
	ntdec_t *m = (ntdec_t *)cart->state;
	if (m->irq_enable && ++m->counter >= 4096u)
	{
		m->irq_enable = false;
		m->counter = 0;
		cart->irq = true;
	}
}

static const nes_mapper_ops_t ntdec = {"NTDEC 2722",  ntdec_init, ntdec_cpu_read, ntdec_cpu_write, nrom_ppu_read,
									   ppu_write_chr, NULL,		  ntdec_tick,	  sizeof(ntdec_t)};

// ---- mapper 69: Sunsoft FME-7 ----------------------------------------------------------------

typedef struct fme7_s
{
	uint8_t command;
	uint8_t chr[8];
	uint8_t prg[4]; // [0]: the $6000 register, [1..3]: $8000, $A000, $C000
	uint8_t irq_control;
	uint16_t counter;
} fme7_t;

static bool
fme7_init(nes_cart_t *cart, va_arena_t *arena)
{
	cart->state = VA_ARENA_PUSH_STRUCT_ZERO(arena, fme7_t);
	return cart->state != NULL;
}

static uint8_t
fme7_cpu_read(nes_cart_t *cart, uint16_t addr, uint8_t open_bus)
{
	const fme7_t *m = (const fme7_t *)cart->state;
	if (addr < 0x6000u)
	{
		return open_bus;
	}
	if (addr < 0x8000u)
	{
		if ((m->prg[0] & 0x40u) == 0)
		{
			return prg_byte(cart, m->prg[0] & 0x3Fu, 8192, addr & 0x1FFFu);
		}
		if ((m->prg[0] & 0x80u) != 0)
		{
			ram_read(cart, addr, &open_bus);
		}
		return open_bus;
	}
	const size_t slot = (addr >> 13) & 3u;
	const size_t bank = slot == 3 ? cart->header.prg_size / 8192u - 1 : m->prg[slot + 1] & 0x3Fu;
	return prg_byte(cart, bank, 8192, addr & 0x1FFFu);
}

static void
fme7_cpu_write(nes_cart_t *cart, uint16_t addr, uint8_t value)
{
	fme7_t *m = (fme7_t *)cart->state;
	if (addr < 0x6000u)
	{
		return;
	}
	if (addr < 0x8000u)
	{
		if ((m->prg[0] & 0xC0u) == 0xC0u)
		{
			ram_write(cart, addr, value);
		}
		return;
	}
	if (addr < 0xA000u)
	{
		m->command = value & 0x0Fu;
		return;
	}
	if (addr >= 0xC000u)
	{
		return; // the sound chip's registers (FME-7 has none)
	}
	switch (m->command)
	{
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
	case 6:
	case 7:
		m->chr[m->command] = value;
		break;
	case 8:
	case 9:
	case 10:
	case 11:
		m->prg[m->command - 8] = value;
		break;
	case 12:
		switch (value & 3u)
		{
		case 0:
			cart->mirror = NES_MIRROR_VERTICAL;
			break;
		case 1:
			cart->mirror = NES_MIRROR_HORIZONTAL;
			break;
		case 2:
			cart->mirror = NES_MIRROR_SINGLE_LO;
			break;
		default:
			cart->mirror = NES_MIRROR_SINGLE_HI;
			break;
		}
		break;
	case 13:
		m->irq_control = value;
		cart->irq = false;
		break;
	case 14:
		m->counter = (uint16_t)((m->counter & 0xFF00u) | value);
		break;
	default:
		m->counter = (uint16_t)((m->counter & 0x00FFu) | ((unsigned)value << 8));
		break;
	}
}

static uint8_t
fme7_ppu_read(nes_cart_t *cart, uint16_t addr)
{
	const fme7_t *m = (const fme7_t *)cart->state;
	return chr_byte(cart, m->chr[addr >> 10], 1024, addr & 0x3FFu);
}

static void
fme7_tick(nes_cart_t *cart)
{
	fme7_t *m = (fme7_t *)cart->state;
	if ((m->irq_control & 1u) == 0)
	{
		return;
	}
	if (m->counter-- == 0 && (m->irq_control & 0x80u) != 0)
	{
		cart->irq = true;
	}
}

static const nes_mapper_ops_t fme7 = {"FME-7",		 fme7_init, fme7_cpu_read, fme7_cpu_write, fme7_ppu_read,
									  ppu_write_chr, NULL,		fme7_tick,	   sizeof(fme7_t)};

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
	} boards[] = {{0, &nrom},  {1, &mmc1},		{2, &uxrom},		{3, &cnrom},	  {4, &mmc3},	   {7, &axrom},
				  {9, &mmc2},  {10, &mmc2},		{11, &colordreams}, {34, &bnrom},	  {40, &ntdec},	   {66, &gxrom},
				  {69, &fme7}, {71, &camerica}, {79, &nina},		{180, &unrom180}, {206, &namco108}};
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
