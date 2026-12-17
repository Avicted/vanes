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
	unsigned reads_of_watch;
} flat_t;

static flat_t flat;

static uint8_t
flat_read(void *ctx, uint16_t addr)
{
	flat_t *f = (flat_t *)ctx;
	if (addr == f->watch)
	{
		f->reads_of_watch++;
	}
	return f->mem[addr];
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
	const nes_bus_t bus = {flat_read, flat_write, &flat, NULL};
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
test_dummy_reads(va_test_t *t)
{
	nes_cpu_t c;
	// LDA abs,X reads the wrong page first only when the index carries.
	LOAD(&c, 0xA2, 0x01, 0xBD, 0xFF, 0x04, 0xBD, 0x10, 0x04);
	flat.watch = 0x0400;
	run(&c, 2);
	VA_TEST_INT_EQ(t, flat.reads_of_watch, 1); // $04FF + 1 = $0500, dummy read of $0400
	run(&c, 1);
	VA_TEST_INT_EQ(t, flat.reads_of_watch, 1); // $0410 + 1: no carry, no dummy read

	// STA abs,X always reads before writing.
	LOAD(&c, 0xA2, 0x01, 0x9D, 0x00, 0x03);
	flat.watch = 0x0301;
	run(&c, 2);
	VA_TEST_INT_EQ(t, flat.reads_of_watch, 1);
	VA_TEST_INT_EQ(t, flat.writes_to_watch, 1);

	// A taken branch reads the next opcode; one that crosses a page reads from the wrong page too.
	LOAD(&c, 0x90, 0x00); // BCC +0, C is clear
	flat.watch = 0x0202;
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 3);
	VA_TEST_INT_EQ(t, flat.reads_of_watch, 1);
	const uint8_t crossing[] = {0x90, 0x10};
	load_at(&c, 0x02FC, crossing, sizeof crossing);
	flat.watch = 0x02FE;
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 4);
	VA_TEST_INT_EQ(t, flat.reads_of_watch, 1); // the next opcode ($02FE), thrown away
	load_at(&c, 0x02FC, crossing, sizeof crossing);
	flat.watch = 0x020E;
	(void)nes_cpu_step(&c);
	VA_TEST_INT_EQ(t, flat.reads_of_watch, 1); // the target's low byte with the old high byte
}

// A bus whose tick asserts the IRQ line on a chosen CPU cycle.
static nes_cpu_t *tick_cpu;
static uint64_t tick_raise_at;

static void
raise_tick(void *ctx, bool second_half)
{
	(void)ctx;
	if (!second_half && tick_cpu->cycles == tick_raise_at)
	{
		tick_cpu->irq = 1;
	}
}

static void
test_interrupt_polling(va_test_t *t)
{
	nes_cpu_t c;
	// CLI: one more instruction runs before the pending IRQ is taken.
	LOAD(&c, 0x58, 0xEA, 0xEA);
	c.irq = 1;
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2); // CLI
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2); // NOP still runs
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 7); // then the IRQ
	VA_TEST_INT_EQ(t, c.pc, 0x0300);

	// SEI is just as late: an IRQ that rises while it runs is still taken after it.
	const nes_bus_t bus = {flat_read, flat_write, &flat, raise_tick};
	LOAD(&c, 0x78, 0xEA);
	c.p = 0x20;
	c.bus = bus;
	tick_cpu = &c;
	tick_raise_at = c.cycles + 1;
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 7);

	// A line that rises in the last cycle of an instruction waits for the next one.
	LOAD(&c, 0xEA, 0xEA, 0xEA);
	c.p = 0x20;
	c.bus = bus;
	tick_cpu = &c;
	tick_raise_at = c.cycles + 2; // the second cycle of the first NOP
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2);
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 2); // the next NOP runs first
	VA_TEST_INT_EQ(t, nes_cpu_step(&c), 7);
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

static uint8_t rom_buf[16 + 512 + 131072 + 32768];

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
	const size_t n = build_rom(rom_buf, sizeof rom_buf, (rom_spec_t){1, 1, 0x50, 0x00}, code, sizeof code);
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
	(void)nes_read(nes, 0x2007); // the first read returns the stale buffer
	for (unsigned i = 0; i < 6; i++)
	{
		nes_ppu_tick(&nes->ppu); // the fetch lands a few dots later
	}
	VA_TEST_INT_EQ(t, nes_read(nes, 0x2007), 0x11); // and fills it with the next byte
	for (unsigned i = 0; i < 6; i++)
	{
		nes_ppu_tick(&nes->ppu);
	}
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
test_ppu_emphasis_dims_the_other_channels(va_test_t *t)
{
	const uint32_t base = nes_palette_rgb[0x21];
	VA_TEST_TRUE(t, nes_ppu_rgb(0x21) == base);
	const uint32_t red = nes_ppu_rgb(0x21 | (1u << 6)); // $2001 bit 5
	VA_TEST_TRUE(t, (red >> 16) == (base >> 16));
	VA_TEST_TRUE(t, ((red >> 8) & 0xFFu) < ((base >> 8) & 0xFFu));
	VA_TEST_TRUE(t, (red & 0xFFu) < (base & 0xFFu));
	VA_TEST_TRUE(t, nes_ppu_rgb(0x0F | (7u << 6)) == 0); // black stays black
}

