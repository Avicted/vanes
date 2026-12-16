// vanes tests, on the va_test harness. The CPU is tested on a flat 64 KiB RAM bus, the cartridge code
// on ROM images built in memory, so nothing here needs a real ROM.
#define VA_TEST_IMPLEMENTATION
#include "va_test.h"

#include "nes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- a flat bus -------------------------------------------------------------------------------

typedef struct flat_s
{
	uint8_t mem[65536];
	uint16_t watch;
	unsigned writes_to_watch;
} flat_t;

static flat_t flat;

static uint8_t
flat_read(void *ctx, uint16_t addr)
{
	return ((flat_t *)ctx)->mem[addr];
}

static void
flat_write(void *ctx, uint16_t addr, uint8_t value)
{
	flat_t *f = (flat_t *)ctx;
	f->mem[addr] = value;
	if (addr == f->watch)
	{
		f->writes_to_watch++;
	}
}

// Puts the program at `addr`, points the reset vector at it and powers the CPU on.
static void
load_at(nes_cpu_t *c, uint16_t addr, const uint8_t *prog, size_t n)
{
	memset(&flat, 0, sizeof flat);
	memcpy(&flat.mem[addr], prog, n);
	flat.mem[0xFFFC] = (uint8_t)addr;
	flat.mem[0xFFFD] = (uint8_t)(addr >> 8);
	flat.mem[0xFFFE] = 0x00;
	flat.mem[0xFFFF] = 0x03; // IRQ / BRK -> $0300
	flat.mem[0xFFFA] = 0x00;
	flat.mem[0xFFFB] = 0x04; // NMI -> $0400
	const nes_bus_t bus = {flat_read, flat_write, &flat};
	nes_cpu_power_on(c, bus);
}

#define LOAD(c, ...)                                                                                                   \
	do                                                                                                                 \
	{                                                                                                                  \
		const uint8_t prog_[] = {__VA_ARGS__};                                                                         \
		load_at((c), 0x0200, prog_, sizeof prog_);                                                                     \
	} while (0)

static void
run(nes_cpu_t *c, int instructions)
{
	for (int i = 0; i < instructions; i++)
	{
		(void)nes_cpu_step(c);
	}
}

static bool
has(const nes_cpu_t *c, unsigned flag)
{
	return (c->p >> flag & 1u) != 0;
}

// ---- the opcode table -------------------------------------------------------------------------

static void
test_table_is_complete(va_test_t *t)
{
	unsigned official = 0;
	unsigned jams = 0;
	unsigned branches = 0;
	for (unsigned op = 0; op < 256; op++)
	{
		const nes_opinfo_t *info = nes_cpu_opinfo((uint8_t)op);
		VA_TEST_NOT_NULL(t, info->name); // a missing row would be all zeros
		VA_TEST_TRUE(t, info->cycles >= 2 && info->cycles <= 8);
		official += (info->flags & NES_OP_UNOFFICIAL) == 0 ? 1u : 0u;
		jams += strcmp(info->name, "JAM") == 0 ? 1u : 0u;
		branches += info->mode == NES_MODE_REL ? 1u : 0u;
	}
	VA_TEST_INT_EQ(t, official, 151); // the documented NMOS 6502 has 151 opcodes
	VA_TEST_INT_EQ(t, jams, 12);
	VA_TEST_INT_EQ(t, branches, 8);
}

static void
test_table_spot_checks(va_test_t *t)
{
	VA_TEST_STR_EQ(t, nes_cpu_opinfo(0xA9)->name, "LDA");
	VA_TEST_INT_EQ(t, nes_cpu_opinfo(0xA9)->mode, NES_MODE_IMM);
	VA_TEST_INT_EQ(t, nes_cpu_opinfo(0x6C)->mode, NES_MODE_IND);
	VA_TEST_INT_EQ(t, nes_cpu_opinfo(0x6C)->cycles, 5);
	VA_TEST_STR_EQ(t, nes_cpu_opinfo(0xEB)->name, "SBC");
	VA_TEST_INT_EQ(t, nes_cpu_opinfo(0xEB)->flags & NES_OP_UNOFFICIAL, NES_OP_UNOFFICIAL);
	VA_TEST_INT_EQ(t, nes_cpu_opinfo(0xBD)->flags & NES_OP_PAGE, NES_OP_PAGE);
	VA_TEST_INT_EQ(t, nes_cpu_opinfo(0x9D)->flags & NES_OP_PAGE, 0); // STA abs,X always takes 5
	VA_TEST_INT_EQ(t, nes_cpu_opinfo(0x1E)->cycles, 7);
	VA_TEST_INT_EQ(t, nes_mode_operand_bytes(NES_MODE_IMP), 0);
	VA_TEST_INT_EQ(t, nes_mode_operand_bytes(NES_MODE_ZPX), 1);
	VA_TEST_INT_EQ(t, nes_mode_operand_bytes(NES_MODE_IND), 2);
}

// ---- the CPU ----------------------------------------------------------------------------------

