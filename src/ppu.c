#include "ppu.h"

#include <string.h>

const uint32_t nes_palette_rgb[64] = {
	0x666666, 0x002A88, 0x1412A7, 0x3B00A4, 0x5C007E, 0x6E0040, 0x6C0600, 0x561D00, 0x333500, 0x0B4800, 0x005200,
	0x004F08, 0x00404D, 0x000000, 0x000000, 0x000000, 0xADADAD, 0x155FD9, 0x4240FF, 0x7527FE, 0xA01ACC, 0xB71E7B,
	0xB53120, 0x994E00, 0x6B6D00, 0x388700, 0x0C9300, 0x008F32, 0x007C8D, 0x000000, 0x000000, 0x000000, 0xFFFEFF,
	0x64B0FF, 0x9290FF, 0xC676FF, 0xF36AFF, 0xFE6ECC, 0xFE8170, 0xEA9E22, 0xBCBE00, 0x88D800, 0x5CE430, 0x45E082,
	0x48CDDE, 0x4F4F4F, 0x000000, 0x000000, 0xFFFEFF, 0xC0DFFF, 0xD3D2FF, 0xE8C8FF, 0xFBC2FF, 0xFEC4EA, 0xFECCC5,
	0xF7D8A5, 0xE4E594, 0xCFEF96, 0xBDF4AB, 0xB3F3CC, 0xB5EBF2, 0xB8B8B8, 0x000000, 0x000000};

#define LAST_DOT	 340
#define PRE_RENDER	 261
#define VBLANK_LINE	 241
#define RENDER_MASK	 (NES_MASK_BG | NES_MASK_SPR)
#define V_COARSE_X	 0x001Fu
#define V_COARSE_Y	 0x03E0u
#define V_FINE_Y	 0x7000u
#define V_NT_X		 0x0400u
#define V_NT_Y		 0x0800u
#define V_HORIZONTAL (V_COARSE_X | V_NT_X)
#define V_VERTICAL	 (V_COARSE_Y | V_NT_Y | V_FINE_Y)

// Each emphasis bit ($2001 bit 5 red, 6 green, 7 blue) dims the two other channels to about 0.82.
uint32_t
nes_ppu_rgb(uint16_t pixel)
{
	const uint32_t rgb = nes_palette_rgb[pixel & 0x3Fu];
	uint32_t channel[3] = {(rgb >> 16) & 0xFFu, (rgb >> 8) & 0xFFu, rgb & 0xFFu};
	for (unsigned bit = 0; bit < 3; bit++)
	{
		if (((pixel >> (6 + bit)) & 1u) != 0)
		{
			for (unsigned c = 0; c < 3; c++)
			{
				channel[c] = c == bit ? channel[c] : channel[c] * 209u / 256u;
			}
		}
	}
	return (channel[0] << 16) | (channel[1] << 8) | channel[2];
}

// ---- the PPU bus -----------------------------------------------------------------------------

// $1F10, $1F14, $1F18 and $1F1C are the same bytes as $3F00, $3F04, $3F08 and $3F0C.
static unsigned
palette_index(uint16_t addr)
{
	unsigned i = addr & 0x1Fu;
	if ((i & 0x13u) == 0x10u)
	{
		i &= ~0x10u;
	}
	return i;
}

static unsigned
nametable_index(const nes_cart_t *cart, uint16_t addr)
{
	const unsigned table = (addr >> 10) & 3u;
	unsigned bank = 0;
	switch (cart->mirror)
	{
	case NES_MIRROR_HORIZONTAL:
		bank = table >> 1;
		break;
	case NES_MIRROR_VERTICAL:
		bank = table & 1u;
		break;
	case NES_MIRROR_FOUR:
		bank = table;
		break;
	case NES_MIRROR_SINGLE_LO:
		bank = 0;
		break;
	case NES_MIRROR_SINGLE_HI:
		bank = 1;
		break;
	}
	return (bank << 10) | (addr & 0x3FFu);
}

