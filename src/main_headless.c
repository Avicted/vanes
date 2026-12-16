// vanes-headless: runs a ROM without a window. For now: print what the cartridge is, run a number of
// instructions, and check the CPU against the nestest log.
#include "nes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void
usage(void)
{
	fprintf(stderr, "usage: vanes-headless ROM.nes [--steps N] [--nestest nestest.log]\n");
}

static void
print_regs(FILE *out, const nes_t *nes)
{
	const nes_cpu_t *c = &nes->cpu;
	fprintf(out, "PC:%04X A:%02X X:%02X Y:%02X P:%02X SP:%02X CYC:%llu\n", c->pc, c->a, c->x, c->y, c->p, c->sp,
			(unsigned long long)c->cycles);
}

// Reads the two hex digits that follow `tag` in a nestest log line.
static bool
log_hex(va_str_t line, const char *tag, unsigned *out)
{
	const va_str_t key = va_str_from(tag);
	const long at = va_str_index_of(line, key);
	if (at < 0)
	{
		return false;
	}
	long value = 0;
	if (!va_str_parse_long(va_str_substr(line, (size_t)at + key.len, 2), 16, &value))
	{
		return false;
	}
	*out = (unsigned)value;
	return true;
}

// Runs the nestest ROM in its automation mode ($C000, no PPU needed) and compares the registers and
// the cycle count before every instruction with the reference log.
static int
run_nestest(nes_t *nes, const char *log_path)
{
	nes_bytes_t log = VA_VEC_INIT;
	if (nes_read_file(log_path, &log) != NES_OK)
	{
		fprintf(stderr, "cannot read %s\n", log_path);
		return 2;
	}
	nes->cpu.pc = 0xC000;
	nes->cpu.cycles = 7;

	va_str_t rest = va_str_from_n((const char *)log.data, log.len);
	va_str_t line;
	size_t number = 0;
	int status = 0;
	while (status == 0 && va_str_split_next(&rest, '\n', &line))
	{
		line = va_str_trim(line);
		if (line.len == 0)
		{
			continue;
		}
		number++;
		unsigned pc = 0;
		unsigned a = 0;
		unsigned x = 0;
		unsigned y = 0;
		unsigned p = 0;
		unsigned sp = 0;
		long pc_long = 0;
		long cyc = 0;
		const long cyc_at = va_str_index_of(line, va_str_from("CYC:"));
		if (!va_str_parse_long(va_str_substr(line, 0, 4), 16, &pc_long) || !log_hex(line, "A:", &a) ||
			!log_hex(line, "X:", &x) || !log_hex(line, "Y:", &y) || !log_hex(line, "P:", &p) ||
			!log_hex(line, "SP:", &sp) || cyc_at < 0 ||
			!va_str_parse_long(va_str_slice(line, (size_t)cyc_at + 4, line.len), 10, &cyc))
		{
			fprintf(stderr, "%s:%zu: cannot parse the log line\n", log_path, number);
			status = 2;
			break;
		}
		pc = (unsigned)pc_long;
		const nes_cpu_t *c = &nes->cpu;
		if (c->pc != pc || c->a != a || c->x != x || c->y != y || c->p != p || c->sp != sp ||
			c->cycles != (uint64_t)cyc)
		{
			fprintf(stderr,
					"nestest: line %zu differs\n  want PC:%04X A:%02X X:%02X Y:%02X P:%02X SP:%02X CYC:%ld\n  got  ",
					number, pc, a, x, y, p, sp, cyc);
			print_regs(stderr, nes);
			status = 1;
			break;
		}
		nes_step(nes);
	}
	VA_VEC_DESTROY(&log);
	if (status == 0)
	{
		// The ROM stores its verdict in $02 (official opcodes) and $03 (undocumented ones): 0 is a pass.
		const unsigned official = nes_read(nes, 0x0002);
		const unsigned unofficial = nes_read(nes, 0x0003);
		printf("nestest: %zu instructions match; result bytes $02=%02X $03=%02X\n", number, official, unofficial);
		status = (official == 0 && unofficial == 0) ? 0 : 1;
	}
	return status;
}

int
main(int argc, char **argv)
{
	const char *rom_path = NULL;
	const char *nestest_log = NULL;
	long steps = 0;
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--steps") == 0 && i + 1 < argc)
		{
			steps = strtol(argv[++i], NULL, 10);
		}
		else if (strcmp(argv[i], "--nestest") == 0 && i + 1 < argc)
		{
			nestest_log = argv[++i];
		}
		else if (rom_path == NULL && argv[i][0] != '-')
		{
			rom_path = argv[i];
		}
		else
		{
			usage();
			return 2;
		}
	}
	if (rom_path == NULL)
	{
		usage();
		return 2;
	}

	nes_bytes_t file = VA_VEC_INIT;
	nes_err_t err = nes_read_file(rom_path, &file);
	nes_t *nes = NULL;
	if (err == NES_OK)
	{
		err = nes_create(&nes, file.data, file.len);
	}
	VA_VEC_DESTROY(&file);
	if (err != NES_OK)
	{
		fprintf(stderr, "%s: %s\n", rom_path, nes_err_str(err));
		return 1;
	}

	const nes_header_t *h = &nes->cart.header;
	printf("%s: mapper %u (%s), PRG %zu KiB, CHR %zu KiB%s, %s, fingerprint %016llX\n", rom_path, h->mapper,
		   nes->cart.ops->name, h->prg_size / 1024, h->chr_size / 1024, h->chr_size == 0 ? " (RAM)" : "",
		   h->battery ? "battery" : "no battery", (unsigned long long)nes->fingerprint);

	int status = 0;
	if (nestest_log != NULL)
	{
		status = run_nestest(nes, nestest_log);
	}
	else
	{
		for (long i = 0; i < steps; i++)
		{
			nes_step(nes);
		}
		print_regs(stdout, nes);
	}
	nes_destroy(nes);
	return status;
}