static void
test_power_on_state(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xEA);
	VA_TEST_INT_EQ(t, c.pc, 0x0200);
	VA_TEST_INT_EQ(t, c.sp, 0xFD);
	VA_TEST_INT_EQ(t, c.p, 0x24);
	VA_TEST_INT_EQ(t, c.cycles, 7);
	VA_TEST_INT_EQ(t, c.a | c.x | c.y, 0);
}

static void
test_load_and_flags(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xA9, 0x00, 0xA2, 0x80, 0xA0, 0x7F);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_Z));
	VA_TEST_FALSE(t, has(&c, NES_FLAG_N));
	run(&c, 1);
	VA_TEST_INT_EQ(t, c.x, 0x80);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_N));
	VA_TEST_FALSE(t, has(&c, NES_FLAG_Z));
	run(&c, 1);
	VA_TEST_INT_EQ(t, c.y, 0x7F);
	VA_TEST_FALSE(t, has(&c, NES_FLAG_N));
	VA_TEST_INT_EQ(t, c.cycles, 7 + 6);
}

static void
test_adc_overflow_and_carry(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0x18, 0xA9, 0x50, 0x69, 0x50); // CLC; LDA #$50; ADC #$50
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 0xA0);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_V));
	VA_TEST_TRUE(t, has(&c, NES_FLAG_N));
	VA_TEST_FALSE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0x18, 0xA9, 0xFF, 0x69, 0x01); // $FF + 1 wraps to 0 with carry
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 0);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));
	VA_TEST_TRUE(t, has(&c, NES_FLAG_Z));
	VA_TEST_FALSE(t, has(&c, NES_FLAG_V));

	LOAD(&c, 0x38, 0xA9, 0x00, 0x69, 0x00); // carry in is added
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 1);
}

static void
test_sbc_borrow_and_overflow(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0x38, 0xA9, 0x50, 0xE9, 0xB0); // SEC; LDA #$50; SBC #$B0: 80 - (-80)
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 0xA0);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_V));
	VA_TEST_FALSE(t, has(&c, NES_FLAG_C)); // a borrow clears carry

	LOAD(&c, 0x38, 0xA9, 0x05, 0xE9, 0x03);
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 2);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0x18, 0xA9, 0x05, 0xE9, 0x03); // without carry one more is taken away
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 1);
}

static void
test_decimal_flag_is_ignored(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xF8, 0x18, 0xA9, 0x09, 0x69, 0x01); // SED; CLC; LDA #9; ADC #1: binary on the NES
	run(&c, 4);
	VA_TEST_INT_EQ(t, c.a, 0x0A);
}

static void
test_compare_and_bit(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xA9, 0x40, 0xC9, 0x40, 0xC9, 0x41);
	run(&c, 2);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_Z));
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));
	run(&c, 1);
	VA_TEST_FALSE(t, has(&c, NES_FLAG_C));
	VA_TEST_TRUE(t, has(&c, NES_FLAG_N));

	LOAD(&c, 0xA9, 0x01, 0x24, 0x10); // BIT $10
	flat.mem[0x10] = 0xC0;
	run(&c, 2);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_Z)); // A & M == 0
	VA_TEST_TRUE(t, has(&c, NES_FLAG_V));
	VA_TEST_TRUE(t, has(&c, NES_FLAG_N));
	VA_TEST_INT_EQ(t, c.a, 1);
}

static void
test_shifts_and_rotates(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xA9, 0x03, 0x4A); // LSR A
	run(&c, 2);
	VA_TEST_INT_EQ(t, c.a, 1);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0x38, 0xA9, 0x80, 0x2A); // SEC; LDA #$80; ROL A
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 0x01);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0x38, 0xA9, 0x01, 0x6A); // ROR A brings the carry in at bit 7
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 0x80);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));
	VA_TEST_TRUE(t, has(&c, NES_FLAG_N));
}

static void
test_branch_cycles(va_test_t *t)
{
	nes_cpu_t c;
	const uint8_t not_taken[] = {0xF0, 0x02};
	load_at(&c, 0x0200, not_taken, sizeof not_taken);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2);
	VA_TEST_INT_EQ(t, c.pc, 0x0202);

	const uint8_t taken[] = {0xF0, 0x02};
	load_at(&c, 0x0200, taken, sizeof taken);
	c.p |= 1u << NES_FLAG_Z;
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 3);
	VA_TEST_INT_EQ(t, c.pc, 0x0204);

	const uint8_t crossing[] = {0xF0, 0x10};
	load_at(&c, 0x02FC, crossing, sizeof crossing);
	c.p |= 1u << NES_FLAG_Z;
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 4); // $02FE + $10 is on the next page
	VA_TEST_INT_EQ(t, c.pc, 0x030E);

	const uint8_t backwards[] = {0xD0, 0xFE}; // BNE to itself
	load_at(&c, 0x0200, backwards, sizeof backwards);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 3);
	VA_TEST_INT_EQ(t, c.pc, 0x0200);
}

static void
test_page_cross_penalty(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xA2, 0xFF, 0xBD, 0x01, 0x02, 0xBD, 0x80, 0x02);
	run(&c, 1);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 5); // $0201 + $FF crosses
	c.x = 1;
	c.pc = 0x0205;
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 4); // $0280 + 1 does not

	LOAD(&c, 0xA2, 0x00, 0x9D, 0x00, 0x03); // STA abs,X is 5 cycles with or without a crossing
	run(&c, 1);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 5);
	LOAD(&c, 0xA2, 0xFF, 0x9D, 0x01, 0x03);
	run(&c, 1);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 5);
}