static void
test_ppu_data_port_while_rendering_steps_x_and_y(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	set_vram_addr(nes, 0x2000);
	nes_write(nes, 0x2001, 0x18);
	nes->ppu.scanline = 10;
	nes->ppu.dot = 270; // no fetch or copy happens on the next few dots
	(void)nes_read(nes, 0x2007);
	VA_TEST_INT_EQ(t, nes->ppu.v, 0x3001); // coarse X and fine Y, not +1
	nes_write(nes, 0x2001, 0x00);
	(void)nes_read(nes, 0x2007);
	VA_TEST_INT_EQ(t, nes->ppu.v, 0x3002); // rendering off: plain +1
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
test_ppu_reading_status_at_vblank_start(va_test_t *t)
{
	// Read on the dot before the flag rises: it reads clear and the flag never comes.
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_ppu_t *p = &nes->ppu;
	nes_write(nes, 0x2000, 0x80);
	while (!(p->scanline == 241 && p->dot == 1))
	{
		nes_ppu_tick(p);
	}
	VA_TEST_FALSE(t, (nes_read(nes, 0x2002) & 0x80) != 0);
	nes_ppu_tick(p);
	VA_TEST_FALSE(t, p->nmi);
	VA_TEST_FALSE(t, (p->status & NES_STATUS_VBLANK) != 0);
	nes_destroy(nes);

	// Read a dot after it rose: the flag reads set, but the NMI is taken back.
	nes = console((rom_spec_t){1, 0, 0, 0});
	p = &nes->ppu;
	nes_write(nes, 0x2000, 0x80);
	while (!(p->scanline == 241 && p->dot == 2))
	{
		nes_ppu_tick(p);
	}
	nes->cpu.nmi = p->nmi; // what the console would have handed over
	VA_TEST_TRUE(t, (nes_read(nes, 0x2002) & 0x80) != 0);
	VA_TEST_FALSE(t, nes->cpu.nmi);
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
	const uint64_t before = nes->cpu.cycles;
	nes_write(nes, 0x4014, 0x02); // the DMA runs inside the write, halting the CPU
	VA_TEST_INT_EQ(t, nes->ppu.oam[0], 0x5A);
	VA_TEST_INT_EQ(t, nes->ppu.oam[255], 0xFF ^ 0x5A);
	const uint64_t stall = nes->cpu.cycles - before;
	VA_TEST_TRUE(t, stall == 513 || stall == 514);
	nes_destroy(nes);
}

// A DMC fetch halts the CPU at a read: 3 or 4 cycles on top of the instruction, and the sample arrives.
static void
test_dmc_dma_steals_three_or_four_cycles(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes->ram[0x200] = 0xAD; // LDA $0000
	nes->ram[0x201] = 0x00;
	nes->ram[0x202] = 0x00;
	nes->apu.dmc.length = 4;
	nes->apu.dmc.addr = 0xC000;
	unsigned seen[2] = {0, 0};
	for (unsigned i = 0; i < 4; i++)
	{
		nes->cpu.pc = 0x200;
		nes->cpu.cycles += i & 1u; // vary the parity the DMA starts on
		nes->apu.dmc_request = true;
		nes->apu.dmc.buffer_full = false;
		const int cycles = nes_step(nes);
		VA_TEST_TRUE(t, cycles == 7 || cycles == 8);
		seen[cycles - 7]++;
		VA_TEST_TRUE(t, !nes->apu.dmc_request);
		VA_TEST_TRUE(t, nes->apu.dmc.buffer_full);
	}
	VA_TEST_INT_EQ(t, nes->apu.dmc.length, 0);
	VA_TEST_TRUE(t, seen[0] > 0 && seen[1] > 0); // the cost depends on which cycle the CPU is on
	nes_destroy(nes);
}

// During OAM DMA the DMC takes a get slot: two cycles more than the plain 513 or 514.
static void
test_dmc_dma_during_oam_dma_costs_two_cycles(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes->apu.dmc.length = 4;
	nes->apu.dmc.addr = 0xC000;
	nes->apu.dmc_request = true;
	const uint64_t before = nes->cpu.cycles;
	nes_write(nes, 0x4014, 0x02);
	const uint64_t stall = nes->cpu.cycles - before;
	VA_TEST_TRUE(t, stall == 515 || stall == 516);
	VA_TEST_TRUE(t, nes->apu.dmc.buffer_full);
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

// ---- APU ----

static void
tick_apu(nes_apu_t *a, unsigned cycles)
{
	for (unsigned i = 0; i < cycles; i++)
	{
		nes_apu_tick(a);
	}
}

static void
test_apu_length_table(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_write(nes, 0x4015, 0x0F);
	const uint8_t want[4] = {10, 254, 20, 2}; // the first row of the table
	for (unsigned i = 0; i < 4; i++)
	{
		nes_write(nes, 0x4003, (uint8_t)(i << 3));
		tick_apu(&nes->apu, 1); // a length write lands after the next cycle's length clock
		VA_TEST_INT_EQ(t, nes->apu.pulse[0].length, want[i]);
	}
	nes_write(nes, 0x4003, 0x1F << 3);
	tick_apu(&nes->apu, 1);
	VA_TEST_INT_EQ(t, nes->apu.pulse[0].length, 30);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4015) & 0x01, 0x01);
	nes_write(nes, 0x4015, 0x00); // disabling a channel clears its length
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4015) & 0x0F, 0);
	nes_write(nes, 0x4003, 0x08); // and a disabled channel ignores loads
	VA_TEST_INT_EQ(t, nes->apu.pulse[0].length, 0);
	nes_destroy(nes);
}

