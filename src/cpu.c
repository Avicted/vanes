#include "cpu.h"

#include "va.h"

enum
{
	OP_ADC,
	OP_AND,
	OP_ASL,
	OP_BCC,
	OP_BCS,
	OP_BEQ,
	OP_BIT,
	OP_BMI,
	OP_BNE,
	OP_BPL,
	OP_BRK,
	OP_BVC,
	OP_BVS,
	OP_CLC,
	OP_CLD,
	OP_CLI,
	OP_CLV,
	OP_CMP,
	OP_CPX,
	OP_CPY,
	OP_DEC,
	OP_DEX,
	OP_DEY,
	OP_EOR,
	OP_INC,
	OP_INX,
	OP_INY,
	OP_JMP,
	OP_JSR,
	OP_LDA,
	OP_LDX,
	OP_LDY,
	OP_LSR,
	OP_NOP,
	OP_ORA,
	OP_PHA,
	OP_PHP,
	OP_PLA,
	OP_PLP,
	OP_ROL,
	OP_ROR,
	OP_RTI,
	OP_RTS,
	OP_SBC,
	OP_SEC,
	OP_SED,
	OP_SEI,
	OP_STA,
	OP_STX,
	OP_STY,
	OP_TAX,
	OP_TAY,
	OP_TSX,
	OP_TXA,
	OP_TXS,
	OP_TYA,
	// Undocumented, but stable and used by real software and by nestest.
	OP_ALR,
	OP_ANC,
	OP_ARR,
	OP_AXS,
	OP_DCP,
	OP_ISB,
	OP_LAX,
	OP_RLA,
	OP_RRA,
	OP_SAX,
	OP_SLO,
	OP_SRE,
	// Unstable undocumented opcodes: they consume their operand and do nothing else.
	OP_XXX,
	OP_JAM
};

#define PG						   NES_OP_PAGE
#define UN						   NES_OP_UNOFFICIAL
#define I(op, mode, cycles, flags) {#op, NES_MODE_##mode, cycles, flags, OP_##op}

