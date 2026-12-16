// iNES / NES 2.0 cartridge images.
#ifndef NES_CART_H
#define NES_CART_H

#include "va.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum nes_err_e
{
	NES_OK = 0,
	NES_ERR_NOMEM,
	NES_ERR_MAGIC,	   // not an iNES file
	NES_ERR_TRUNCATED, // the file is shorter than its header says
	NES_ERR_SIZE,	   // a zero or absurd PRG size
	NES_ERR_MAPPER,	   // a mapper this emulator does not implement
	NES_ERR_IO,
	NES_ERR_STATE // a save state from another ROM, another build, or not a save state at all
} nes_err_t;

typedef enum nes_mirror_e
{
	NES_MIRROR_HORIZONTAL,
	NES_MIRROR_VERTICAL,
	NES_MIRROR_FOUR,
	NES_MIRROR_SINGLE_LO,
	NES_MIRROR_SINGLE_HI
} nes_mirror_t;

#define NES_PRG_BANK 16384u
#define NES_CHR_BANK 8192u

// The parsed 16-byte header. The sizes are in bytes; prg and chr point into the image that was parsed.
typedef struct nes_header_s
{
	uint16_t mapper;
	uint8_t submapper;
	bool nes2;
	bool battery;
	bool trainer;
	nes_mirror_t mirror;
	size_t prg_size;
	size_t chr_size; // 0: the board has CHR-RAM
	size_t prg_ram_size;
	size_t chr_ram_size;
	const uint8_t *prg;
	const uint8_t *chr;
} nes_header_t;

// Parses an image (header, optional trainer, PRG, CHR). Nothing is copied or allocated.
nes_err_t
nes_header_parse(const uint8_t *data, size_t len, nes_header_t *out);

const char *
nes_err_str(nes_err_t err);

// A fingerprint of the PRG and CHR data (the header and trainer are left out, so a re-headered dump
// of the same game gets the same value).
uint64_t
nes_header_fingerprint(const nes_header_t *h);

#endif