static void
test_apu_frame_counter_raises_and_clears_its_irq(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_apu_t *a = &nes->apu;
	a->fc_cycle = 0;
	tick_apu(a, 29826);
	VA_TEST_INT_EQ(t, a->irq & NES_IRQ_FRAME, 0);
	tick_apu(a, 4);
	VA_TEST_INT_EQ(t, a->irq & NES_IRQ_FRAME, NES_IRQ_FRAME);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4015) & 0x40, 0x40);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4015) & 0x40, 0); // reading the status clears it
	nes_write(nes, 0x4017, 0x40);						// inhibit
	tick_apu(a, 3 * 29830);
	VA_TEST_INT_EQ(t, a->irq & NES_IRQ_FRAME, 0);
	nes_destroy(nes);
}

// Halt and reload writes land after the next cycle's length clock; a reload of a running counter in that cycle is
// dropped.
static void
test_apu_length_writes_land_after_the_clock(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_apu_t *a = &nes->apu;
	nes_write(nes, 0x4015, 0x01);
	nes_write(nes, 0x4003, 0x38); // length 6, running
	tick_apu(a, 1);
	a->len_clocked = 0;
	nes_write(nes, 0x4000, 0x20); // halt: not visible until the next tick
	VA_TEST_TRUE(t, !a->pulse[0].env.loop);
	tick_apu(a, 1);
	VA_TEST_TRUE(t, a->pulse[0].env.loop);
	nes_write(nes, 0x4000, 0x00);
	tick_apu(a, 1);
	a->fc_cycle = 14912;		  // the next tick is the half-frame length clock
	nes_write(nes, 0x4003, 0x18); // reload with 2 in that cycle
	tick_apu(a, 1);
	VA_TEST_INT_EQ(t, a->pulse[0].length, 5); // clocked from 6, the reload ignored
	nes_destroy(nes);
}

static void
test_apu_five_step_mode_has_no_irq(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_apu_t *a = &nes->apu;
	nes_write(nes, 0x4015, 0x01);
	nes_write(nes, 0x4000, 0x00);
	nes_write(nes, 0x4003, 0x18); // length 2
	nes_write(nes, 0x4017, 0x80); // 5-step: clocks the length counter at once, after the delay
	tick_apu(a, 8);
	VA_TEST_INT_EQ(t, a->pulse[0].length, 1);
	tick_apu(a, 2 * 37282);
	VA_TEST_INT_EQ(t, a->irq & NES_IRQ_FRAME, 0);
	nes_destroy(nes);
}

static void
test_apu_mixer_matches_the_nonlinear_formula(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_apu_t *a = &nes->apu;
	a->tri.seq = 15; // the triangle holds its last step; step 15 is level 0
	VA_TEST_TRUE(t, nes_apu_mix(a) == 0.0f);
	a->dmc.level = 127;
	const double want = 159.79 / (1.0 / (127.0 / 22638.0) + 100.0);
	VA_TEST_TRUE(t, fabs((double)nes_apu_mix(a) - want) < 0.002);
	a->dmc.level = 0;
	nes_write(nes, 0x4015, 0x03);
	nes_write(nes, 0x4000, 0x3F); // constant volume 15, length halted
	nes_write(nes, 0x4004, 0x3F);
	nes_write(nes, 0x4002, 0x40);
	nes_write(nes, 0x4006, 0x40);
	nes_write(nes, 0x4003, 0x08);
	nes_write(nes, 0x4007, 0x08);
	tick_apu(a, 1);
	a->pulse[0].seq = 1; // a high step of duty 0
	a->pulse[1].seq = 1;
	a->pulse[0].duty = 0;
	a->pulse[1].duty = 0;
	const double both = 95.88 / (8128.0 / 30.0 + 100.0);
	VA_TEST_TRUE(t, fabs((double)nes_apu_mix(a) - both) < 0.0005);
	nes_destroy(nes);
}

static void
test_apu_sweep_mutes_and_negates_differently(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_apu_t *a = &nes->apu;
	a->pulse[0].sweep_negate = a->pulse[1].sweep_negate = true;
	a->pulse[0].sweep_shift = a->pulse[1].sweep_shift = 1;
	// Pulse 1 subtracts one more than pulse 2 (one's complement against two's complement): each is
	// observable through the period a sweep clock writes back.
	for (unsigned i = 0; i < 2; i++)
	{
		a->pulse[i].sweep_on = true;
		a->pulse[i].sweep_divider = 0;
		a->pulse[i].length = 1;
	}
	nes_write(nes, 0x4015, 0x03);
	nes_write(nes, 0x4003, 0x08);
	nes_write(nes, 0x4007, 0x08);
	a->pulse[0].period = 0x100;
	a->pulse[1].period = 0x100;
	a->pulse[0].sweep_reload = a->pulse[1].sweep_reload = false;
	tick_apu(a, 14913 + 10); // past the first half-frame clock
	VA_TEST_INT_EQ(t, a->pulse[0].period, 0x100 - 0x80 - 1);
	VA_TEST_INT_EQ(t, a->pulse[1].period, 0x100 - 0x80);
	nes_destroy(nes);
}