uint8_t
nes_ppu_read(nes_ppu_t *p, uint16_t addr)
{
	addr &= 0x3FFFu;
	if (addr < 0x3000u && p->cart->ops->ppu_bus != NULL)
	{
		p->cart->ops->ppu_bus(p->cart, addr, p->dots);
	}
	if (addr < 0x2000u)
	{
		return p->cart->ops->ppu_read(p->cart, addr);
	}
	if (addr < 0x3F00u)
	{
		return p->vram[nametable_index(p->cart, addr)];
	}
	return p->palette[palette_index(addr)];
}

void
nes_ppu_write(nes_ppu_t *p, uint16_t addr, uint8_t value)
{
	addr &= 0x3FFFu;
	if (addr < 0x3000u && p->cart->ops->ppu_bus != NULL)
	{
		p->cart->ops->ppu_bus(p->cart, addr, p->dots);
	}
	if (addr < 0x2000u)
	{
		p->cart->ops->ppu_write(p->cart, addr, value);
	}
	else if (addr < 0x3F00u)
	{
		p->vram[nametable_index(p->cart, addr)] = value;
	}
	else
	{
		p->palette[palette_index(addr)] = (uint8_t)(value & 0x3Fu);
	}
}

// ---- the registers ---------------------------------------------------------------------------

// After the address register changes the PPU bus carries v (rendering off), which a board watching A12
// sees as an access.
static void
notify_v(nes_ppu_t *p)
{
	const uint16_t addr = p->v & 0x3FFFu;
	if (addr < 0x3000u && p->cart->ops->ppu_bus != NULL)
	{
		p->cart->ops->ppu_bus(p->cart, addr, p->dots);
	}
}

static void
inc_x(nes_ppu_t *p);
static void
inc_y(nes_ppu_t *p);

// The address step after a $2007 access. While the PPU is drawing, v is busy with the fetches, and the access
// bumps coarse X and Y the way the line does instead of adding 1 or 32.
static void
advance_v(nes_ppu_t *p)
{
	if ((p->mask & RENDER_MASK) != 0 && (p->scanline < NES_SCREEN_H || p->scanline == PRE_RENDER))
	{
		inc_x(p);
		inc_y(p);
	}
	else
	{
		p->v = (uint16_t)(p->v + ((p->ctrl & NES_CTRL_INC32) != 0 ? 32u : 1u));
	}
	notify_v(p);
}

#define RB_DELAY 4

// A bit of the register bus that nothing refreshes with a 1 for about 600 ms (3.2 million dots) falls to 0.
#define DECAY_DOTS 3200000u

// The bits in `mask` take the value's bits; the ones set are stamped as fresh.
static void
refresh(nes_ppu_t *p, uint8_t value, uint8_t mask)
{
	p->latch = (uint8_t)((p->latch & ~mask) | (value & mask));
	for (unsigned bit = 0; bit < 8; bit++)
	{
		if (((value & mask) >> bit & 1u) != 0)
		{
			p->latch_at[bit] = p->dots;
		}
	}
}

static void
decay(nes_ppu_t *p)
{
	for (unsigned bit = 0; bit < 8; bit++)
	{
		if ((p->latch >> bit & 1u) != 0 && p->dots - p->latch_at[bit] > DECAY_DOTS)
		{
			p->latch &= (uint8_t)~(1u << bit);
		}
	}
}

uint8_t
nes_ppu_reg_read(nes_ppu_t *p, unsigned reg)
{
	decay(p);
	switch (reg & 7u)
	{
	case 2:
		if (p->scanline == VBLANK_LINE && p->dot == 1)
		{
			p->vbl_skip = true; // read on the dot before: it sees clear and the flag never rises
		}
		else if (p->scanline == VBLANK_LINE && (p->dot == 2 || p->dot == 3))
		{
			p->nmi_cancel = true; // sees the flag, but the NMI is suppressed
		}
		refresh(p, p->status, 0xE0u);
		p->status &= (uint8_t)~NES_STATUS_VBLANK;
		p->w = false;
		break;
	case 4:
		refresh(p, (p->oam_addr & 3u) == 2u ? (uint8_t)(p->oam[p->oam_addr] & 0xE3u) : p->oam[p->oam_addr], 0xFFu);
		// (attribute bits 2-4 do not exist, they read 0)
		break;
	case 7:
	{
		const uint16_t addr = p->v & 0x3FFFu;
		if (addr >= 0x3F00u)
		{
			// Palette reads are not buffered; the buffer fills from the nametable underneath.
			refresh(p, nes_ppu_read(p, addr), 0x3Fu);
			p->read_buf = nes_ppu_read(p, (uint16_t)(addr - 0x1000u));
			p->rb_delay = 0;
		}
		else
		{
			// The fetch lands a few dots after the read: a second read right behind it sees the old buffer, and
			// its own fetch replaces the first one.
			refresh(p, p->read_buf, 0xFFu);
			p->rb_addr = addr;
			p->rb_delay = RB_DELAY;
		}
		advance_v(p);
		break;
	}
	default:
		break; // write-only registers read back the last value on the bus
	}
	return p->latch;
}