// The whole opcode matrix, sixteen opcodes per row.
static const nes_opinfo_t table[256] = {
	I(BRK, IMP, 7, 0),		 I(ORA, IZX, 6, 0),	 I(JAM, IMP, 2, UN), I(SLO, IZX, 8, UN),
	I(NOP, ZP, 3, UN),		 I(ORA, ZP, 3, 0),	 I(ASL, ZP, 5, 0),	 I(SLO, ZP, 5, UN),
	I(PHP, IMP, 3, 0),		 I(ORA, IMM, 2, 0),	 I(ASL, ACC, 2, 0),	 I(ANC, IMM, 2, UN),
	I(NOP, ABS, 4, UN),		 I(ORA, ABS, 4, 0),	 I(ASL, ABS, 6, 0),	 I(SLO, ABS, 6, UN),
	I(BPL, REL, 2, 0),		 I(ORA, IZY, 5, PG), I(JAM, IMP, 2, UN), I(SLO, IZY, 8, UN),
	I(NOP, ZPX, 4, UN),		 I(ORA, ZPX, 4, 0),	 I(ASL, ZPX, 6, 0),	 I(SLO, ZPX, 6, UN),
	I(CLC, IMP, 2, 0),		 I(ORA, ABY, 4, PG), I(NOP, IMP, 2, UN), I(SLO, ABY, 7, UN),
	I(NOP, ABX, 4, UN | PG), I(ORA, ABX, 4, PG), I(ASL, ABX, 7, 0),	 I(SLO, ABX, 7, UN),
	I(JSR, ABS, 6, 0),		 I(AND, IZX, 6, 0),	 I(JAM, IMP, 2, UN), I(RLA, IZX, 8, UN),
	I(BIT, ZP, 3, 0),		 I(AND, ZP, 3, 0),	 I(ROL, ZP, 5, 0),	 I(RLA, ZP, 5, UN),
	I(PLP, IMP, 4, 0),		 I(AND, IMM, 2, 0),	 I(ROL, ACC, 2, 0),	 I(ANC, IMM, 2, UN),
	I(BIT, ABS, 4, 0),		 I(AND, ABS, 4, 0),	 I(ROL, ABS, 6, 0),	 I(RLA, ABS, 6, UN),
	I(BMI, REL, 2, 0),		 I(AND, IZY, 5, PG), I(JAM, IMP, 2, UN), I(RLA, IZY, 8, UN),
	I(NOP, ZPX, 4, UN),		 I(AND, ZPX, 4, 0),	 I(ROL, ZPX, 6, 0),	 I(RLA, ZPX, 6, UN),
	I(SEC, IMP, 2, 0),		 I(AND, ABY, 4, PG), I(NOP, IMP, 2, UN), I(RLA, ABY, 7, UN),
	I(NOP, ABX, 4, UN | PG), I(AND, ABX, 4, PG), I(ROL, ABX, 7, 0),	 I(RLA, ABX, 7, UN),
	I(RTI, IMP, 6, 0),		 I(EOR, IZX, 6, 0),	 I(JAM, IMP, 2, UN), I(SRE, IZX, 8, UN),
	I(NOP, ZP, 3, UN),		 I(EOR, ZP, 3, 0),	 I(LSR, ZP, 5, 0),	 I(SRE, ZP, 5, UN),
	I(PHA, IMP, 3, 0),		 I(EOR, IMM, 2, 0),	 I(LSR, ACC, 2, 0),	 I(ALR, IMM, 2, UN),
	I(JMP, ABS, 3, 0),		 I(EOR, ABS, 4, 0),	 I(LSR, ABS, 6, 0),	 I(SRE, ABS, 6, UN),
	I(BVC, REL, 2, 0),		 I(EOR, IZY, 5, PG), I(JAM, IMP, 2, UN), I(SRE, IZY, 8, UN),
	I(NOP, ZPX, 4, UN),		 I(EOR, ZPX, 4, 0),	 I(LSR, ZPX, 6, 0),	 I(SRE, ZPX, 6, UN),
	I(CLI, IMP, 2, 0),		 I(EOR, ABY, 4, PG), I(NOP, IMP, 2, UN), I(SRE, ABY, 7, UN),
	I(NOP, ABX, 4, UN | PG), I(EOR, ABX, 4, PG), I(LSR, ABX, 7, 0),	 I(SRE, ABX, 7, UN),
	I(RTS, IMP, 6, 0),		 I(ADC, IZX, 6, 0),	 I(JAM, IMP, 2, UN), I(RRA, IZX, 8, UN),
	I(NOP, ZP, 3, UN),		 I(ADC, ZP, 3, 0),	 I(ROR, ZP, 5, 0),	 I(RRA, ZP, 5, UN),
	I(PLA, IMP, 4, 0),		 I(ADC, IMM, 2, 0),	 I(ROR, ACC, 2, 0),	 I(ARR, IMM, 2, UN),
	I(JMP, IND, 5, 0),		 I(ADC, ABS, 4, 0),	 I(ROR, ABS, 6, 0),	 I(RRA, ABS, 6, UN),
	I(BVS, REL, 2, 0),		 I(ADC, IZY, 5, PG), I(JAM, IMP, 2, UN), I(RRA, IZY, 8, UN),
	I(NOP, ZPX, 4, UN),		 I(ADC, ZPX, 4, 0),	 I(ROR, ZPX, 6, 0),	 I(RRA, ZPX, 6, UN),
	I(SEI, IMP, 2, 0),		 I(ADC, ABY, 4, PG), I(NOP, IMP, 2, UN), I(RRA, ABY, 7, UN),
	I(NOP, ABX, 4, UN | PG), I(ADC, ABX, 4, PG), I(ROR, ABX, 7, 0),	 I(RRA, ABX, 7, UN),
	I(NOP, IMM, 2, UN),		 I(STA, IZX, 6, 0),	 I(NOP, IMM, 2, UN), I(SAX, IZX, 6, UN),
	I(STY, ZP, 3, 0),		 I(STA, ZP, 3, 0),	 I(STX, ZP, 3, 0),	 I(SAX, ZP, 3, UN),
	I(DEY, IMP, 2, 0),		 I(NOP, IMM, 2, UN), I(TXA, IMP, 2, 0),	 I(XXX, IMM, 2, UN),
	I(STY, ABS, 4, 0),		 I(STA, ABS, 4, 0),	 I(STX, ABS, 4, 0),	 I(SAX, ABS, 4, UN),
	I(BCC, REL, 2, 0),		 I(STA, IZY, 6, 0),	 I(JAM, IMP, 2, UN), I(XXX, IZY, 6, UN),
	I(STY, ZPX, 4, 0),		 I(STA, ZPX, 4, 0),	 I(STX, ZPY, 4, 0),	 I(SAX, ZPY, 4, UN),
	I(TYA, IMP, 2, 0),		 I(STA, ABY, 5, 0),	 I(TXS, IMP, 2, 0),	 I(XXX, ABY, 5, UN),
	I(XXX, ABX, 5, UN),		 I(STA, ABX, 5, 0),	 I(XXX, ABY, 5, UN), I(XXX, ABY, 5, UN),
	I(LDY, IMM, 2, 0),		 I(LDA, IZX, 6, 0),	 I(LDX, IMM, 2, 0),	 I(LAX, IZX, 6, UN),
	I(LDY, ZP, 3, 0),		 I(LDA, ZP, 3, 0),	 I(LDX, ZP, 3, 0),	 I(LAX, ZP, 3, UN),
	I(TAY, IMP, 2, 0),		 I(LDA, IMM, 2, 0),	 I(TAX, IMP, 2, 0),	 I(XXX, IMM, 2, UN),
	I(LDY, ABS, 4, 0),		 I(LDA, ABS, 4, 0),	 I(LDX, ABS, 4, 0),	 I(LAX, ABS, 4, UN),
	I(BCS, REL, 2, 0),		 I(LDA, IZY, 5, PG), I(JAM, IMP, 2, UN), I(LAX, IZY, 5, UN | PG),
	I(LDY, ZPX, 4, 0),		 I(LDA, ZPX, 4, 0),	 I(LDX, ZPY, 4, 0),	 I(LAX, ZPY, 4, UN),
	I(CLV, IMP, 2, 0),		 I(LDA, ABY, 4, PG), I(TSX, IMP, 2, 0),	 I(XXX, ABY, 4, UN | PG),
	I(LDY, ABX, 4, PG),		 I(LDA, ABX, 4, PG), I(LDX, ABY, 4, PG), I(LAX, ABY, 4, UN | PG),
	I(CPY, IMM, 2, 0),		 I(CMP, IZX, 6, 0),	 I(NOP, IMM, 2, UN), I(DCP, IZX, 8, UN),
	I(CPY, ZP, 3, 0),		 I(CMP, ZP, 3, 0),	 I(DEC, ZP, 5, 0),	 I(DCP, ZP, 5, UN),
	I(INY, IMP, 2, 0),		 I(CMP, IMM, 2, 0),	 I(DEX, IMP, 2, 0),	 I(AXS, IMM, 2, UN),
	I(CPY, ABS, 4, 0),		 I(CMP, ABS, 4, 0),	 I(DEC, ABS, 6, 0),	 I(DCP, ABS, 6, UN),
	I(BNE, REL, 2, 0),		 I(CMP, IZY, 5, PG), I(JAM, IMP, 2, UN), I(DCP, IZY, 8, UN),
	I(NOP, ZPX, 4, UN),		 I(CMP, ZPX, 4, 0),	 I(DEC, ZPX, 6, 0),	 I(DCP, ZPX, 6, UN),
	I(CLD, IMP, 2, 0),		 I(CMP, ABY, 4, PG), I(NOP, IMP, 2, UN), I(DCP, ABY, 7, UN),
	I(NOP, ABX, 4, UN | PG), I(CMP, ABX, 4, PG), I(DEC, ABX, 7, 0),	 I(DCP, ABX, 7, UN),
	I(CPX, IMM, 2, 0),		 I(SBC, IZX, 6, 0),	 I(NOP, IMM, 2, UN), I(ISB, IZX, 8, UN),
	I(CPX, ZP, 3, 0),		 I(SBC, ZP, 3, 0),	 I(INC, ZP, 5, 0),	 I(ISB, ZP, 5, UN),
	I(INX, IMP, 2, 0),		 I(SBC, IMM, 2, 0),	 I(NOP, IMP, 2, 0),	 I(SBC, IMM, 2, UN),
	I(CPX, ABS, 4, 0),		 I(SBC, ABS, 4, 0),	 I(INC, ABS, 6, 0),	 I(ISB, ABS, 6, UN),
	I(BEQ, REL, 2, 0),		 I(SBC, IZY, 5, PG), I(JAM, IMP, 2, UN), I(ISB, IZY, 8, UN),
	I(NOP, ZPX, 4, UN),		 I(SBC, ZPX, 4, 0),	 I(INC, ZPX, 6, 0),	 I(ISB, ZPX, 6, UN),
	I(SED, IMP, 2, 0),		 I(SBC, ABY, 4, PG), I(NOP, IMP, 2, UN), I(ISB, ABY, 7, UN),
	I(NOP, ABX, 4, UN | PG), I(SBC, ABX, 4, PG), I(INC, ABX, 7, 0),	 I(ISB, ABX, 7, UN),
};