static void
test_apu_noise_sequence(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_apu_t *a = &nes->apu;
	VA_TEST_INT_EQ(t, a->noise.shift, 1);
	nes_write(nes, 0x400E, 0x00);			   // period 4, long mode
	tick_apu(a, 2 * 4);						   // a noise step every 4 timer clocks of 2 CPU cycles
	VA_TEST_INT_EQ(t, a->noise.shift, 0x4000); // 1 ^ 0 feeds bit 14
	nes_write(nes, 0x400E, 0x80);
	a->noise.shift = 1;
	a->noise.timer = 0;
	tick_apu(a, 2 * 4);
	VA_TEST_INT_EQ(t, a->noise.shift, 0x4000);
	nes_destroy(nes);
}

static void
test_apu_dmc_plays_a_sample_and_raises_its_irq(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes_apu_t *a = &nes->apu;
	nes_write(nes, 0x4010, 0x8F); // IRQ on, no loop, fastest rate (54 cycles)
	nes_write(nes, 0x4012, 0x00); // $C000
	nes_write(nes, 0x4013, 0x01); // 17 bytes
	nes_write(nes, 0x4015, 0x10);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4015) & 0x10, 0x10);
	VA_TEST_TRUE(t, a->dmc_request); // the first byte is asked for at once, the machine fetches it
	VA_TEST_INT_EQ(t, a->dmc.length, 17);
	for (unsigned i = 0; i < 17 * 8 * 54 + 200; i++)
	{
		nes_apu_tick(a);
		if (a->dmc_request)
		{
			nes_apu_dmc_complete(a);
		}
	}
	VA_TEST_INT_EQ(t, a->dmc.length, 0);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4015) & 0x90, 0x80); // finished, IRQ flag up
	nes_write(nes, 0x4015, 0x10 & 0);					   // writing $4015 acknowledges it
	VA_TEST_INT_EQ(t, nes_read(nes, 0x4015) & 0x80, 0);
	nes_destroy(nes);
}

static void
test_apu_irq_reaches_the_cpu(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes->apu.fc_cycle = 29820;
	nes->cpu.p = (uint8_t)(nes->cpu.p & ~(1u << NES_FLAG_I));
	for (unsigned i = 0; i < 10; i++)
	{
		nes_step(nes);
	}
	VA_TEST_INT_EQ(t, nes->cpu.irq & NES_IRQ_FRAME, NES_IRQ_FRAME);
	nes_destroy(nes);
}

static void
test_apu_makes_48k_samples(va_test_t *t)
{
	nes_t *nes = console((rom_spec_t){1, 0, 0, 0});
	nes->apu.tri.seq = 15;
	for (unsigned i = 0; i < NES_CPU_HZ / 10; i++)
	{
		nes_apu_tick(&nes->apu);
	}
	const size_t n = nes_apu_available(&nes->apu);
	VA_TEST_TRUE(t, n >= 4799 && n <= 4801);
	int16_t buf[64];
	VA_TEST_INT_EQ(t, nes_apu_drain(&nes->apu, buf, 64), 64);
	VA_TEST_INT_EQ(t, nes_apu_available(&nes->apu), n - 64);
	for (unsigned i = 0; i < 64; i++)
	{
		VA_TEST_INT_EQ(t, buf[i], 0); // silence in, silence out
	}
	nes_destroy(nes);
}

// ---- mappers ----

// A console whose 16 KiB PRG banks start with the byte bank+1 and whose 8 KiB CHR banks start with
// 0x80+bank, so a read tells which bank is mapped. (Bank 0's first byte replaces the NOP.)
static nes_t *
marked_console(rom_spec_t spec)
{
	const uint8_t code[] = {0xEA};
	const size_t n = build_rom(rom_buf, sizeof rom_buf, spec, code, sizeof code);
	const size_t trainer = (spec.flags6 & 4u) != 0 ? 512u : 0u;
	uint8_t *prg = rom_buf + 16 + trainer;
	for (unsigned i = 0; i < spec.prg_banks; i++)
	{
		prg[(size_t)i * 16384u] = (uint8_t)(i + 1u);
	}
	for (unsigned i = 0; i < spec.chr_banks; i++)
	{
		prg[(size_t)spec.prg_banks * 16384u + (size_t)i * 8192u] = (uint8_t)(0x80u + i);
	}
	nes_t *nes = NULL;
	if (n == 0 || nes_create(&nes, rom_buf, n) != NES_OK)
	{
		fputs("test setup: cannot build a console\n", stderr);
		exit(1);
	}
	return nes;
}

static void
test_uxrom_switches_the_low_bank(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){8, 0, 0x20, 0x00});
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 1);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 8); // the last bank is fixed
	nes_write(nes, 0x8000, 3);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 4);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 8);
	nes_destroy(nes);
}

static void
test_cnrom_switches_chr(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){2, 4, 0x30, 0x00});
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x80);
	nes_write(nes, 0x8000, 2);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x82);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 1); // PRG does not move
	nes_destroy(nes);
}

static void
test_axrom_selects_32k_and_a_nametable(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){8, 0, 0x70, 0x00});
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 1);
	nes_write(nes, 0x8000, 0x12); // bank 2 (32 KiB), second nametable
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 5);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 6);
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_SINGLE_HI);
	nes_write(nes, 0x8000, 0x00);
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_SINGLE_LO);
	nes_destroy(nes);
}