void
nes_ppu_reg_write(nes_ppu_t *p, unsigned reg, uint8_t value)
{
	refresh(p, value, 0xFFu);
	switch (reg & 7u)
	{
	case 0:
	{
		// A write lands about a dot later than a read does.
		const bool cleared = p->scanline == PRE_RENDER && p->dot >= 1;
		const bool vbl = (p->status & NES_STATUS_VBLANK) != 0 && !cleared;
		if ((p->ctrl & NES_CTRL_NMI) == 0 && (value & NES_CTRL_NMI) != 0 && vbl)
		{
			p->nmi = true; // enabling NMI during vblank fires at once
		}
		if ((p->ctrl & NES_CTRL_NMI) != 0 && (value & NES_CTRL_NMI) == 0 && p->scanline == VBLANK_LINE && p->dot >= 1 &&
			p->dot <= 3)
		{
			p->nmi_cancel = true; // turned off before the NMI got out
		}
	}
		p->ctrl = value;
		p->t = (uint16_t)((p->t & ~0x0C00u) | ((unsigned)(value & 3u) << 10));
		break;
	case 1:
		p->mask = value;
		break;
	case 3:
		p->oam_addr = value;
		break;
	case 4:
		p->oam[p->oam_addr++] = value;
		break;
	case 5:
		if (!p->w)
		{
			p->t = (uint16_t)((p->t & ~V_COARSE_X) | (value >> 3));
			p->x = value & 7u;
		}
		else
		{
			p->t = (uint16_t)((p->t & ~(V_COARSE_Y | V_FINE_Y)) | ((unsigned)(value & 7u) << 12) |
							  ((unsigned)(value >> 3) << 5));
		}
		p->w = !p->w;
		break;
	case 6:
		if (!p->w)
		{
			p->t = (uint16_t)((p->t & 0x00FFu) | ((unsigned)(value & 0x3Fu) << 8));
		}
		else
		{
			p->t = (uint16_t)((p->t & 0xFF00u) | value);
			p->v = p->t;
			notify_v(p);
		}
		p->w = !p->w;
		break;
	case 7:
		nes_ppu_write(p, p->v, value);
		advance_v(p);
		break;
	default:
		break; // $2002 is read-only
	}
}

// ---- background ------------------------------------------------------------------------------

static void
inc_x(nes_ppu_t *p)
{
	if ((p->v & V_COARSE_X) == 31u)
	{
		p->v = (uint16_t)((p->v & ~V_COARSE_X) ^ V_NT_X);
	}
	else
	{
		p->v++;
	}
}

static void
inc_y(nes_ppu_t *p)
{
	if ((p->v & V_FINE_Y) != V_FINE_Y)
	{
		p->v = (uint16_t)(p->v + 0x1000u);
		return;
	}
	p->v &= (uint16_t)~V_FINE_Y;
	unsigned y = (p->v & V_COARSE_Y) >> 5;
	if (y == 29u)
	{
		y = 0;
		p->v ^= V_NT_Y;
	}
	else
	{
		y = (y + 1u) & 31u; // row 31 wraps without switching nametable
	}
	p->v = (uint16_t)((p->v & ~V_COARSE_Y) | (y << 5));
}

static void
reload_shifters(nes_ppu_t *p)
{
	p->sh_lo = (uint16_t)((p->sh_lo & 0xFF00u) | p->lo_latch);
	p->sh_hi = (uint16_t)((p->sh_hi & 0xFF00u) | p->hi_latch);
	p->sh_at_lo = (uint16_t)((p->sh_at_lo & 0xFF00u) | ((p->at_latch & 1u) != 0 ? 0xFFu : 0u));
	p->sh_at_hi = (uint16_t)((p->sh_at_hi & 0xFF00u) | ((p->at_latch & 2u) != 0 ? 0xFFu : 0u));
}