static void
test_addressing_modes(va_test_t *t)
{
	nes_cpu_t c;
	// Zero page,X wraps inside page zero.
	LOAD(&c, 0xA2, 0x01, 0xB5, 0xFF);
	flat.mem[0x00] = 0x77;
	flat.mem[0x100] = 0x11;
	run(&c, 2);
	VA_TEST_INT_EQ(t, c.a, 0x77);

	// (zp,X): the pointer wraps in page zero too.
	LOAD(&c, 0xA2, 0x01, 0xA1, 0xFE);
	flat.mem[0xFF] = 0x00;
	flat.mem[0x00] = 0x04;
	flat.mem[0x0400] = 0x5A;
	run(&c, 2);
	VA_TEST_INT_EQ(t, c.a, 0x5A);

	// (zp),Y costs a cycle when Y carries into the high byte.
	LOAD(&c, 0xA0, 0xFF, 0xB1, 0x20);
	flat.mem[0x20] = 0x01;
	flat.mem[0x21] = 0x02;
	flat.mem[0x0300] = 0x42;
	run(&c, 1);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 6);
	VA_TEST_INT_EQ(t, c.a, 0x42);

	// JMP (ind) never carries into the high byte of the pointer address.
	LOAD(&c, 0x6C, 0xFF, 0x10);
	flat.mem[0x10FF] = 0x00;
	flat.mem[0x1000] = 0x30;
	flat.mem[0x1100] = 0x99;
	run(&c, 1);
	VA_TEST_INT_EQ(t, c.pc, 0x3000);
}

static void
test_stack_and_subroutines(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0x20, 0x10, 0x02); // JSR $0210
	flat.mem[0x0210] = 0x60;	// RTS
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 6);
	VA_TEST_INT_EQ(t, c.pc, 0x0210);
	VA_TEST_INT_EQ(t, c.sp, 0xFB);
	VA_TEST_INT_EQ(t, flat.mem[0x01FD], 0x02); // the address of the JSR's last byte, $0202
	VA_TEST_INT_EQ(t, flat.mem[0x01FC], 0x02);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 6);
	VA_TEST_INT_EQ(t, c.pc, 0x0203);
	VA_TEST_INT_EQ(t, c.sp, 0xFD);
}

static void
test_php_plp_and_the_b_flag(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0x08, 0x68); // PHP; PLA
	run(&c, 2);
	VA_TEST_INT_EQ(t, c.a, 0x34); // PHP pushes B and the unused bit set

	LOAD(&c, 0xA9, 0xFF, 0x48, 0x28, 0x08, 0x68); // LDA #$FF; PHA; PLP; PHP; PLA
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.p, 0xEF); // PLP drops B and forces the unused bit
	run(&c, 2);
	VA_TEST_INT_EQ(t, c.a, 0xFF);
}

static void
test_brk_and_rti(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0x00);
	flat.mem[0x0300] = 0x40; // RTI
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 7);
	VA_TEST_INT_EQ(t, c.pc, 0x0300);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_I));
	VA_TEST_INT_EQ(t, c.sp, 0xFA);
	VA_TEST_INT_EQ(t, flat.mem[0x01FD], 0x02); // pc + 2: BRK has a padding byte
	VA_TEST_INT_EQ(t, flat.mem[0x01FC], 0x02);
	VA_TEST_INT_EQ(t, flat.mem[0x01FB], 0x34); // P with B set
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 6);
	VA_TEST_INT_EQ(t, c.pc, 0x0202);
	VA_TEST_INT_EQ(t, c.p, 0x24);
}

static void
test_irq_and_nmi(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xEA, 0xEA);
	c.irq = 1; // asserted, but I is set after reset
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2);
	VA_TEST_INT_EQ(t, c.pc, 0x0201);

	c.p = 0x20; // I clear
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 7);
	VA_TEST_INT_EQ(t, c.pc, 0x0300);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_I));
	VA_TEST_INT_EQ(t, flat.mem[0x01FB], 0x20); // B is clear in the pushed status
	VA_TEST_INT_EQ(t, flat.mem[0x01FD], 0x02);
	VA_TEST_INT_EQ(t, flat.mem[0x01FC], 0x01);

	LOAD(&c, 0xEA);
	c.nmi = true; // the NMI ignores I
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 7);
	VA_TEST_INT_EQ(t, c.pc, 0x0400);
	VA_TEST_FALSE(t, c.nmi);
}

static void
test_read_modify_write(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xE6, 0x10); // INC $10
	flat.mem[0x10] = 0xFF;
	flat.watch = 0x10;
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 5);
	VA_TEST_INT_EQ(t, flat.mem[0x10], 0x00);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_Z));
	VA_TEST_INT_EQ(t, flat.writes_to_watch, 2); // the old value is written back first, like the hardware does
}