#undef I
#undef UN
#undef PG

const nes_opinfo_t *
nes_cpu_opinfo(uint8_t opcode)
{
	return &table[opcode];
}

unsigned
nes_mode_operand_bytes(nes_mode_t mode)
{
	switch (mode)
	{
	case NES_MODE_IMP:
	case NES_MODE_ACC:
		return 0;
	case NES_MODE_ABS:
	case NES_MODE_ABX:
	case NES_MODE_ABY:
	case NES_MODE_IND:
		return 2;
	default:
		return 1;
	}
}

// ---- bus and flag helpers ---------------------------------------------------------------------

// One CPU cycle runs in two halves around its bus access: the machine is ticked up to the access, then
// for the rest of the cycle. Lines that rise in a cycle are remembered as late for the interrupt poll.
static void
tick(nes_cpu_t *c, bool second_half)
{
	if (c->bus.tick == NULL)
	{
		return;
	}
	const bool nmi_before = c->nmi;
	const uint32_t irq_before = c->irq;
	c->bus.tick(c->bus.ctx, second_half);
	const bool nmi_rose = c->nmi && !nmi_before;
	const uint32_t irq_rose = c->irq & ~irq_before;
	const bool keep = second_half || c->late_keep;
	c->late_nmi = (keep && c->late_nmi) || nmi_rose;
	c->late_irq = (keep ? c->late_irq : 0u) | irq_rose;
	if (!second_half)
	{
		c->late_keep = false;
	}
}

