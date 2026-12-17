// The console: CPU, bus and cartridge. Everything hangs off nes_t, so a program (or a test) can
// run any number of machines.
#ifndef NES_H
#define NES_H

#include "apu.h"
#include "cart.h"
#include "cpu.h"
#include "mappers.h"
#include "ppu.h"

// Controller buttons, in the order the pad shifts them out.
enum
{
	NES_BTN_A = 0x01,
	NES_BTN_B = 0x02,
	NES_BTN_SELECT = 0x04,
	NES_BTN_START = 0x08,
	NES_BTN_UP = 0x10,
	NES_BTN_DOWN = 0x20,
	NES_BTN_LEFT = 0x40,
	NES_BTN_RIGHT = 0x80
};

typedef struct nes_s
{
	va_arena_t *arena; // owns this struct and everything below
	va_map_t mappers;
	nes_cart_t cart;
	nes_cpu_t cpu;
	nes_ppu_t ppu;
	nes_apu_t apu;
	uint8_t ram[2048];
	uint8_t pad[2];		  // the buttons held right now (the frontend writes this)
	uint8_t pad_shift[2]; // what the program reads out of $4016 / $4017
	bool pad_strobe;
	uint8_t open_bus;
	uint64_t fingerprint; // of the PRG and CHR data
} nes_t;

// Builds a console around a ROM image (the bytes are copied; the caller keeps its buffer).
nes_err_t
nes_create(nes_t **out, const uint8_t *rom, size_t len);

void
nes_destroy(nes_t *nes);

void
nes_reset(nes_t *nes);

// One CPU instruction. The CPU ticks the machine on every bus access (the APU 1 cycle and the PPU 3
// dots), and OAM DMA and DMC sample fetches steal cycles where they happen, so a register access
// lands on the right PPU dot. Returns the CPU cycles taken, stolen ones included.
int
nes_step(nes_t *nes);

// Runs until the PPU finishes a frame (it enters vblank).
void
nes_run_frame(nes_t *nes);

uint8_t
nes_read(nes_t *nes, uint16_t addr);

void
nes_write(nes_t *nes, uint16_t addr, uint8_t value);

// Battery-backed PRG-RAM. Load returns NES_OK and leaves the RAM alone when the board has no battery
// or the file does not exist yet; a file of the wrong size is NES_ERR_SIZE. Save does nothing (NES_OK)
// on a board without a battery.
nes_err_t
nes_load_save(nes_t *nes, const char *path);

nes_err_t
nes_write_save(const nes_t *nes, const char *path);

// Save states: the whole machine (CPU, PPU, APU, RAM, cartridge registers and RAM) as a blob that only loads
// back into the same game built from the same sources (NES_ERR_STATE otherwise). Loading drops queued audio.
nes_err_t
nes_save_state(const nes_t *nes, uint8_t **out, size_t *len);

nes_err_t
nes_load_state(nes_t *nes, const uint8_t *data, size_t len);

// Reads a whole file into the vector (which the caller destroys with VA_VEC_DESTROY).
typedef VA_VEC_T(uint8_t) nes_bytes_t;

nes_err_t
nes_read_file(const char *path, nes_bytes_t *out);

// "<rom>.sav" into `out` (false if it does not fit).
bool
nes_save_path(const char *rom_path, char *out, size_t cap);

// "<rom>.state" for slot 0 (the file older versions wrote), "<rom>.stateN" for slots 1 and up.
bool
nes_state_path(const char *rom_path, int slot, char *out, size_t cap);

// Size of a save state blob, and a save into a caller's buffer (NES_ERR_SIZE if `cap` is smaller than that).
size_t
nes_state_size(const nes_t *nes);

nes_err_t
nes_save_state_into(const nes_t *nes, uint8_t *buf, size_t cap, size_t *len);

// Whole-file helpers for the state blob (nes_save_state's buffer is malloc'd; the caller frees it).
nes_err_t
nes_write_file(const char *path, const uint8_t *data, size_t len);

#endif