static void
test_undocumented_opcodes(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xA7, 0x10); // LAX $10
	flat.mem[0x10] = 0x80;
	run(&c, 1);
	VA_TEST_INT_EQ(t, c.a, 0x80);
	VA_TEST_INT_EQ(t, c.x, 0x80);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_N));

	LOAD(&c, 0xA9, 0xF0, 0xA2, 0x3C, 0x87, 0x10); // SAX $10
	run(&c, 3);
	VA_TEST_INT_EQ(t, flat.mem[0x10], 0x30);

	LOAD(&c, 0xA9, 0x05, 0xC7, 0x10); // DCP $10
	flat.mem[0x10] = 0x06;
	run(&c, 2);
	VA_TEST_INT_EQ(t, flat.mem[0x10], 0x05);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_Z));
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0x38, 0xA9, 0x20, 0xE7, 0x10); // ISB $10
	flat.mem[0x10] = 0x0F;
	run(&c, 3);
	VA_TEST_INT_EQ(t, flat.mem[0x10], 0x10);
	VA_TEST_INT_EQ(t, c.a, 0x10);

	LOAD(&c, 0xA9, 0x01, 0x07, 0x10); // SLO $10
	flat.mem[0x10] = 0x81;
	run(&c, 2);
	VA_TEST_INT_EQ(t, flat.mem[0x10], 0x02);
	VA_TEST_INT_EQ(t, c.a, 0x03);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0x38, 0xA9, 0xFF, 0x27, 0x10); // RLA $10
	flat.mem[0x10] = 0x80;
	run(&c, 3);
	VA_TEST_INT_EQ(t, flat.mem[0x10], 0x01);
	VA_TEST_INT_EQ(t, c.a, 0x01);

	LOAD(&c, 0xA9, 0xFF, 0x47, 0x10); // SRE $10
	flat.mem[0x10] = 0x03;
	run(&c, 2);
	VA_TEST_INT_EQ(t, flat.mem[0x10], 0x01);
	VA_TEST_INT_EQ(t, c.a, 0xFE);

	LOAD(&c, 0x18, 0xA9, 0x10, 0x67, 0x10); // RRA $10
	flat.mem[0x10] = 0x03;
	run(&c, 3);
	VA_TEST_INT_EQ(t, flat.mem[0x10], 0x01);
	VA_TEST_INT_EQ(t, c.a, 0x12); // $10 + $01 + the carry from the rotate
}

static void
test_undocumented_immediates(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xA9, 0xFF, 0x0B, 0x80); // ANC #$80
	run(&c, 2);
	VA_TEST_INT_EQ(t, c.a, 0x80);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0xA9, 0x03, 0x4B, 0xFF); // ALR #$FF
	run(&c, 2);
	VA_TEST_INT_EQ(t, c.a, 0x01);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0xA9, 0xFF, 0xA2, 0x0F, 0xCB, 0x05); // AXS #5: X = (A & X) - 5
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.x, 0x0A);
	VA_TEST_TRUE(t, has(&c, NES_FLAG_C));

	LOAD(&c, 0x38, 0xA9, 0x50, 0xEB, 0x10); // the undocumented SBC at $EB
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.a, 0x40);
}

static void
test_undocumented_nops_consume_operands(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0x80, 0x12, 0x04, 0x34, 0x0C, 0x00, 0x30, 0x1A, 0x1C, 0x00, 0x30);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2);
	VA_TEST_INT_EQ(t, c.pc, 0x0202);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 3);
	VA_TEST_INT_EQ(t, c.pc, 0x0204);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 4);
	VA_TEST_INT_EQ(t, c.pc, 0x0207);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2);
	VA_TEST_INT_EQ(t, c.pc, 0x0208);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 4);
	VA_TEST_INT_EQ(t, c.pc, 0x020B);
}

static void
test_jam_stops_the_cpu(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0x02, 0xEA);
	run(&c, 1);
	VA_TEST_TRUE(t, c.jammed);
	const uint16_t pc = c.pc;
	run(&c, 3);
	VA_TEST_INT_EQ(t, c.pc, pc);
	nes_cpu_reset(&c);
	VA_TEST_FALSE(t, c.jammed);
}

static void
test_tsx_txs_and_inc_dec_registers(va_test_t *t)
{
	nes_cpu_t c;
	LOAD(&c, 0xA2, 0x80, 0x9A, 0xE8, 0xCA, 0xCA, 0xBA); // LDX #$80; TXS; INX; DEX; DEX; TSX
	run(&c, 2);
	VA_TEST_INT_EQ(t, c.sp, 0x80);
	run(&c, 4);
	VA_TEST_INT_EQ(t, c.x, 0x80); // TSX sets N from the stack pointer
	VA_TEST_TRUE(t, has(&c, NES_FLAG_N));
}

// ---- cartridges -------------------------------------------------------------------------------

typedef struct rom_spec_s
{
	unsigned prg_banks;
	unsigned chr_banks;
	unsigned flags6;
	unsigned flags7;
} rom_spec_t;