// Runs the first half of a cycle. `addr` is what the cycle puts on the bus, `real` is false for internal cycles.
static void
cycle_at(nes_cpu_t *c, uint16_t addr, bool write, bool real)
{
	c->cycles++;
	c->spent++;
	c->access_addr = addr;
	c->access_write = write;
	c->access_real = real;
	tick(c, false);
}

static void
cycle(nes_cpu_t *c)
{
	cycle_at(c, 0, false, false);
}

// Runs the cycles of an instruction that had no bus access of their own (internal work, page
// crossings, taken branches) so the total matches `cycles`.
static void
finish(nes_cpu_t *c, int cycles)
{
	while (c->spent < (unsigned)cycles)
	{
		cycle(c);
		tick(c, true);
	}
}

static uint8_t
rd(nes_cpu_t *c, uint16_t addr)
{
	cycle_at(c, addr, false, true);
	const uint8_t value = c->bus.read(c->bus.ctx, addr);
	tick(c, true);
	return value;
}

static void
wr(nes_cpu_t *c, uint16_t addr, uint8_t value)
{
	cycle_at(c, addr, true, true);
	c->bus.write(c->bus.ctx, addr, value);
	tick(c, true);
}

static uint16_t
rd16(nes_cpu_t *c, uint16_t addr)
{
	const uint8_t bytes[2] = {rd(c, addr), rd(c, (uint16_t)(addr + 1u))};
	return va_bits_load_le16(bytes);
}

static uint8_t
fetch(nes_cpu_t *c)
{
	return rd(c, c->pc++);
}

static uint16_t
fetch16(nes_cpu_t *c)
{
	const uint16_t value = rd16(c, c->pc);
	c->pc = (uint16_t)(c->pc + 2u);
	return value;
}

static bool
flag(const nes_cpu_t *c, unsigned bit)
{
	return va_bits_test64(c->p, bit);
}

static void
set_flag(nes_cpu_t *c, unsigned bit, bool on)
{
	c->p = (uint8_t)(on ? va_bits_set64(c->p, bit) : va_bits_clear64(c->p, bit));
}

static void
set_nz(nes_cpu_t *c, uint8_t value)
{
	set_flag(c, NES_FLAG_Z, value == 0);
	set_flag(c, NES_FLAG_N, va_bits_test64(value, 7));
}

static void
push(nes_cpu_t *c, uint8_t value)
{
	wr(c, (uint16_t)(0x0100u | c->sp), value);
	c->sp--;
}

static uint8_t
pull(nes_cpu_t *c)
{
	c->sp++;
	return rd(c, (uint16_t)(0x0100u | c->sp));
}

static void
push16(nes_cpu_t *c, uint16_t value)
{
	push(c, (uint8_t)(value >> 8));
	push(c, (uint8_t)value);
}

static uint16_t
pull16(nes_cpu_t *c)
{
	const uint8_t bytes[2] = {pull(c), pull(c)};
	return va_bits_load_le16(bytes);
}

// ---- arithmetic -------------------------------------------------------------------------------

