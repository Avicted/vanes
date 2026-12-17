// The 2A03's 6502 core (no decimal mode), instruction-stepped and cycle counted.
#ifndef NES_CPU_H
#define NES_CPU_H

#include <stdbool.h>
#include <stdint.h>

// Bit numbers of the status register.
enum
{
	NES_FLAG_C = 0,
	NES_FLAG_Z = 1,
	NES_FLAG_I = 2,
	NES_FLAG_D = 3,
	NES_FLAG_B = 4,
	NES_FLAG_U = 5,
	NES_FLAG_V = 6,
	NES_FLAG_N = 7
};

typedef struct nes_bus_s
{
	uint8_t (*read)(void *ctx, uint16_t addr);
	void (*write)(void *ctx, uint16_t addr, uint8_t value);
	void *ctx;
	// Optional: called twice per CPU cycle so the rest of the machine (PPU, APU, DMA) advances in step with
	// the CPU: first before that cycle's bus access, then (`second_half`) after it. NULL for a bare CPU.
	void (*tick)(void *ctx, bool second_half);
} nes_bus_t;

typedef struct nes_cpu_s
{
	uint16_t pc;
	uint8_t a;
	uint8_t x;
	uint8_t y;
	uint8_t sp;
	uint8_t p;
	uint64_t cycles;
	unsigned spent; // cycles the current instruction has run so far (bus accesses plus padding)
	bool nmi;		// an NMI edge waiting to be taken
	uint32_t irq;	// one bit per asserted IRQ source (a level, not an edge)
	bool jammed;	// executed a JAM opcode: only a reset recovers
	// The bus access of the cycle being run, for DMA that halts the CPU: halted cycles repeat a read (and a
	// write makes DMA wait). Internal cycles are reads with no address of their own (`access_real` false).
	uint16_t access_addr;
	bool access_write;
	bool access_real;
	// Interrupt polling sees the lines as they were before the instruction's last cycle, so what rose during
	// that cycle waits for the next instruction. `late_*` are the lines that rose in the cycles after the poll.
	bool late_nmi;
	uint32_t late_irq;
	bool late_keep; // the next cycle adds to `late_*` instead of replacing them (taken branches)
	// CLI, SEI and PLP change I too late for the poll: the instruction after them still sees the old value.
	bool i_valid;
	bool i_prev;
	nes_bus_t bus;
} nes_cpu_t;

typedef enum nes_mode_e
{
	NES_MODE_IMP,
	NES_MODE_ACC,
	NES_MODE_IMM,
	NES_MODE_ZP,
	NES_MODE_ZPX,
	NES_MODE_ZPY,
	NES_MODE_ABS,
	NES_MODE_ABX,
	NES_MODE_ABY,
	NES_MODE_IND,
	NES_MODE_IZX,
	NES_MODE_IZY,
	NES_MODE_REL
} nes_mode_t;

#define NES_OP_PAGE		  1u // one more cycle when the indexed address crosses a page
#define NES_OP_UNOFFICIAL 2u

typedef struct nes_opinfo_s
{
	const char *name; // "LDA"; the unstable undocumented opcodes are "XXX", JAM is "JAM"
	nes_mode_t mode;
	uint8_t cycles;
	uint8_t flags;
	uint8_t op; // an internal id
} nes_opinfo_t;

const nes_opinfo_t *
nes_cpu_opinfo(uint8_t opcode);

// Operand bytes of an instruction, 0 to 2.
unsigned
nes_mode_operand_bytes(nes_mode_t mode);

// Power-on state, then the reset sequence (7 cycles, pc from $FFFC).
void
nes_cpu_power_on(nes_cpu_t *c, nes_bus_t bus);

// What the reset line does: pc from $FFFC, I set, sp down by 3, 7 cycles.
void
nes_cpu_reset(nes_cpu_t *c);

// Runs one instruction, or the interrupt entry sequence when one is pending, calling bus.tick once per
// cycle (bus accesses as they happen; internal cycles are padded at the end). Returns the cycles used.
int
nes_cpu_step(nes_cpu_t *c);

#endif