// A ROM image: header, optional trainer, PRG with `code` at $8000 and every vector pointing there,
// then CHR counting up.
static size_t
build_rom(uint8_t *out, size_t cap, rom_spec_t spec, const uint8_t *code, size_t code_len)
{
	const size_t prg = (size_t)spec.prg_banks * 16384u;
	const size_t chr = (size_t)spec.chr_banks * 8192u;
	const size_t trainer = (spec.flags6 & 4u) != 0 ? 512u : 0u;
	const size_t total = 16 + trainer + prg + chr;
	if (total > cap)
	{
		return 0;
	}
	memset(out, 0, total);
	memcpy(out, "NES\x1A", 4);
	out[4] = (uint8_t)spec.prg_banks;
	out[5] = (uint8_t)spec.chr_banks;
	out[6] = (uint8_t)spec.flags6;
	out[7] = (uint8_t)spec.flags7;
	memset(out + 16, 0xEE, trainer);
	uint8_t *prg_at = out + 16 + trainer;
	memcpy(prg_at, code, code_len);
	for (size_t v = 0xFFFAu; v < 0x10000u; v += 2)
	{
		prg_at[prg - 0x10000u + v] = 0x00;
		prg_at[prg - 0x10000u + v + 1] = 0x80;
	}
	for (size_t i = 0; i < chr; i++)
	{
		prg_at[prg + i] = (uint8_t)i;
	}
	return total;
}

static uint8_t rom_buf[16 + 512 + 32768 + 8192];

static void
test_header_fields(va_test_t *t)
{
	const uint8_t code[] = {0xEA};
	nes_header_t h;
	size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){2, 1, 0x01 | 0x02 | 0x10, 0x20}, code, sizeof code);
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, n, &h), NES_OK);
	VA_TEST_INT_EQ(t, h.mapper, 0x21); // low nibble in flags 6, high nibble in flags 7
	VA_TEST_INT_EQ(t, h.mirror, NES_MIRROR_VERTICAL);
	VA_TEST_TRUE(t, h.battery);
	VA_TEST_FALSE(t, h.trainer);
	VA_TEST_FALSE(t, h.nes2);
	VA_TEST_INT_EQ(t, h.prg_size, 32768);
	VA_TEST_INT_EQ(t, h.chr_size, 8192);
	VA_TEST_INT_EQ(t, h.chr_ram_size, 0);
	VA_TEST_INT_EQ(t, h.prg[0], 0xEA);

	n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 0, 0x08, 0}, code, sizeof code);
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, n, &h), NES_OK);
	VA_TEST_INT_EQ(t, h.mirror, NES_MIRROR_FOUR); // four-screen wins over the mirroring bit
	VA_TEST_INT_EQ(t, h.chr_size, 0);
	VA_TEST_INT_EQ(t, h.chr_ram_size, 8192); // no CHR ROM: the board has CHR-RAM
	VA_TEST_NULL(t, h.chr);
}

static void
test_header_trainer_is_skipped(va_test_t *t)
{
	const uint8_t code[] = {0xA9};
	nes_header_t h;
	const size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0x04, 0}, code, sizeof code);
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, n, &h), NES_OK);
	VA_TEST_TRUE(t, h.trainer);
	VA_TEST_INT_EQ(t, h.prg[0], 0xA9);
}

static void
test_header_rejects_bad_images(va_test_t *t)
{
	const uint8_t code[] = {0xEA};
	nes_header_t h;
	size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0, 0}, code, sizeof code);
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, 15, &h), NES_ERR_MAGIC);
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, n - 1, &h), NES_ERR_TRUNCATED);
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, 16, &h), NES_ERR_TRUNCATED);

	uint8_t bad[sizeof rom_buf];
	memcpy(bad, rom_buf, n);
	bad[3] = 0x1B;
	VA_TEST_INT_EQ(t, nes_header_parse(bad, n, &h), NES_ERR_MAGIC);

	memcpy(bad, rom_buf, n);
	bad[4] = 0; // no PRG at all
	VA_TEST_INT_EQ(t, nes_header_parse(bad, n, &h), NES_ERR_SIZE);
}

static void
test_header_ignores_junk_in_old_dumps(va_test_t *t)
{
	const uint8_t code[] = {0xEA};
	nes_header_t h;
	const size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0x10, 0x00}, code, sizeof code);
	memcpy(rom_buf + 7, "DiskDude!", 9); // the notorious tag: bytes 7..15
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, n, &h), NES_OK);
	VA_TEST_INT_EQ(t, h.mapper, 1); // flags 7 is text, so only the low nibble counts
}

static void
test_header_nes2(va_test_t *t)
{
	const uint8_t code[] = {0xEA};
	nes_header_t h;
	size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){2, 1, 0x10, 0x08}, code, sizeof code);
	rom_buf[8] = 0x31;	// submapper 3, mapper bits 8..11 = 1
	rom_buf[10] = 0x71; // PRG-RAM 64 << 1 bytes, battery-backed 64 << 7
	rom_buf[11] = 0x07; // CHR-RAM 64 << 7
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, n, &h), NES_OK);
	VA_TEST_TRUE(t, h.nes2);
	VA_TEST_INT_EQ(t, h.mapper, 0x101);
	VA_TEST_INT_EQ(t, h.submapper, 3);
	VA_TEST_INT_EQ(t, h.prg_ram_size, 128 + 8192);
	VA_TEST_INT_EQ(t, h.chr_ram_size, 0); // there is CHR ROM, so the CHR-RAM field is ignored

	// The exponent form: 2^E * (2M + 1) bytes. E = 14, M = 0 is 16 KiB.
	n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0, 0x08}, code, sizeof code);
	rom_buf[4] = (uint8_t)(14 << 2);
	rom_buf[9] = 0x0F;
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, n, &h), NES_OK);
	VA_TEST_INT_EQ(t, h.prg_size, 16384);

	rom_buf[4] = (uint8_t)(60 << 2); // 2^60 bytes: refused instead of overflowing
	VA_TEST_INT_EQ(t, nes_header_parse(rom_buf, n, &h), NES_ERR_SIZE);
}