// One step of the 8-dot fetch cycle: nametable, attribute, pattern low, pattern high.
static void
fetch_background(nes_ppu_t *p, int dot)
{
	switch ((dot - 1) & 7)
	{
	case 0:
		reload_shifters(p);
		p->nt_latch = nes_ppu_read(p, (uint16_t)(0x2000u | (p->v & 0x0FFFu)));
		break;
	case 2:
	{
		const unsigned v = p->v;
		unsigned at = nes_ppu_read(p, (uint16_t)(0x23C0u | (v & 0x0C00u) | ((v >> 4) & 0x38u) | ((v >> 2) & 7u)));
		if ((v & 0x40u) != 0)
		{
			at >>= 4;
		}
		if ((v & 0x02u) != 0)
		{
			at >>= 2;
		}
		p->at_latch = (uint8_t)(at & 3u);
		break;
	}
	case 4:
	case 6:
	{
		const unsigned base = ((p->ctrl & NES_CTRL_BG_TABLE) != 0 ? 0x1000u : 0u) + ((unsigned)p->nt_latch << 4) +
							  ((p->v >> 12) & 7u) + (((dot - 1) & 7) == 6 ? 8u : 0u);
		const uint8_t byte = nes_ppu_read(p, (uint16_t)base);
		if (((dot - 1) & 7) == 4)
		{
			p->lo_latch = byte;
		}
		else
		{
			p->hi_latch = byte;
		}
		break;
	}
	case 7:
		inc_x(p);
		break;
	default:
		break;
	}
}

// ---- sprites ---------------------------------------------------------------------------------

static uint8_t
reverse_bits(uint8_t b)
{
	uint8_t r = 0;
	for (int i = 0; i < 8; i++)
	{
		r = (uint8_t)((r << 1) | ((b >> i) & 1u));
	}
	return r;
}

// The sprite evaluation of dots 65-256 as far as the overflow flag goes: a sprite out of range costs 2 dots, one in
// range 8 (it is copied). With eight found the PPU keeps looking for a ninth, but it also steps the byte it reads
// as Y along with the sprite number (the hardware's diagonal bug). Records the dot the flag rises on.
static bool
in_range(int line, uint8_t y, int height)
{
	const int row = line - (int)y;
	return row >= 0 && row < height;
}

static void
scan_overflow(nes_ppu_t *p, int line)
{
	const int height = (p->ctrl & NES_CTRL_SPR16) != 0 ? 16 : 8;
	int dot = 65;
	unsigned found = 0;
	unsigned m = 0;
	p->overflow_dot = 0;
	for (unsigned n = 0; n < 64; n++)
	{
		if (found < 8)
		{
			const bool hit = in_range(line, p->oam[n * 4u], height);
			found += hit ? 1u : 0u;
			dot += hit ? 8 : 2;
		}
		else
		{
			if (in_range(line, p->oam[n * 4u + m], height))
			{
				p->overflow_dot = (uint16_t)dot;
				return;
			}
			m = (m + 1u) & 3u;
			dot += 2;
		}
	}
}