static void
test_gxrom_selects_prg_and_chr(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){4, 4, 0x20, 0x40});
	VA_TEST_INT_EQ(t, nes->cart.header.mapper, 66);
	nes_write(nes, 0x8000, 0x13); // PRG 32 KiB bank 1, CHR bank 3
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 3);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x83);
	nes_destroy(nes);
}

// Five serial writes load a register; the register is picked by the address of the last one.
static void
mmc1_load(nes_t *nes, uint16_t addr, uint8_t value)
{
	for (unsigned i = 0; i < 5; i++)
	{
		nes->cpu.cycles += 3; // a store takes at least 3 cycles; the chip ignores a write right after another
		nes_write(nes, addr, (uint8_t)((value >> i) & 1u));
	}
}

static void
test_mmc1_ignores_back_to_back_writes(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){8, 4, 0x10, 0x00});
	nes->cpu.cycles = 100;
	nes_write(nes, 0xE000, 1); // the two writes of one read-modify-write instruction
	nes->cpu.cycles++;
	nes_write(nes, 0xE000, 1);
	VA_TEST_INT_EQ(t, nes->cart.ops->state_size > 0, 1);
	for (unsigned i = 0; i < 3; i++) // three more bits: the register would only load if the second one had counted
	{
		nes->cpu.cycles += 3;
		nes_write(nes, 0xE000, 0);
	}
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 1); // still bank 0: only four bits arrived
	nes->cpu.cycles += 3;
	nes_write(nes, 0xE000, 0);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 2); // five bits: 0b00001 = bank 1
	nes_destroy(nes);
}

static void
test_mmc1_ram_disable_bit(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){8, 4, 0x12, 0x00});
	nes_write(nes, 0x6000, 0x42);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x6000), 0x42);
	mmc1_load(nes, 0xE000, 0x10); // PRG-RAM disabled
	nes_write(nes, 0x6000, 0x99);
	mmc1_load(nes, 0xE000, 0x00);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x6000), 0x42);
	nes_destroy(nes);
}

static void
test_color_dreams_bnrom_camerica_nina_180(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){4, 4, 0xB0, 0x00}); // 11
	nes_write(nes, 0x8000, 0x21);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 3);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x82);
	nes_destroy(nes);

	nes = marked_console((rom_spec_t){4, 0, 0x20, 0x20}); // 34, BNROM
	nes_write(nes, 0x8000, 1);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 3);
	nes_destroy(nes);

	nes = marked_console((rom_spec_t){8, 0, 0x70, 0x40}); // 71
	nes_write(nes, 0xC000, 3);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 4);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 8);
	nes_write(nes, 0x9000, 0x10);
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_SINGLE_HI);
	nes_destroy(nes);

	nes = marked_console((rom_spec_t){4, 4, 0xF0, 0x40}); // 79
	nes_write(nes, 0x4100, 0x0A);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 3);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x82);
	nes_destroy(nes);

	nes = marked_console((rom_spec_t){8, 0, 0x40, 0xB0}); // 180
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 1);
	nes_write(nes, 0x8000, 3);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 4);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 1);
	nes_destroy(nes);
}

static void
test_mmc2_latches_switch_chr_after_the_fetch(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){4, 4, 0x90, 0x00}); // 9
	nes_write(nes, 0xA000, 2);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 2);			  // 8 KiB bank 2 = the first half of 16 KiB bank 1
	nes_write(nes, 0xB000, 2);								  // left, latch $FD
	nes_write(nes, 0xC000, 4);								  // left, latch $FE
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x82); // powers on with $FE
	(void)nes_ppu_read(&nes->ppu, 0x0FD8);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x81);
	(void)nes_ppu_read(&nes->ppu, 0x0FE8);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x82);
	nes_destroy(nes);
}

static void
test_cycle_irq_boards(va_test_t *t)
{
	// NTDEC (mapper 40): 4096 cycles after $A000, acknowledged by $8000.
	nes_t *nes = marked_console((rom_spec_t){4, 1, 0x80, 0x20});
	nes_write(nes, 0xA000, 0);
	for (unsigned i = 0; i < 4095; i++)
	{
		nes->cart.ops->cpu_tick(&nes->cart);
	}
	VA_TEST_INT_EQ(t, nes->cart.irq, 0);
	nes->cart.ops->cpu_tick(&nes->cart);
	VA_TEST_INT_EQ(t, nes->cart.irq, 1);
	nes_write(nes, 0x8000, 0);
	VA_TEST_INT_EQ(t, nes->cart.irq, 0);
	nes_destroy(nes);

	// FME-7 (mapper 69): the counter wraps below zero.
	nes = marked_console((rom_spec_t){4, 4, 0x50, 0x40});
	nes_write(nes, 0x8000, 14);
	nes_write(nes, 0xA000, 2); // low byte
	nes_write(nes, 0x8000, 15);
	nes_write(nes, 0xA000, 0);
	nes_write(nes, 0x8000, 13);
	nes_write(nes, 0xA000, 0x81); // count and interrupt
	nes->cart.ops->cpu_tick(&nes->cart);
	nes->cart.ops->cpu_tick(&nes->cart);
	VA_TEST_INT_EQ(t, nes->cart.irq, 0);
	nes->cart.ops->cpu_tick(&nes->cart); // 2 -> 1 -> 0 -> wraps on the third tick
	VA_TEST_INT_EQ(t, nes->cart.irq, 1);
	nes_destroy(nes);
}