static void
test_unsupported_mapper_is_reported(va_test_t *t)
{
	const uint8_t code[] = {0xEA};
	const size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0x10, 0x00}, code, sizeof code);
	nes_t *nes = NULL;
	VA_TEST_INT_EQ(t, nes_create(&nes, rom_buf, n), NES_ERR_MAPPER);
	VA_TEST_NULL(t, nes);
	VA_TEST_STR_EQ(t, nes_err_str(NES_ERR_MAPPER), "unsupported mapper");
}

static void
test_fingerprint_ignores_the_header(va_test_t *t)
{
	const uint8_t code[] = {0xEA, 0xEA};
	nes_t *a = NULL;
	nes_t *b = NULL;
	nes_t *other = NULL;
	size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0x00, 0}, code, sizeof code);
	VA_TEST_INT_EQ(t, nes_create(&a, rom_buf, n), NES_OK);
	n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0x03, 0}, code, sizeof code);
	VA_TEST_INT_EQ(t, nes_create(&b, rom_buf, n), NES_OK);
	const uint8_t other_code[] = {0xEA, 0xE8};
	n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0x00, 0}, other_code, sizeof other_code);
	VA_TEST_INT_EQ(t, nes_create(&other, rom_buf, n), NES_OK);
	VA_TEST_TRUE(t, a->fingerprint == b->fingerprint); // mirroring and battery bits are not part of the game
	VA_TEST_TRUE(t, a->fingerprint != other->fingerprint);
	nes_destroy(a);
	nes_destroy(b);
	nes_destroy(other);
}

static void
test_console_runs_a_program(va_test_t *t)
{
	// LDA #$42; STA $0200; LDA $0A00 (a mirror of $0200); STA $6000; LDA #0; LDA $6000; STA $8000
	const uint8_t code[] = {0xA9, 0x42, 0x8D, 0x00, 0x02, 0xAD, 0x00, 0x0A, 0x8D, 0x00, 0x60,
							0xA9, 0x00, 0xAD, 0x00, 0x60, 0xA9, 0x99, 0x8D, 0x00, 0x80};
	const size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0, 0}, code, sizeof code);
	nes_t *nes = NULL;
	VA_TEST_INT_EQ(t, nes_create(&nes, rom_buf, n), NES_OK);
	VA_TEST_INT_EQ(t, nes->cpu.pc, 0x8000); // the reset vector
	VA_TEST_INT_EQ(t, nes->cpu.cycles, 7);
	int cycles = 0;
	for (int i = 0; i < 4; i++)
	{
		cycles += nes_step(nes);
	}
	VA_TEST_INT_EQ(t, nes->ram[0x200], 0x42);
	VA_TEST_INT_EQ(t, nes->cpu.a, 0x42); // read back through the 2 KiB mirror
	VA_TEST_INT_EQ(t, cycles, 2 + 4 + 4 + 4);
	(void)nes_step(nes);							// LDA #0
	(void)nes_step(nes);							// LDA $6000
	VA_TEST_INT_EQ(t, nes->cpu.a, 0x42);			// PRG-RAM kept the byte
	(void)nes_step(nes);							// LDA #$99
	(void)nes_step(nes);							// STA $8000
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 0xA9); // NROM ignores writes to ROM
	nes_destroy(nes);
}

static void
test_nrom_16k_is_mirrored(va_test_t *t)
{
	const uint8_t code[] = {0x12, 0x34};
	const size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0, 0}, code, sizeof code);
	nes_t *nes = NULL;
	VA_TEST_INT_EQ(t, nes_create(&nes, rom_buf, n), NES_OK);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8001), 0x34);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC001), 0x34);
	nes_destroy(nes);
}

static void
test_open_bus_returns_the_last_value(va_test_t *t)
{
	const uint8_t code[] = {0xEA};
	const size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0, 0}, code, sizeof code);
	nes_t *nes = NULL;
	VA_TEST_INT_EQ(t, nes_create(&nes, rom_buf, n), NES_OK);
	nes_write(nes, 0x0000, 0x5C);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x5000), 0x5C); // nothing drives $5000
	nes_destroy(nes);
}

static void
test_missing_file(va_test_t *t)
{
	nes_bytes_t bytes = VA_VEC_INIT;
	VA_TEST_INT_EQ(t, nes_read_file("/nonexistent/rom.nes", &bytes), NES_ERR_IO);
	VA_VEC_DESTROY(&bytes);
}