// Finds the sprites that cover line `line` and fetches their patterns. (The real chip does this
// over dots 1-320 of the line before; doing it in one go at dot 257 gives the same picture.)
static void
evaluate_sprites(nes_ppu_t *p, int line)
{
	const int height = (p->ctrl & NES_CTRL_SPR16) != 0 ? 16 : 8;
	unsigned n = 0;
	p->spr0_on_line = false;
	for (unsigned i = 0; i < 64; i++)
	{
		const uint8_t *s = &p->oam[i * 4u];
		int row = line - (int)s[0];
		if (row < 0 || row >= height)
		{
			continue;
		}
		if (n == 8)
		{
			p->status |= NES_STATUS_OVERFLOW; // without the hardware's diagonal-scan bug
			break;
		}
		const uint8_t tile = s[1];
		const uint8_t attr = s[2];
		if ((attr & 0x80u) != 0)
		{
			row = height - 1 - row;
		}
		unsigned addr = 0;
		if (height == 8)
		{
			addr = ((p->ctrl & NES_CTRL_SPR_TABLE) != 0 ? 0x1000u : 0u) | ((unsigned)tile << 4) | (unsigned)row;
		}
		else
		{
			addr = ((unsigned)(tile & 1u) << 12) | ((unsigned)(tile & 0xFEu) << 4) | (((unsigned)row & 8u) << 1) |
				   ((unsigned)row & 7u);
		}
		uint8_t lo = nes_ppu_read(p, (uint16_t)addr);
		uint8_t hi = nes_ppu_read(p, (uint16_t)(addr + 8u));
		if ((attr & 0x40u) != 0)
		{
			lo = reverse_bits(lo);
			hi = reverse_bits(hi);
		}
		p->spr_x[n] = s[3];
		p->spr_attr[n] = attr;
		p->spr_lo[n] = lo;
		p->spr_hi[n] = hi;
		if (i == 0)
		{
			p->spr0_on_line = true;
		}
		n++;
	}
	const unsigned filled = n;
	// The unused slots still fetch tile $FF, which is what keeps MMC3's A12 edge once per line.
	for (; n < 8; n++)
	{
		const unsigned base = height == 8 ? ((p->ctrl & NES_CTRL_SPR_TABLE) != 0 ? 0x1000u : 0u) : 0x1000u;
		(void)nes_ppu_read(p, (uint16_t)(base | 0x0FF0u));
		(void)nes_ppu_read(p, (uint16_t)(base | 0x0FF8u));
	}
	p->spr_count = (uint8_t)filled;
}

// ---- one pixel -------------------------------------------------------------------------------

static void
draw_pixel(nes_ppu_t *p)
{
	const int x = p->dot - 1;
	const bool rendering = (p->mask & RENDER_MASK) != 0;

	unsigned bg = 0;
	unsigned bg_pal = 0;
	if ((p->mask & NES_MASK_BG) != 0 && (x >= 8 || (p->mask & NES_MASK_BG_LEFT) != 0))
	{
		const unsigned bit = 0x8000u >> p->x;
		bg = (((p->sh_hi & bit) != 0) ? 2u : 0u) | (((p->sh_lo & bit) != 0) ? 1u : 0u);
		bg_pal = (((p->sh_at_hi & bit) != 0) ? 2u : 0u) | (((p->sh_at_lo & bit) != 0) ? 1u : 0u);
	}

	unsigned sp = 0;
	unsigned sp_pal = 0;
	bool sp_behind = false;
	bool sp_is_0 = false;
	if ((p->mask & NES_MASK_SPR) != 0 && (x >= 8 || (p->mask & NES_MASK_SPR_LEFT) != 0))
	{
		for (unsigned i = 0; i < p->spr_count; i++)
		{
			const int off = x - (int)p->spr_x[i];
			if (off < 0 || off >= 8)
			{
				continue;
			}
			const unsigned bit = 7u - (unsigned)off;
			const unsigned px = ((((unsigned)p->spr_hi[i] >> bit) & 1u) << 1) | (((unsigned)p->spr_lo[i] >> bit) & 1u);
			if (px == 0)
			{
				continue;
			}
			sp = px;
			sp_pal = p->spr_attr[i] & 3u;
			sp_behind = (p->spr_attr[i] & 0x20u) != 0;
			sp_is_0 = i == 0 && p->spr0_on_line;
			break;
		}
	}

	if (sp_is_0 && bg != 0 && x != 255)
	{
		p->status |= NES_STATUS_SPRITE0;
	}

	unsigned index = 0;
	if (bg != 0 && (sp == 0 || sp_behind))
	{
		index = (bg_pal << 2) | bg;
	}
	else if (sp != 0)
	{
		index = 0x10u | (sp_pal << 2) | sp;
	}
	uint8_t color = p->palette[palette_index((uint16_t)index)];
	if ((p->mask & NES_MASK_GREY) != 0)
	{
		color &= 0x30u;
	}
	if (!rendering)
	{
		color = p->palette[0];
	}
	p->fb[(unsigned)p->scanline * NES_SCREEN_W + (unsigned)x] =
		(uint16_t)((color & 0x3Fu) | ((unsigned)(p->mask & 0xE0u) << 1));
}