static void
drain_audio(nes_t *nes)
{
	int16_t scratch[512];
	while (nes_apu_drain(&nes->apu, scratch, 512) != 0)
	{
	}
}

static void
test_save_state_replays_identically(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){8, 4, 0x10, 0x00}); // MMC1: a board with registers to restore
	nes_write(nes, 0x6000, 0x5A);
	for (int i = 0; i < 5; i++)
	{
		nes_run_frame(nes);
	}
	drain_audio(nes); // loading drops queued audio, so compare with nothing queued
	uint8_t *a = NULL;
	size_t alen = 0;
	VA_TEST_INT_EQ(t, nes_save_state(nes, &a, &alen), NES_OK);
	for (int i = 0; i < 5; i++)
	{
		nes_run_frame(nes);
	}
	nes_write(nes, 0x6000, 0x11);
	drain_audio(nes);
	uint8_t *b = NULL;
	size_t blen = 0;
	VA_TEST_INT_EQ(t, nes_save_state(nes, &b, &blen), NES_OK);

	VA_TEST_INT_EQ(t, nes_load_state(nes, a, alen), NES_OK);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x6000), 0x5A); // PRG-RAM went back too
	for (int i = 0; i < 5; i++)
	{
		nes_run_frame(nes);
	}
	nes_write(nes, 0x6000, 0x11);
	drain_audio(nes);
	uint8_t *c = NULL;
	size_t clen = 0;
	VA_TEST_INT_EQ(t, nes_save_state(nes, &c, &clen), NES_OK);
	VA_TEST_INT_EQ(t, blen == clen && memcmp(b, c, blen) == 0, 1);

	// Damaged, truncated and foreign blobs are refused and leave the machine alone.
	VA_TEST_INT_EQ(t, nes_load_state(nes, a, alen - 1), NES_ERR_STATE);
	a[0] ^= 1;
	VA_TEST_INT_EQ(t, nes_load_state(nes, a, alen), NES_ERR_STATE);
	a[0] ^= 1;
	nes_t *other = marked_console((rom_spec_t){4, 4, 0x10, 0x00});
	VA_TEST_INT_EQ(t, nes_load_state(other, a, alen), NES_ERR_STATE);
	nes_destroy(other);
	free(a);
	free(b);
	free(c);
	nes_destroy(nes);
}

static void
test_fme7_and_namco108_banking(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){4, 4, 0x50, 0x40}); // 69
	nes_write(nes, 0x8000, 9);
	nes_write(nes, 0xA000, 2); // $8000: 8 KiB bank 2
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 2);
	nes_write(nes, 0x8000, 1);
	nes_write(nes, 0xA000, 8); // CHR slot 1 ($0400) = 1 KiB bank 8
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0400), 0x81);
	nes_write(nes, 0x8000, 12);
	nes_write(nes, 0xA000, 2);
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_SINGLE_LO);
	nes_destroy(nes);

	nes = marked_console((rom_spec_t){4, 4, 0xE0, 0xC0}); // 206
	nes_write(nes, 0x8000, 6);
	nes_write(nes, 0x8001, 2);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 2);
	nes_write(nes, 0xA000, 1); // no mirroring control
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_HORIZONTAL);
	nes_destroy(nes);
}

static void
test_mmc1_serial_registers(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){8, 4, 0x10, 0x00});
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 8); // power-on: last bank fixed
	mmc1_load(nes, 0xE000, 2);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 3);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 8);
	mmc1_load(nes, 0x8000, 0x08 | 0x02); // PRG mode 2 (first fixed), vertical
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_VERTICAL);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 1);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 3);
	mmc1_load(nes, 0x8000, 0x00); // 32 KiB mode, one-screen low
	mmc1_load(nes, 0xE000, 5);	  // the low bit is ignored: banks 4 and 5
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 5);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 6);
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_SINGLE_LO);
	// 4 KiB CHR mode: the registers pick 4 KiB banks, so bank 3 is the second half of 8 KiB bank 1.
	mmc1_load(nes, 0x8000, 0x10);
	mmc1_load(nes, 0xA000, 2);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x81);
	mmc1_load(nes, 0xA000, 3);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0);
	mmc1_load(nes, 0xA000, 0);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x80);
	// A write with bit 7 set restarts the shift register and fixes the last bank at $C000.
	nes->cpu.cycles += 3;
	nes_write(nes, 0xE000, 1);
	nes->cpu.cycles += 3;
	nes_write(nes, 0xE000, 0x80);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 8);
	nes_destroy(nes);
}

static void
mmc3_reg(nes_t *nes, uint8_t select, uint8_t value)
{
	nes_write(nes, 0x8000, select);
	nes_write(nes, 0x8001, value);
}

