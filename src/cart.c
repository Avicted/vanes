#include "cart.h"

#include <string.h>

#define NES_MAX_ROM_BYTES ((uint64_t)64 << 20)

// A NES 2.0 ROM size: a 12-bit count of banks, or (when the high nibble is 0xF) an exponent and a
// multiplier. Returns false when the size is not representable.
static bool
nes2_rom_size(unsigned lsb, unsigned msb, uint64_t bank, uint64_t *out)
{
	if (msb != 0xFu)
	{
		*out = ((uint64_t)msb << 8 | lsb) * bank;
		return true;
	}
	const unsigned exponent = (unsigned)va_bits_extract64(lsb, 2, 6);
	const uint64_t multiplier = va_bits_extract64(lsb, 0, 2) * 2 + 1;
	if (exponent > 30)
	{
		return false;
	}
	*out = ((uint64_t)1 << exponent) * multiplier;
	return true;
}

// A NES 2.0 RAM size nibble: 0 is none, n is 64 << n bytes.
static size_t
nes2_ram_size(uint64_t nibble)
{
	return nibble == 0 ? 0 : (size_t)64 << nibble;
}

nes_err_t
nes_header_parse(const uint8_t *data, size_t len, nes_header_t *out)
{
	static const uint8_t magic[4] = {'N', 'E', 'S', 0x1A};
	if (len < 16 || memcmp(data, magic, sizeof magic) != 0)
	{
		return NES_ERR_MAGIC;
	}

	const uint64_t flags6 = data[6];
	const uint64_t flags7 = data[7];
	nes_header_t h;
	memset(&h, 0, sizeof h);

	h.nes2 = va_bits_extract64(flags7, 2, 2) == 2;
	h.battery = va_bits_test64(flags6, 1);
	h.trainer = va_bits_test64(flags6, 2);
	if (va_bits_test64(flags6, 3))
	{
		h.mirror = NES_MIRROR_FOUR;
	}
	else
	{
		h.mirror = va_bits_test64(flags6, 0) ? NES_MIRROR_VERTICAL : NES_MIRROR_HORIZONTAL;
	}

	// Old dumps put text ("DiskDude!") in bytes 7..15; their upper mapper nibble is garbage.
	const bool dirty = !h.nes2 && (data[12] | data[13] | data[14] | data[15]) != 0;
	uint64_t mapper = va_bits_extract64(flags6, 4, 4);
	if (!dirty)
	{
		mapper |= va_bits_extract64(flags7, 4, 4) << 4;
	}

	uint64_t prg = 0;
	uint64_t chr = 0;
	if (h.nes2)
	{
		mapper |= va_bits_extract64(data[8], 0, 4) << 8;
		h.submapper = (uint8_t)va_bits_extract64(data[8], 4, 4);
		if (!nes2_rom_size(data[4], (unsigned)va_bits_extract64(data[9], 0, 4), NES_PRG_BANK, &prg) ||
			!nes2_rom_size(data[5], (unsigned)va_bits_extract64(data[9], 4, 4), NES_CHR_BANK, &chr))
		{
			return NES_ERR_SIZE;
		}
		h.prg_ram_size =
			nes2_ram_size(va_bits_extract64(data[10], 4, 4)) + nes2_ram_size(va_bits_extract64(data[10], 0, 4));
		h.chr_ram_size =
			nes2_ram_size(va_bits_extract64(data[11], 0, 4)) + nes2_ram_size(va_bits_extract64(data[11], 4, 4));
	}
	else
	{
		prg = (uint64_t)data[4] * NES_PRG_BANK;
		chr = (uint64_t)data[5] * NES_CHR_BANK;
		h.prg_ram_size = 8192; // iNES 1.0 does not say; every board that has PRG-RAM has at most 8 KiB
		h.chr_ram_size = 8192;
	}
	if (prg == 0 || prg > NES_MAX_ROM_BYTES || chr > NES_MAX_ROM_BYTES)
	{
		return NES_ERR_SIZE;
	}
	if (chr != 0)
	{
		h.chr_ram_size = 0;
	}
	else if (h.chr_ram_size == 0)
	{
		h.chr_ram_size = 8192;
	}

	const uint64_t start = 16u + (h.trainer ? 512u : 0u);
	if (start + prg + chr > len)
	{
		return NES_ERR_TRUNCATED;
	}

	h.mapper = (uint16_t)mapper;
	h.prg_size = (size_t)prg;
	h.chr_size = (size_t)chr;
	h.prg = data + start;
	h.chr = chr != 0 ? data + start + prg : NULL;
	*out = h;
	return NES_OK;
}

const char *
nes_err_str(nes_err_t err)
{
	switch (err)
	{
	case NES_OK:
		return "ok";
	case NES_ERR_NOMEM:
		return "out of memory";
	case NES_ERR_MAGIC:
		return "not an iNES file";
	case NES_ERR_TRUNCATED:
		return "the file is shorter than its header says";
	case NES_ERR_SIZE:
		return "bad PRG/CHR size";
	case NES_ERR_MAPPER:
		return "unsupported mapper";
	case NES_ERR_IO:
		return "could not read the file";
	case NES_ERR_STATE:
		return "not a save state of this game";
	}
	return "unknown error";
}

uint64_t
nes_header_fingerprint(const nes_header_t *h)
{
	const uint64_t prg = va_hash_bytes(h->prg, h->prg_size, 0);
	return h->chr_size != 0 ? va_hash_bytes(h->chr, h->chr_size, prg) : prg;
}