// ---- the PPU, controllers and DMA -------------------------------------------------------------

// A console around a ROM whose code is a run of NOPs. (The images built here are always valid.)
static nes_t *
console(rom_spec_t spec)
{
	const uint8_t code[] = {0xEA};
	const size_t n = build_rom(rom_buf, sizeof rom_buf, spec, code, sizeof code);
	nes_t *nes = NULL;
	if (nes_create(&nes, rom_buf, n) != NES_OK)
	{
		fputs("test setup: cannot build a console\n", stderr);
		exit(1);
	}
	return nes;
}

static void
set_vram_addr(nes_t *nes, uint16_t addr)
{
	(void)nes_read(nes, 0x2002); // resets the write toggle
	nes_write(nes, 0x2006, (uint8_t)(addr >> 8));
	nes_write(nes, 0x2006, (uint8_t)addr);
}

static void
test_ppu_data_port_is_buffered(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 1, 0}); // vertical mirroring, CHR-RAM
	set_vram_addr(nes, 0x2000);
	nes_write(nes, 0x2007, 0x11);
	nes_write(nes, 0x2007, 0x22);
	set_vram_addr(nes, 0x2000);
	(void)nes_read(nes, 0x2007);					// the first read returns the stale buffer
	VA_TEST_INT_EQ(t, nes_read(nes, 0x2007), 0x11); // and fills it with the next byte
	VA_TEST_INT_EQ(t, nes_read(nes, 0x2007), 0x22);

	nes_write(nes, 0x2000, 0x04); // +32 per access
	set_vram_addr(nes, 0x2000);
	nes_write(nes, 0x2007, 0xAA);
	nes_write(nes, 0x2007, 0xBB);
	VA_TEST_INT_EQ(t, nes->ppu.vram[0x000], 0xAA);
	VA_TEST_INT_EQ(t, nes->ppu.vram[0x020], 0xBB);
	nes_destroy(nes);
}

static void
test_ppu_palette_mirrors_and_is_not_buffered(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	set_vram_addr(nes, 0x3F10);
	nes_write(nes, 0x2007, 0x21); // $3F10 is the same byte as $3F00
	set_vram_addr(nes, 0x3F00);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x2007) & 0x3F, 0x21);
	set_vram_addr(nes, 0x3F04);
	nes_write(nes, 0x2007, 0x05);
	set_vram_addr(nes, 0x3F14);
	nes_write(nes, 0x2007, 0x06); // $3F14 mirrors $3F04
	set_vram_addr(nes, 0x3F04);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x2007) & 0x3F, 0x06);
	nes_destroy(nes);
}

static void
test_ppu_nametable_mirroring(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0}); // horizontal: $2000 = $2400, $2800 = $2C00
	set_vram_addr(nes, 0x2000);
	nes_write(nes, 0x2007, 0x5A);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x2400), 0x5A);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x2800), 0x00);
	nes_destroy(nes);

	nes = console((rom_spec_t){1, 0, 1, 0}); // vertical: $2000 = $2800
	nes_ppu_write(&nes->ppu, 0x2000, 0x77);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x2800), 0x77);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x2400), 0x00);
	nes_destroy(nes);
}

static void
test_ppu_pattern_tables_come_from_the_cartridge(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0}); // CHR-RAM: writable
	nes_ppu_write(&nes->ppu, 0x0123, 0x9C);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0123), 0x9C);
	nes_destroy(nes);

	nes = console((rom_spec_t){1, 1, 0, 0}); // CHR-ROM: writes are ignored
	const uint8_t before = nes_ppu_read(&nes->ppu, 0x0123);
	nes_ppu_write(&nes->ppu, 0x0123, (uint8_t)(before ^ 0xFFu));
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0123), before);
	nes_destroy(nes);
}

static void
test_ppu_vblank_and_nmi(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_ppu_t *p = &nes->ppu;
	while (!(p->scanline == 241 && p->dot == 1))
	{
		nes_ppu_tick(p);
	}
	VA_TEST_INT_EQ(t, p->status & NES_STATUS_VBLANK, 0); // set during the tick that starts at 241/1
	nes_ppu_tick(p);
	VA_TEST_FALSE(t, p->nmi); // NMI is disabled
	VA_TEST_TRUE(t, (nes_read(nes, 0x2002) & 0x80) != 0);
	VA_TEST_FALSE(t, (nes_read(nes, 0x2002) & 0x80) != 0); // reading cleared it
	nes_write(nes, 0x2000, 0x80);						   // vblank was acknowledged by the $2002 read, so no NMI
	VA_TEST_FALSE(t, p->nmi);
	nes_destroy(nes);

	nes = console((rom_spec_t){1, 0, 0, 0});
	p = &nes->ppu;
	nes_write(nes, 0x2000, 0x80);
	while (!p->nmi)
	{
		nes_ppu_tick(p);
	}
	VA_TEST_INT_EQ(t, p->scanline, 241);
	nes_destroy(nes);
}