// ---- the clock -------------------------------------------------------------------------------

void
nes_ppu_init(nes_ppu_t *p, nes_cart_t *cart)
{
	memset(p, 0, sizeof *p);
	p->cart = cart;
	p->scanline = PRE_RENDER;
}

void
nes_ppu_reset(nes_ppu_t *p)
{
	p->ctrl = 0;
	p->mask = 0;
	p->w = false;
	p->read_buf = 0;
	p->odd = false;
	p->scanline = PRE_RENDER;
	p->dot = 0;
}

void
nes_ppu_tick(nes_ppu_t *p)
{
	p->dots++;
	if (p->rb_delay != 0)
	{
		p->rb_delay--;
		if (p->rb_delay == 0)
		{
			p->read_buf = nes_ppu_read(p, p->rb_addr);
		}
	}
	const int line = p->scanline;
	const int dot = p->dot;
	const bool rendering = (p->mask & RENDER_MASK) != 0;
	const bool visible = line < NES_SCREEN_H;
	const bool pre = line == PRE_RENDER;

	if (visible || pre)
	{
		if (pre && dot == 1)
		{
			p->status &= (uint8_t)~(NES_STATUS_VBLANK | NES_STATUS_SPRITE0 | NES_STATUS_OVERFLOW);
		}
		if (rendering && ((dot >= 2 && dot <= 257) || (dot >= 322 && dot <= 337)))
		{
			p->sh_lo = (uint16_t)(p->sh_lo << 1);
			p->sh_hi = (uint16_t)(p->sh_hi << 1);
			p->sh_at_lo = (uint16_t)(p->sh_at_lo << 1);
			p->sh_at_hi = (uint16_t)(p->sh_at_hi << 1);
		}
		if (visible && dot >= 1 && dot <= NES_SCREEN_W)
		{
			draw_pixel(p); // after this dot's shift
		}
		if (rendering)
		{
			const bool fetching = (dot >= 1 && dot <= 256) || (dot >= 321 && dot <= 336);
			if (fetching)
			{
				fetch_background(p, dot);
			}
			else if (dot == 337)
			{
				reload_shifters(p);
			}
			if (dot == 65 && visible)
			{
				scan_overflow(p, line);
			}
			if (p->overflow_dot != 0 && dot == p->overflow_dot)
			{
				p->status |= NES_STATUS_OVERFLOW;
				p->overflow_dot = 0;
			}
			if (dot == 256)
			{
				inc_y(p);
			}
			else if (dot == 257)
			{
				p->v = (uint16_t)((p->v & ~V_HORIZONTAL) | (p->t & V_HORIZONTAL));
			}
			else if (dot == 261)
			{
				// The pattern fetches start after four garbage nametable fetches; boards that watch A12
				// see the rise here, not at dot 257.
				evaluate_sprites(p, visible ? line : -1000); // nothing is drawn on line 0, but the fetches happen
			}
			else if (pre && dot >= 280 && dot <= 304)
			{
				p->v = (uint16_t)((p->v & ~V_VERTICAL) | (p->t & V_VERTICAL));
			}
		}
	}
	else if (line == VBLANK_LINE && dot == 1)
	{
		p->frame_ready = true;
		if (p->vbl_skip)
		{
			p->vbl_skip = false;
		}
		else
		{
			p->status |= NES_STATUS_VBLANK;
			if ((p->ctrl & NES_CTRL_NMI) != 0)
			{
				p->nmi = true;
			}
		}
	}

	if (pre && dot == LAST_DOT - 2)
	{
		p->skip_next = p->odd && rendering; // the real PPU decides while dot 338 runs
	}
	// Advance. An odd frame is one dot short when rendering was on at dot 338 of the pre-render line (the
	// real PPU drops dot 339 there; skipping dot 0 of line 0 instead makes the same length).
	if (++p->dot > LAST_DOT)
	{
		p->dot = 0;
		if (++p->scanline > PRE_RENDER)
		{
			p->scanline = 0;
			p->frame++;
			if (p->skip_next)
			{
				p->skip_next = false;
				p->dot = 1;
			}
			p->odd = !p->odd;
		}
	}
}