static void
adc(nes_cpu_t *c, uint8_t m)
{
	const unsigned sum = (unsigned)c->a + m + (flag(c, NES_FLAG_C) ? 1u : 0u);
	const uint8_t result = (uint8_t)sum;
	set_flag(c, NES_FLAG_C, sum > 0xFFu);
	set_flag(c, NES_FLAG_V, va_bits_test64((uint8_t)(~(c->a ^ m) & (c->a ^ result)), 7));
	c->a = result;
	set_nz(c, result);
}

static void
compare(nes_cpu_t *c, uint8_t reg, uint8_t m)
{
	set_flag(c, NES_FLAG_C, reg >= m);
	set_nz(c, (uint8_t)(reg - m));
}

static uint8_t
asl(nes_cpu_t *c, uint8_t v)
{
	set_flag(c, NES_FLAG_C, va_bits_test64(v, 7));
	v = (uint8_t)(v << 1);
	set_nz(c, v);
	return v;
}

static uint8_t
lsr(nes_cpu_t *c, uint8_t v)
{
	set_flag(c, NES_FLAG_C, va_bits_test64(v, 0));
	v = (uint8_t)(v >> 1);
	set_nz(c, v);
	return v;
}

static uint8_t
rol(nes_cpu_t *c, uint8_t v)
{
	const uint8_t carry_in = flag(c, NES_FLAG_C) ? 1u : 0u;
	set_flag(c, NES_FLAG_C, va_bits_test64(v, 7));
	v = (uint8_t)(v << 1 | carry_in);
	set_nz(c, v);
	return v;
}

static uint8_t
ror(nes_cpu_t *c, uint8_t v)
{
	const uint8_t carry_in = flag(c, NES_FLAG_C) ? 0x80u : 0u;
	set_flag(c, NES_FLAG_C, va_bits_test64(v, 0));
	v = (uint8_t)(v >> 1 | carry_in);
	set_nz(c, v);
	return v;
}

// The read-modify-write instructions, documented and not: returns the value to store back.
static uint8_t
modify(nes_cpu_t *c, unsigned op, uint8_t v)
{
	switch (op)
	{
	case OP_ASL:
		return asl(c, v);
	case OP_LSR:
		return lsr(c, v);
	case OP_ROL:
		return rol(c, v);
	case OP_ROR:
		return ror(c, v);
	case OP_INC:
		v++;
		set_nz(c, v);
		return v;
	case OP_DEC:
		v--;
		set_nz(c, v);
		return v;
	case OP_SLO:
		v = asl(c, v);
		c->a |= v;
		set_nz(c, c->a);
		return v;
	case OP_RLA:
		v = rol(c, v);
		c->a &= v;
		set_nz(c, c->a);
		return v;
	case OP_SRE:
		v = lsr(c, v);
		c->a ^= v;
		set_nz(c, c->a);
		return v;
	case OP_RRA:
		v = ror(c, v);
		adc(c, v);
		return v;
	case OP_DCP:
		v--;
		compare(c, c->a, v);
		return v;
	default: // OP_ISB
		v++;
		adc(c, (uint8_t)~v);
		return v;
	}
}

static bool
is_rmw(unsigned op)
{
	switch (op)
	{
	case OP_ASL:
	case OP_LSR:
	case OP_ROL:
	case OP_ROR:
	case OP_INC:
	case OP_DEC:
	case OP_SLO:
	case OP_RLA:
	case OP_SRE:
	case OP_RRA:
	case OP_DCP:
	case OP_ISB:
		return true;
	default:
		return false;
	}
}

// ---- control ----------------------------------------------------------------------------------

// The pushes and the vector fetch shared by IRQ, NMI and BRK (`brk` sets B in the pushed status). An NMI
// that arrives before the vector is read takes over from an IRQ or a BRK.
static void
interrupt_tail(nes_cpu_t *c, uint16_t vector, bool brk)
{
	push16(c, c->pc);
	if (vector != 0xFFFAu && c->nmi)
	{
		c->nmi = false;
		vector = 0xFFFAu;
	}
	push(c, (uint8_t)(c->p | (1u << NES_FLAG_U) | (brk ? 1u << NES_FLAG_B : 0u)));
	set_flag(c, NES_FLAG_I, true);
	c->pc = rd16(c, vector);
	// The first instruction of the handler always runs before the next interrupt is taken.
	c->late_nmi = true;
	c->late_irq = ~0u;
}

