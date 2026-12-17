// The 2C02 picture processor, stepped one dot at a time (341 dots by 262 lines per frame).
#ifndef NES_PPU_H
#define NES_PPU_H

#include "mappers.h"

#define NES_SCREEN_W 256
#define NES_SCREEN_H 240

// PPUCTRL ($2000)
enum
{
	NES_CTRL_INC32 = 0x04,
	NES_CTRL_SPR_TABLE = 0x08,
	NES_CTRL_BG_TABLE = 0x10,
	NES_CTRL_SPR16 = 0x20,
	NES_CTRL_NMI = 0x80
};

// PPUMASK ($2001)
enum
{
	NES_MASK_GREY = 0x01,
	NES_MASK_BG_LEFT = 0x02,
	NES_MASK_SPR_LEFT = 0x04,
	NES_MASK_BG = 0x08,
	NES_MASK_SPR = 0x10
};

// PPUSTATUS ($2002)
enum
{
	NES_STATUS_OVERFLOW = 0x20,
	NES_STATUS_SPRITE0 = 0x40,
	NES_STATUS_VBLANK = 0x80
};

typedef struct nes_ppu_s
{
	nes_cart_t *cart; // pattern tables and mirroring come from here
	uint8_t ctrl;
	uint8_t mask;
	uint8_t status;
	uint8_t oam_addr;
	uint16_t v; // the loopy registers
	uint16_t t;
	uint8_t x;
	bool w;
	uint8_t read_buf;
	uint8_t rb_delay; // dots until the buffer takes the byte a $2007 read fetched (0: none pending)
	uint16_t rb_addr;
	uint8_t latch;		  // what the bus returns when a register has nothing to say; each bit decays to 0 on its own
	uint64_t latch_at[8]; // the dot each bit of the latch was last refreshed with a 1
	uint8_t oam[256];
	uint8_t palette[32];
	uint8_t vram[4096]; // two nametables; four only on four-screen boards

	int scanline; // 0-239 visible, 240 post, 241-260 vblank, 261 pre-render
	int dot;
	uint64_t frame;
	uint64_t dots; // PPU dots since power-on (boards time A12 edges with it)
	bool odd;
	bool frame_ready; // set when vblank starts; the frontend clears it
	bool nmi;		  // an NMI edge for the console to hand to the CPU
	bool skip_next;	  // this odd frame skips a dot
	bool nmi_cancel;  // an access just after vblank began took the NMI back; the console drops its pending edge
	bool vbl_skip;	  // $2002 was read on the dot before vblank: the flag is never set this frame

	uint8_t nt_latch;
	uint8_t at_latch;
	uint8_t lo_latch;
	uint8_t hi_latch;
	uint16_t sh_lo;
	uint16_t sh_hi;
	uint16_t sh_at_lo;
	uint16_t sh_at_hi;

	uint16_t overflow_dot; // the dot on this line when the overflow flag rises (0: not this line)
	uint8_t spr_count;	   // sprites found for the next line
	bool spr0_on_line;
	uint8_t spr_x[8];
	uint8_t spr_attr[8];
	uint8_t spr_lo[8];
	uint8_t spr_hi[8];

	uint16_t fb[NES_SCREEN_W * NES_SCREEN_H]; // palette index (bits 0-5) and $2001 emphasis (bits 6-8)
} nes_ppu_t;

// 0xRRGGBB for each of the 64 palette indices.
extern const uint32_t nes_palette_rgb[64];

// The colour of a framebuffer entry: the palette colour with the emphasis bits applied.
uint32_t
nes_ppu_rgb(uint16_t pixel);

void
nes_ppu_init(nes_ppu_t *p, nes_cart_t *cart);

// What the reset line does to the PPU: control and mask go to 0.
void
nes_ppu_reset(nes_ppu_t *p);

void
nes_ppu_tick(nes_ppu_t *p);

// reg is 0-7 ($2000-$2007).
uint8_t
nes_ppu_reg_read(nes_ppu_t *p, unsigned reg);

void
nes_ppu_reg_write(nes_ppu_t *p, unsigned reg, uint8_t value);

// The PPU's own address space, $0000-$3FFF.
uint8_t
nes_ppu_read(nes_ppu_t *p, uint16_t addr);

void
nes_ppu_write(nes_ppu_t *p, uint16_t addr, uint8_t value);

#endif