static void
test_mmc3_prg_banking(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){8, 2, 0x40, 0x00}); // 16 banks of 8 KiB
	// 8 KiB banks are not marked individually, only every second one is (16 KiB granularity), so
	// pick even banks: bank 2 starts 16 KiB bank 2 (marker 2).
	mmc3_reg(nes, 6, 2);
	mmc3_reg(nes, 7, 4);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 2);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xA000), 3);
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 8); // second to last 8 KiB bank: 16 KiB bank 7 (marker 8)
	VA_TEST_INT_EQ(t, nes_read(nes, 0xE000), 0);
	nes_write(nes, 0x8000, 0x46); // PRG mode 1: $8000 and $C000 swap
	VA_TEST_INT_EQ(t, nes_read(nes, 0xC000), 2);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x8000), 8);
	nes_write(nes, 0xA000, 1);
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_HORIZONTAL);
	nes_write(nes, 0xA000, 0);
	VA_TEST_INT_EQ(t, nes->cart.mirror, NES_MIRROR_VERTICAL);
	nes_destroy(nes);
}

static void
test_mmc3_chr_banking_and_inversion(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){2, 4, 0x40, 0x00}); // 32 KiB CHR: 32 banks of 1 KiB
	mmc3_reg(nes, 0, 8);										 // R0, 2 KiB at $0000: 1 KiB banks 8 and 9
	mmc3_reg(nes, 2, 16);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x81); // CHR bank 1 begins at 1 KiB bank 8
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x1000), 0x82); // R2 at $1000: 1 KiB bank 16
	nes_write(nes, 0x8000, 0x80);							  // inversion: the halves swap
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x0000), 0x82);
	VA_TEST_INT_EQ(t, nes_ppu_read(&nes->ppu, 0x1000), 0x81);
	nes_destroy(nes);
}

// A12 low for a while, then high.
static void
mmc3_edge(nes_t *nes, uint64_t dot)
{
	nes->cart.ops->ppu_bus(&nes->cart, 0x0000, dot);
	nes->cart.ops->ppu_bus(&nes->cart, 0x1000, dot + 20);
}

static void
test_mmc3_irq_counts_a12_edges(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){2, 1, 0x40, 0x00});
	nes_write(nes, 0xC000, 2); // latch
	nes_write(nes, 0xC001, 0); // reload
	nes_write(nes, 0xE001, 0); // enable
	mmc3_edge(nes, 100);	   // reloads to 2
	mmc3_edge(nes, 200);	   // 1
	VA_TEST_FALSE(t, nes->cart.irq);
	mmc3_edge(nes, 300); // 0: IRQ
	VA_TEST_TRUE(t, nes->cart.irq);
	nes_write(nes, 0xE000, 0); // disable acknowledges
	VA_TEST_FALSE(t, nes->cart.irq);
	nes_destroy(nes);
}

static void
test_mmc3_irq_ignores_a12_glitches(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){2, 1, 0x40, 0x00});
	nes_write(nes, 0xC000, 0);
	nes_write(nes, 0xC001, 0);
	nes_write(nes, 0xE001, 0);
	nes->cart.ops->ppu_bus(&nes->cart, 0x1000, 10); // the board starts with A12 low: a first rise
	VA_TEST_TRUE(t, nes->cart.irq);					// reload 0 counts as zero at once
	nes_write(nes, 0xE000, 0);
	nes_write(nes, 0xE001, 0);
	nes->cart.ops->ppu_bus(&nes->cart, 0x0000, 50);
	nes->cart.ops->ppu_bus(&nes->cart, 0x1000, 53); // low for 3 dots only: filtered
	VA_TEST_FALSE(t, nes->cart.irq);
	nes->cart.ops->ppu_bus(&nes->cart, 0x0000, 60);
	nes->cart.ops->ppu_bus(&nes->cart, 0x1000, 70);
	VA_TEST_TRUE(t, nes->cart.irq);
	nes_destroy(nes);
}

static void
test_mmc3_irq_reaches_the_cpu(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){2, 1, 0x40, 0x00});
	nes->cart.irq = true;
	nes_step(nes);
	VA_TEST_INT_EQ(t, nes->cpu.irq & NES_IRQ_MAPPER, NES_IRQ_MAPPER);
	nes->cart.irq = false;
	nes_step(nes);
	VA_TEST_INT_EQ(t, nes->cpu.irq & NES_IRQ_MAPPER, 0);
	nes_destroy(nes);
}

static void
test_battery_ram_round_trips_through_a_file(va_test_t *t)
{
	const char *path = "build/test_battery.sav";
	nes_t *nes = console((rom_spec_t){1, 1, 0x02, 0x00});
	nes_write(nes, 0x6000, 0xA5);
	nes_write(nes, 0x7FFF, 0x5A);
	VA_TEST_INT_EQ(t, nes_write_save(nes, path), NES_OK);
	nes_destroy(nes);

	nes = console((rom_spec_t){1, 1, 0x02, 0x00});
	VA_TEST_INT_EQ(t, nes_read(nes, 0x6000), 0);
	VA_TEST_INT_EQ(t, nes_load_save(nes, path), NES_OK);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x6000), 0xA5);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x7FFF), 0x5A);
	nes_destroy(nes);

	nes = console((rom_spec_t){1, 1, 0x00, 0x00}); // no battery: nothing is read or written
	VA_TEST_INT_EQ(t, nes_load_save(nes, path), NES_OK);
	VA_TEST_INT_EQ(t, nes_read(nes, 0x6000), 0);
	nes_destroy(nes);
	(void)remove(path);
}