static int
interrupt(nes_cpu_t *c, uint16_t vector)
{
	(void)rd(c, c->pc);
	(void)rd(c, c->pc);
	interrupt_tail(c, vector, false);
	finish(c, 7);
	return 7;
}

void
nes_cpu_reset(nes_cpu_t *c)
{
	c->sp = (uint8_t)(c->sp - 3u);
	set_flag(c, NES_FLAG_I, true);
	c->nmi = false;
	c->irq = 0;
	c->late_nmi = false;
	c->late_irq = 0;
	c->late_keep = false;
	c->i_valid = false;
	c->jammed = false;
	// The reset sequence is not run through the bus tick: the PPU and APU have their own reset.
	const uint8_t vec[2] = {c->bus.read(c->bus.ctx, 0xFFFC), c->bus.read(c->bus.ctx, 0xFFFD)};
	c->pc = va_bits_load_le16(vec);
	c->cycles += 7;
}

void
nes_cpu_power_on(nes_cpu_t *c, nes_bus_t bus)
{
	c->a = 0;
	c->x = 0;
	c->y = 0;
	c->sp = 0;
	c->p = (uint8_t)(1u << NES_FLAG_U);
	c->cycles = 0;
	c->bus = bus;
	nes_cpu_reset(c); // sp 0 - 3 = $FD, I set, P = $24
}

// A taken branch reads the next opcode and drops it, and one more byte from the wrong page when the
// target is on another page.
static int
branch(nes_cpu_t *c, bool taken, uint16_t target)
{
	if (!taken)
	{
		return 0;
	}
	const bool crossed = ((c->pc ^ target) & 0xFF00u) != 0;
	// A taken branch that stays on its page ignores an interrupt that rose in its last two cycles.
	c->late_keep = !crossed;
	(void)rd(c, c->pc);
	if (crossed)
	{
		(void)rd(c, (uint16_t)((c->pc & 0xFF00u) | (target & 0xFFu)));
	}
	c->pc = target;
	return crossed ? 2 : 1;
}

// Indexed addressing computes the low byte first, so it reads the address with the old high byte. Loads
// only do that when the index carried; stores and read-modify-write always do.
static void
dummy_indexed(nes_cpu_t *c, const nes_opinfo_t *info, uint16_t base, uint16_t ea, bool crossed)
{
	if (crossed || (info->flags & NES_OP_PAGE) == 0)
	{
		(void)rd(c, (uint16_t)((base & 0xFF00u) | (ea & 0xFFu)));
	}
}