static void
test_ppu_vblank_clears_on_the_pre_render_line(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_ppu_t *p = &nes->ppu;
	while (!(p->scanline == 261 && p->dot == 0))
	{
		nes_ppu_tick(p);
	}
	p->status = 0xE0;
	nes_ppu_tick(p);
	nes_ppu_tick(p);
	VA_TEST_INT_EQ(t, p->status & 0xE0, 0);
	nes_destroy(nes);
}

static void
test_ppu_frame_takes_29780_cycles(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_run_frame(nes);
	const uint64_t first = nes->cpu.cycles;
	nes_run_frame(nes);
	const uint64_t frame = nes->cpu.cycles - first;
	// 341 * 262 / 3 = 29780.67; the CPU instruction granularity adds a few cycles of slack.
	VA_TEST_TRUE(t, frame >= 29778 && frame <= 29784);
	nes_destroy(nes);
}

static void
test_oam_dma_copies_a_page_and_stalls(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	for (unsigned i = 0; i < 256; i++)
	{
		nes->ram[0x200 + i] = (uint8_t)(i ^ 0x5Au);
	}
	nes_write(nes, 0x4014, 0x02);
	VA_TEST_INT_EQ(t, nes->ppu.oam[0], 0x5A);
	VA_TEST_INT_EQ(t, nes->ppu.oam[255], 0xFF ^ 0x5A);
	VA_TEST_TRUE(t, nes->dma_stall == 513 || nes->dma_stall == 514);
	const unsigned stall = nes->dma_stall;
	VA_TEST_INT_EQ(t, nes_step(nes), 2 + (int)stall); // the NOP and the DMA time
	VA_TEST_INT_EQ(t, nes->dma_stall, 0);
	nes_destroy(nes);
}

static void
test_controller_shift_order(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes->pad[0] = NES_BTN_A | NES_BTN_START | NES_BTN_RIGHT;
	nes_write(nes, 0x4016, 1);
	nes_write(nes, 0x4016, 0);
	const unsigned want[8] = {1, 0, 0, 1, 0, 0, 0, 1}; // A B Select Start Up Down Left Right
	for (unsigned i = 0; i < 8; i++)
	{
		VA_TEST_INT_EQ(t, nes_read(nes, 0x4016) & 1u, want[i]);
	}
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4016) & 1u, 1); // a real pad reads 1s afterwards
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4017) & 1u, 0); // the second pad has nothing held
	nes_destroy(nes);
}

int
main(void)
{
	const va_test_case_t cases[] = {
		VA_TEST_CASE(test_table_is_complete),
		VA_TEST_CASE(test_table_spot_checks),
		VA_TEST_CASE(test_power_on_state),
		VA_TEST_CASE(test_load_and_flags),
		VA_TEST_CASE(test_adc_overflow_and_carry),
		VA_TEST_CASE(test_sbc_borrow_and_overflow),
		VA_TEST_CASE(test_decimal_flag_is_ignored),
		VA_TEST_CASE(test_compare_and_bit),
		VA_TEST_CASE(test_shifts_and_rotates),
		VA_TEST_CASE(test_branch_cycles),
		VA_TEST_CASE(test_page_cross_penalty),
		VA_TEST_CASE(test_addressing_modes),
		VA_TEST_CASE(test_stack_and_subroutines),
		VA_TEST_CASE(test_php_plp_and_the_b_flag),
		VA_TEST_CASE(test_brk_and_rti),
		VA_TEST_CASE(test_irq_and_nmi),
		VA_TEST_CASE(test_read_modify_write),
		VA_TEST_CASE(test_undocumented_opcodes),
		VA_TEST_CASE(test_undocumented_immediates),
		VA_TEST_CASE(test_undocumented_nops_consume_operands),
		VA_TEST_CASE(test_jam_stops_the_cpu),
		VA_TEST_CASE(test_tsx_txs_and_inc_dec_registers),
		VA_TEST_CASE(test_header_fields),
		VA_TEST_CASE(test_header_trainer_is_skipped),
		VA_TEST_CASE(test_header_rejects_bad_images),
		VA_TEST_CASE(test_header_ignores_junk_in_old_dumps),
		VA_TEST_CASE(test_header_nes2),
		VA_TEST_CASE(test_unsupported_mapper_is_reported),
		VA_TEST_CASE(test_fingerprint_ignores_the_header),
		VA_TEST_CASE(test_console_runs_a_program),
		VA_TEST_CASE(test_nrom_16k_is_mirrored),
		VA_TEST_CASE(test_open_bus_returns_the_last_value),
		VA_TEST_CASE(test_missing_file),
		VA_TEST_CASE(test_ppu_data_port_is_buffered),
		VA_TEST_CASE(test_ppu_palette_mirrors_and_is_not_buffered),
		VA_TEST_CASE(test_ppu_nametable_mirroring),
		VA_TEST_CASE(test_ppu_pattern_tables_come_from_the_cartridge),
		VA_TEST_CASE(test_ppu_vblank_and_nmi),
		VA_TEST_CASE(test_ppu_vblank_clears_on_the_pre_render_line),
		VA_TEST_CASE(test_ppu_frame_takes_29780_cycles),
		VA_TEST_CASE(test_oam_dma_copies_a_page_and_stalls),
		VA_TEST_CASE(test_controller_shift_order),
	};
	return VA_TEST_RUN(cases);
}