static void
test_save_path(va_test_t *t)
{
	char buf[16];
	VA_TEST_TRUE(t, nes_save_path("a.nes", buf, sizeof buf));
	VA_TEST_STR_EQ(t, buf, "a.nes.sav");
	VA_TEST_FALSE(t, nes_save_path("0123456789abcdef", buf, sizeof buf));
}

static void
test_state_path_slots(va_test_t *t)
{
	char buf[32];
	VA_TEST_TRUE(t, nes_state_path("a.nes", 0, buf, sizeof buf));
	VA_TEST_STR_EQ(t, buf, "a.nes.state");
	VA_TEST_TRUE(t, nes_state_path("a.nes", 3, buf, sizeof buf));
	VA_TEST_STR_EQ(t, buf, "a.nes.state3");
	VA_TEST_FALSE(t, nes_state_path("0123456789abcdef0123456789", 3, buf, sizeof buf));
}

static void
test_save_state_into_matches_save_state(va_test_t *t)
{
	nes_t *nes = marked_console((rom_spec_t){8, 4, 0x10, 0x00});
	for (int i = 0; i < 3; i++)
	{
		nes_run_frame(nes);
	}
	drain_audio(nes);
	uint8_t *a = NULL;
	size_t alen = 0;
	VA_TEST_INT_EQ(t, nes_save_state(nes, &a, &alen), NES_OK);
	const size_t cap = nes_state_size(nes);
	VA_TEST_INT_EQ(t, alen == cap, 1);
	uint8_t *b = (uint8_t *)malloc(cap);
	size_t blen = 0;
	VA_TEST_INT_EQ(t, nes_save_state_into(nes, b, cap - 1, &blen), NES_ERR_SIZE);
	VA_TEST_INT_EQ(t, nes_save_state_into(nes, b, cap, &blen), NES_OK);
	VA_TEST_INT_EQ(t, blen == alen && memcmp(a, b, alen) == 0, 1);
	free(a);
	free(b);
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
		VA_TEST_CASE(test_dummy_reads),
		VA_TEST_CASE(test_interrupt_polling),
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
		VA_TEST_CASE(test_ppu_emphasis_dims_the_other_channels),
		VA_TEST_CASE(test_ppu_data_port_while_rendering_steps_x_and_y),
		VA_TEST_CASE(test_ppu_nametable_mirroring),
		VA_TEST_CASE(test_ppu_pattern_tables_come_from_the_cartridge),
		VA_TEST_CASE(test_ppu_vblank_and_nmi),
		VA_TEST_CASE(test_ppu_reading_status_at_vblank_start),
		VA_TEST_CASE(test_ppu_vblank_clears_on_the_pre_render_line),
		VA_TEST_CASE(test_ppu_frame_takes_29780_cycles),
		VA_TEST_CASE(test_oam_dma_copies_a_page_and_stalls),
		VA_TEST_CASE(test_dmc_dma_steals_three_or_four_cycles),
		VA_TEST_CASE(test_dmc_dma_during_oam_dma_costs_two_cycles),
		VA_TEST_CASE(test_controller_shift_order),
		VA_TEST_CASE(test_apu_length_table),
		VA_TEST_CASE(test_apu_frame_counter_raises_and_clears_its_irq),
		VA_TEST_CASE(test_apu_length_writes_land_after_the_clock),
		VA_TEST_CASE(test_apu_five_step_mode_has_no_irq),
		VA_TEST_CASE(test_apu_mixer_matches_the_nonlinear_formula),
		VA_TEST_CASE(test_apu_sweep_mutes_and_negates_differently),
		VA_TEST_CASE(test_apu_noise_sequence),
		VA_TEST_CASE(test_apu_dmc_plays_a_sample_and_raises_its_irq),
		VA_TEST_CASE(test_apu_irq_reaches_the_cpu),
		VA_TEST_CASE(test_apu_makes_48k_samples),
		VA_TEST_CASE(test_uxrom_switches_the_low_bank),
		VA_TEST_CASE(test_cnrom_switches_chr),
		VA_TEST_CASE(test_axrom_selects_32k_and_a_nametable),
		VA_TEST_CASE(test_gxrom_selects_prg_and_chr),
		VA_TEST_CASE(test_mmc1_serial_registers),
		VA_TEST_CASE(test_mmc1_ignores_back_to_back_writes),
		VA_TEST_CASE(test_mmc1_ram_disable_bit),
		VA_TEST_CASE(test_color_dreams_bnrom_camerica_nina_180),
		VA_TEST_CASE(test_mmc2_latches_switch_chr_after_the_fetch),
		VA_TEST_CASE(test_cycle_irq_boards),
		VA_TEST_CASE(test_fme7_and_namco108_banking),
		VA_TEST_CASE(test_save_state_replays_identically),
		VA_TEST_CASE(test_mmc3_prg_banking),
		VA_TEST_CASE(test_mmc3_chr_banking_and_inversion),
		VA_TEST_CASE(test_mmc3_irq_counts_a12_edges),
		VA_TEST_CASE(test_mmc3_irq_ignores_a12_glitches),
		VA_TEST_CASE(test_mmc3_irq_reaches_the_cpu),
		VA_TEST_CASE(test_battery_ram_round_trips_through_a_file),
		VA_TEST_CASE(test_save_path),
		VA_TEST_CASE(test_state_path_slots),
		VA_TEST_CASE(test_save_state_into_matches_save_state),
	};
	return VA_TEST_RUN(cases);
}