int
nes_cpu_step(nes_cpu_t *c)
{
	c->spent = 0;
	if (c->jammed)
	{
		finish(c, 2);
		return 2;
	}
	// Whatever rose in the last cycle of the previous instruction is not seen yet.
	const bool nmi_pending = c->nmi && !c->late_nmi;
	const bool irq_pending = (c->irq & ~c->late_irq) != 0;
	const bool i_seen = c->i_valid ? c->i_prev : flag(c, NES_FLAG_I);
	c->late_nmi = false;
	c->late_irq = 0;
	c->i_valid = false;
	if (nmi_pending)
	{
		c->nmi = false;
		return interrupt(c, 0xFFFA);
	}
	if (irq_pending && !i_seen)
	{
		return interrupt(c, 0xFFFE);
	}
	const bool i_before = flag(c, NES_FLAG_I);

	const nes_opinfo_t *info = &table[fetch(c)];
	int cycles = info->cycles;

	// The effective address, and whether indexing crossed a page.
	uint16_t ea = 0;
	bool crossed = false;
	switch (info->mode)
	{
	case NES_MODE_IMP:
	case NES_MODE_ACC:
		if (info->op != OP_BRK)
		{
			(void)rd(c, c->pc); // the byte after the opcode is read and thrown away
		}
		break;
	case NES_MODE_IMM:
		ea = c->pc++;
		break;
	case NES_MODE_ZP:
		ea = fetch(c);
		break;
	case NES_MODE_ZPX:
	case NES_MODE_ZPY:
	{
		const uint8_t zp = fetch(c);
		(void)rd(c, zp); // dummy read of the unindexed address
		ea = (uint8_t)(zp + (info->mode == NES_MODE_ZPX ? c->x : c->y));
		break;
	}
	case NES_MODE_ABS:
		ea = fetch16(c);
		break;
	case NES_MODE_ABX:
	case NES_MODE_ABY:
	{
		const uint16_t base = fetch16(c);
		ea = (uint16_t)(base + (info->mode == NES_MODE_ABX ? c->x : c->y));
		crossed = ((base ^ ea) & 0xFF00u) != 0;
		dummy_indexed(c, info, base, ea, crossed);
		break;
	}
	case NES_MODE_IND:
	{
		// JMP ($xxFF) reads its high byte from $xx00: the 6502 never carries into the page.
		const uint16_t ptr = fetch16(c);
		const uint8_t bytes[2] = {rd(c, ptr), rd(c, (uint16_t)((ptr & 0xFF00u) | ((ptr + 1u) & 0xFFu)))};
		ea = va_bits_load_le16(bytes);
		break;
	}
	case NES_MODE_IZX:
	{
		const uint8_t base = fetch(c);
		(void)rd(c, base); // dummy read before the index is added
		const uint8_t zp = (uint8_t)(base + c->x);
		const uint8_t bytes[2] = {rd(c, zp), rd(c, (uint8_t)(zp + 1u))};
		ea = va_bits_load_le16(bytes);
		break;
	}
	case NES_MODE_IZY:
	{
		const uint8_t zp = fetch(c);
		const uint8_t bytes[2] = {rd(c, zp), rd(c, (uint8_t)(zp + 1u))};
		const uint16_t base = va_bits_load_le16(bytes);
		ea = (uint16_t)(base + c->y);
		crossed = ((base ^ ea) & 0xFF00u) != 0;
		dummy_indexed(c, info, base, ea, crossed);
		break;
	}
	case NES_MODE_REL:
	{
		const int8_t offset = (int8_t)fetch(c);
		ea = (uint16_t)(c->pc + offset);
		break;
	}
	}
	if (crossed && (info->flags & NES_OP_PAGE) != 0)
	{
		cycles++;
	}

	const unsigned op = info->op;
	if (is_rmw(op))
	{
		if (info->mode == NES_MODE_ACC)
		{
			c->a = modify(c, op, c->a);
		}
		else
		{
			const uint8_t old = rd(c, ea);
			wr(c, ea, old); // the dummy write: some mapper registers see it
			wr(c, ea, modify(c, op, old));
		}
		finish(c, cycles);
		return cycles;
	}

	switch (op)
	{
	case OP_ADC:
		adc(c, rd(c, ea));
		break;
	case OP_SBC:
		adc(c, (uint8_t)~rd(c, ea));
		break;
	case OP_AND:
		c->a &= rd(c, ea);
		set_nz(c, c->a);
		break;
	case OP_ORA:
		c->a |= rd(c, ea);
		set_nz(c, c->a);
		break;
	case OP_EOR:
		c->a ^= rd(c, ea);
		set_nz(c, c->a);
		break;
	case OP_CMP:
		compare(c, c->a, rd(c, ea));
		break;
	case OP_CPX:
		compare(c, c->x, rd(c, ea));
		break;
	case OP_CPY:
		compare(c, c->y, rd(c, ea));
		break;
	case OP_BIT:
	{
		const uint8_t m = rd(c, ea);
		set_flag(c, NES_FLAG_Z, (c->a & m) == 0);
		set_flag(c, NES_FLAG_V, va_bits_test64(m, 6));
		set_flag(c, NES_FLAG_N, va_bits_test64(m, 7));
		break;
	}
	case OP_LDA:
		c->a = rd(c, ea);
		set_nz(c, c->a);
		break;
	case OP_LDX:
		c->x = rd(c, ea);
		set_nz(c, c->x);
		break;
	case OP_LDY:
		c->y = rd(c, ea);
		set_nz(c, c->y);
		break;
	case OP_LAX:
		c->a = rd(c, ea);
		c->x = c->a;
		set_nz(c, c->a);
		break;
	case OP_STA:
		wr(c, ea, c->a);
		break;
	case OP_STX:
		wr(c, ea, c->x);
		break;
	case OP_STY:
		wr(c, ea, c->y);
		break;
	case OP_SAX:
		wr(c, ea, (uint8_t)(c->a & c->x));
		break;
	case OP_TAX:
		c->x = c->a;
		set_nz(c, c->x);
		break;
	case OP_TAY:
		c->y = c->a;
		set_nz(c, c->y);
		break;
	case OP_TXA:
		c->a = c->x;
		set_nz(c, c->a);
		break;
	case OP_TYA:
		c->a = c->y;
		set_nz(c, c->a);
		break;
	case OP_TSX:
		c->x = c->sp;
		set_nz(c, c->x);
		break;
	case OP_TXS:
		c->sp = c->x;
		break;
	case OP_INX:
		c->x++;
		set_nz(c, c->x);
		break;
	case OP_INY:
		c->y++;
		set_nz(c, c->y);
		break;
	case OP_DEX:
		c->x--;
		set_nz(c, c->x);
		break;
	case OP_DEY:
		c->y--;
		set_nz(c, c->y);
		break;
	case OP_PHA:
		push(c, c->a);
		break;
	case OP_PHP:
		push(c, (uint8_t)(c->p | (1u << NES_FLAG_B) | (1u << NES_FLAG_U)));
		break;
	case OP_PLA:
		c->a = pull(c);
		set_nz(c, c->a);
		break;
	case OP_PLP:
		c->p = (uint8_t)((pull(c) & ~(1u << NES_FLAG_B)) | (1u << NES_FLAG_U));
		break;
	case OP_CLC:
		set_flag(c, NES_FLAG_C, false);
		break;
	case OP_SEC:
		set_flag(c, NES_FLAG_C, true);
		break;
	case OP_CLI:
		set_flag(c, NES_FLAG_I, false);
		break;
	case OP_SEI:
		set_flag(c, NES_FLAG_I, true);
		break;
	case OP_CLD:
		set_flag(c, NES_FLAG_D, false);
		break;
	case OP_SED:
		set_flag(c, NES_FLAG_D, true);
		break;
	case OP_CLV:
		set_flag(c, NES_FLAG_V, false);
		break;
	case OP_JMP:
		c->pc = ea;
		break;
	case OP_JSR:
		push16(c, (uint16_t)(c->pc - 1u));
		c->pc = ea;
		break;
	case OP_RTS:
		c->pc = (uint16_t)(pull16(c) + 1u);
		break;
	case OP_RTI:
		c->p = (uint8_t)((pull(c) & ~(1u << NES_FLAG_B)) | (1u << NES_FLAG_U));
		c->pc = pull16(c);
		break;
	case OP_BRK:
		(void)fetch(c); // BRK is followed by a padding byte that RTI skips
		interrupt_tail(c, 0xFFFE, true);
		break;
	case OP_BCC:
		cycles += branch(c, !flag(c, NES_FLAG_C), ea);
		break;
	case OP_BCS:
		cycles += branch(c, flag(c, NES_FLAG_C), ea);
		break;
	case OP_BNE:
		cycles += branch(c, !flag(c, NES_FLAG_Z), ea);
		break;
	case OP_BEQ:
		cycles += branch(c, flag(c, NES_FLAG_Z), ea);
		break;
	case OP_BPL:
		cycles += branch(c, !flag(c, NES_FLAG_N), ea);
		break;
	case OP_BMI:
		cycles += branch(c, flag(c, NES_FLAG_N), ea);
		break;
	case OP_BVC:
		cycles += branch(c, !flag(c, NES_FLAG_V), ea);
		break;
	case OP_BVS:
		cycles += branch(c, flag(c, NES_FLAG_V), ea);
		break;
	case OP_ANC:
		c->a &= rd(c, ea);
		set_nz(c, c->a);
		set_flag(c, NES_FLAG_C, flag(c, NES_FLAG_N));
		break;
	case OP_ALR:
		c->a = lsr(c, (uint8_t)(c->a & rd(c, ea)));
		break;
	case OP_ARR:
	{
		const uint8_t v = (uint8_t)(c->a & rd(c, ea));
		c->a = (uint8_t)(v >> 1 | (flag(c, NES_FLAG_C) ? 0x80u : 0u));
		set_nz(c, c->a);
		set_flag(c, NES_FLAG_C, va_bits_test64(c->a, 6));
		set_flag(c, NES_FLAG_V, va_bits_test64(c->a, 6) != va_bits_test64(c->a, 5));
		break;
	}
	case OP_AXS:
	{
		const uint8_t ax = (uint8_t)(c->a & c->x);
		const uint8_t m = rd(c, ea);
		set_flag(c, NES_FLAG_C, ax >= m);
		c->x = (uint8_t)(ax - m);
		set_nz(c, c->x);
		break;
	}
	case OP_NOP:
		if (info->mode != NES_MODE_IMP)
		{
			(void)rd(c, ea); // the undocumented NOPs still read their operand
		}
		break;
	case OP_JAM:
		c->jammed = true;
		c->pc--; // stays on the JAM
		break;
	default: // OP_XXX
		break;
	}

	if (op == OP_CLI || op == OP_SEI || op == OP_PLP)
	{
		c->i_valid = true;
		c->i_prev = i_before;
	}
	finish(c, cycles);
	return cycles;
}
