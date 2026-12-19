// vanes-headless: runs a ROM without a window: print what the cartridge is, run a number of
// instructions or frames, dump the picture, check the CPU against the nestest log, or run a blargg
// test ROM to its verdict.
#include "nes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void
usage(void)
{
	fprintf(stderr, "usage: vanes-headless ROM.nes [--steps N] [--frames N [--ppm out.ppm]] [--blargg] "
					"[--wav out.wav] [--replay FILE] [--rgb out.rgb] [--press FRAME:BUTTONS,...] [--poke "
					"FRAME:ADDR=VAL,...] [--peek ADDR,...] "
					"[--nestest nestest.log] [--stdio]\n");
}

// --press 120:S,125:,300:RA : from frame 120 hold Start, from 125 nothing, from 300 Right and A. The letters
// are A B E (select) S (start) U D L R.
#define MAX_PRESSES 256

typedef struct press_s
{
	long frame;
	uint8_t buttons;
} press_t;

// --poke 100:0x6c=5,200:0x70=1 writes CPU memory at the start of a frame; --peek 0x6c,0x70 prints CPU memory
// after the run. Both take hexadecimal addresses and values. They exist for scripted game tests.
#define MAX_POKES 64

typedef struct poke_s
{
	long frame;
	uint16_t addr;
	uint8_t value;
} poke_t;

static size_t
parse_pokes(const char *spec, poke_t *out)
{
	size_t n = 0;
	while (*spec != '\0' && n < MAX_POKES)
	{
		char *end = NULL;
		const long frame = strtol(spec, &end, 10);
		if (end == spec || *end != ':')
		{
			return (size_t)-1;
		}
		spec = end + 1;
		const unsigned long addr = strtoul(spec, &end, 16);
		if (end == spec || *end != '=')
		{
			return (size_t)-1;
		}
		spec = end + 1;
		const unsigned long value = strtoul(spec, &end, 16);
		if (end == spec || addr > 0xFFFF || value > 0xFF)
		{
			return (size_t)-1;
		}
		out[n++] = (poke_t){frame, (uint16_t)addr, (uint8_t)value};
		spec = end;
		if (*spec == ',')
		{
			spec++;
		}
	}
	return *spec == '\0' ? n : (size_t)-1;
}

static size_t
parse_presses(const char *spec, press_t *out)
{
	size_t n = 0;
	while (*spec != '\0' && n < MAX_PRESSES)
	{
		char *end = NULL;
		const long frame = strtol(spec, &end, 10);
		if (end == spec || *end != ':')
		{
			return (size_t)-1;
		}
		uint8_t buttons = 0;
		for (spec = end + 1; *spec != '\0' && *spec != ','; spec++)
		{
			const char *letters = "ABESUDLR";
			const char *at = strchr(letters, *spec);
			if (at == NULL)
			{
				return (size_t)-1;
			}
			buttons |= (uint8_t)(1u << (at - letters));
		}
		out[n++] = (press_t){frame, buttons};
		if (*spec == ',')
		{
			spec++;
		}
	}
	return *spec == '\0' ? n : (size_t)-1;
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

// Writes the framebuffer as raw RGB24 pixels, 256x240.
static void
write_rgb(const nes_ppu_t *ppu, FILE *f)
{
	for (size_t i = 0; i < sizeof ppu->fb / sizeof ppu->fb[0]; i++)
	{
		const uint32_t rgb = nes_ppu_rgb(ppu->fb[i]);
		const uint8_t px[3] = {(uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb};
		(void)fwrite(px, 1, sizeof px, f);
	}
}

// Writes the framebuffer as a binary PPM.
static bool
write_ppm(const nes_ppu_t *ppu, const char *path)
{
	FILE *f = fopen(path, "wb");
	if (f == NULL)
	{
		return false;
	}
	(void)fprintf(f, "P6\n%d %d\n255\n", NES_SCREEN_W, NES_SCREEN_H);
	write_rgb(ppu, f);
	return fclose(f) == 0;
}

// A 16-bit mono WAV file written a frame at a time: the header is patched when it is closed.
typedef struct wav_s
{
	FILE *f;
	uint32_t bytes;
} wav_t;

static void
put32(uint8_t *p, uint32_t v)
{
	for (unsigned i = 0; i < 4; i++)
	{
		p[i] = (uint8_t)(v >> (8 * i));
	}
}

static void
wav_header(wav_t *w)
{
	uint8_t h[44] = {0};
	memcpy(h, "RIFFsizeWAVEfmt ", 16);
	h[16] = 16; // PCM format chunk size
	h[20] = 1;	// PCM
	h[22] = 1;	// mono
	h[32] = 2;	// bytes per frame
	h[34] = 16; // bits per sample
	memcpy(h + 36, "data", 4);
	put32(h + 4, 36 + w->bytes);
	put32(h + 24, NES_SAMPLE_RATE);
	put32(h + 28, NES_SAMPLE_RATE * 2);
	put32(h + 40, w->bytes);
	(void)fwrite(h, 1, sizeof h, w->f);
}

static bool
wav_open(wav_t *w, const char *path)
{
	w->bytes = 0;
	w->f = fopen(path, "wb");
	if (w->f != NULL)
	{
		wav_header(w);
	}
	return w->f != NULL;
}

// Moves what the APU has mixed so far into the file.
static void
wav_drain(wav_t *w, nes_apu_t *apu)
{
	int16_t buf[1024];
	size_t n = 0;
	while ((n = nes_apu_drain(apu, buf, 1024)) > 0)
	{
		for (size_t i = 0; i < n; i++)
		{
			const uint8_t le[2] = {(uint8_t)(uint16_t)buf[i], (uint8_t)((uint16_t)buf[i] >> 8)};
			(void)fwrite(le, 1, 2, w->f);
		}
		w->bytes += (uint32_t)(n * 2);
	}
}

static bool
wav_close(wav_t *w)
{
	(void)fseek(w->f, 0, SEEK_SET);
	wav_header(w);
	return fclose(w->f) == 0;
}

// Blargg's text console writes ASCII tile numbers into nametable 0: copy the 32x30 screen out as text, one
// row per line (rows are trimmed, blank tiles become spaces).
static void
screen_text(const nes_t *nes, char out[30][33])
{
	for (unsigned row = 0; row < 30; row++)
	{
		for (unsigned col = 0; col < 32; col++)
		{
			const uint8_t tile = nes->ppu.vram[row * 32 + col];
			out[row][col] = (tile >= 0x20 && tile < 0x7F) ? (char)tile : ' ';
		}
		out[row][32] = '\0';
		for (int i = 31; i >= 0 && out[row][i] == ' '; i--)
		{
			out[row][i] = '\0';
		}
	}
}

static bool
screen_has(char text[30][33], const char *word)
{
	for (unsigned row = 0; row < 30; row++)
	{
		if (strstr(text[row], word) != NULL)
		{
			return true;
		}
	}
	return false;
}

// For ROMs that only print on the screen: run to the end, then read the verdict off the text.
static int
screen_verdict(nes_t *nes)
{
	char text[30][33];
	screen_text(nes, text);
	int last = -1;
	for (int row = 0; row < 30; row++)
	{
		if (text[row][0] != '\0')
		{
			last = row;
		}
	}
	for (int row = 0; row <= last; row++)
	{
		printf("| %s\n", text[row]);
	}
	// The 2005 ROMs print only a code: $01 is a pass, any other $xx the number of the failed check.
	if (screen_has(text, "Passed") || (last == 0 && strcmp(text[0], "$01") == 0))
	{
		return 0;
	}
	if (screen_has(text, "Failed") || screen_has(text, "Error") || (last == 0 && text[0][0] == '$'))
	{
		return 1;
	}
	return 3;
}

// Blargg's newer test ROMs report through PRG-RAM: $6001-$6003 hold DE B0 61 once the protocol is
// live, $6000 is $80 while the test runs and the result code after it, and $6004 is a text message.
static int
run_blargg(nes_t *nes, long max_frames)
{
	bool started = false;
	for (long frame = 0; frame < max_frames; frame++)
	{
		nes_run_frame(nes);
		const bool live =
			nes_read(nes, 0x6001) == 0xDE && nes_read(nes, 0x6002) == 0xB0 && nes_read(nes, 0x6003) == 0x61;
		const unsigned code = nes_read(nes, 0x6000);
		if (live && code == 0x80)
		{
			started = true;
		}
		else if (live && code != 0x80 && (started || code != 0))
		{
			printf("blargg: result %02X after %ld frames\n", code, frame + 1);
			for (uint16_t a = 0x6004; a < 0x7000 && nes_read(nes, a) != 0; a++)
			{
				putchar(nes_read(nes, a));
			}
			putchar('\n');
			return code == 0 ? 0 : 1;
		}
	}
	fprintf(stderr, "blargg: no $6000 verdict after %ld frames, reading the screen\n", max_frames);
	return screen_verdict(nes);
}

// --stdio: a closed loop for bots. One command per line on stdin, one answer line on stdout:
//   pad HH        hold the buttons HH (bit 0 A, 1 B, 2 Select, 3 Start, 4 Up, 5 Down, 6 Left, 7 Right)
//   run N         run N frames
//   peek AAAA N   N bytes of CPU memory from address AAAA, as hex
//   quit
static int
run_stdio(nes_t *nes)
{
	char line[256];
	fflush(stdout); // the cartridge line printed before this
	while (fgets(line, sizeof line, stdin) != NULL)
	{
		unsigned a = 0;
		unsigned n = 0;
		if (sscanf(line, "pad %x", &a) == 1)
		{
			nes->pad[0] = (uint8_t)a;
			puts("ok");
		}
		else if (sscanf(line, "run %u", &n) == 1)
		{
			for (unsigned i = 0; i < n; i++)
			{
				nes_run_frame(nes);
			}
			puts("ok");
		}
		else if (sscanf(line, "peek %x %u", &a, &n) == 2)
		{
			for (unsigned i = 0; i < n; i++)
			{
				printf("%02X", nes_read(nes, (uint16_t)(a + i)));
			}
			putchar('\n');
		}
		else if (strncmp(line, "quit", 4) == 0)
		{
			break;
		}
		else
		{
			puts("error");
		}
		fflush(stdout);
	}
	return 0;
}

int
main(int argc, char **argv)
{
	const char *rom_path = NULL;
	const char *nestest_log = NULL;
	const char *ppm_path = NULL;
	const char *wav_path = NULL;
	const char *replay_path = NULL;
	const char *rgb_path = NULL;
	long steps = 0;
	long frames = 0;
	bool blargg = false;
	bool stdio = false;
	press_t presses[MAX_PRESSES];
	size_t press_count = 0;
	poke_t pokes[MAX_POKES];
	size_t poke_count = 0;
	const char *peek = NULL;
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--steps") == 0 && i + 1 < argc)
		{
			steps = strtol(argv[++i], NULL, 10);
		}
		else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
		{
			frames = strtol(argv[++i], NULL, 10);
		}
		else if (strcmp(argv[i], "--ppm") == 0 && i + 1 < argc)
		{
			ppm_path = argv[++i];
		}
		else if (strcmp(argv[i], "--wav") == 0 && i + 1 < argc)
		{
			wav_path = argv[++i];
		}
		else if (strcmp(argv[i], "--replay") == 0 && i + 1 < argc)
		{
			replay_path = argv[++i];
		}
		else if (strcmp(argv[i], "--rgb") == 0 && i + 1 < argc)
		{
			rgb_path = argv[++i];
		}
		else if (strcmp(argv[i], "--press") == 0 && i + 1 < argc)
		{
			press_count = parse_presses(argv[++i], presses);
			if (press_count == (size_t)-1)
			{
				fprintf(stderr, "bad --press (expected FRAME:BUTTONS,...)\n");
				return 2;
			}
		}
		else if (strcmp(argv[i], "--poke") == 0 && i + 1 < argc)
		{
			poke_count = parse_pokes(argv[++i], pokes);
			if (poke_count == (size_t)-1)
			{
				fprintf(stderr, "bad --poke (expected FRAME:ADDR=VAL,... in hex)\n");
				return 2;
			}
		}
		else if (strcmp(argv[i], "--peek") == 0 && i + 1 < argc)
		{
			peek = argv[++i];
		}
		else if (strcmp(argv[i], "--stdio") == 0)
		{
			stdio = true;
		}
		else if (strcmp(argv[i], "--blargg") == 0)
		{
			blargg = true;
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

	char save_path[1024];
	const bool have_save = nes_save_path(rom_path, save_path, sizeof save_path);
	if (have_save && nes_load_save(nes, save_path) != NES_OK)
	{
		fprintf(stderr, "%s: ignoring a save file of the wrong size\n", save_path);
	}

	int status = 0;
	if (nestest_log != NULL)
	{
		status = run_nestest(nes, nestest_log);
	}
	else if (stdio)
	{
		status = run_stdio(nes);
	}
	else if (blargg)
	{
		status = run_blargg(nes, frames > 0 ? frames : 3000);
	}
	else if (frames > 0)
	{
		wav_t wav = {NULL, 0};
		if (wav_path != NULL && !wav_open(&wav, wav_path))
		{
			fprintf(stderr, "cannot write %s\n", wav_path);
			nes_destroy(nes);
			return 1;
		}
		FILE *replay = replay_path != NULL ? fopen(replay_path, "rb") : NULL;
		FILE *rgb = rgb_path != NULL ? fopen(rgb_path, "wb") : NULL;
		if ((replay_path != NULL && replay == NULL) || (rgb_path != NULL && rgb == NULL))
		{
			perror(replay_path != NULL && replay == NULL ? replay_path : rgb_path);
			if (replay != NULL)
			{
				fclose(replay);
			}
			if (rgb != NULL)
			{
				fclose(rgb);
			}
			if (wav.f != NULL)
			{
				(void)wav_close(&wav);
			}
			nes_destroy(nes);
			return 1;
		}
		size_t next_press = 0;
		for (long i = 0; i < frames; i++)
		{
			while (next_press < press_count && presses[next_press].frame <= i)
			{
				nes->pad[0] = presses[next_press++].buttons;
			}
			if (replay != NULL)
			{
				const int b = fgetc(replay); // one byte of buttons per frame, nothing after the end
				nes->pad[0] = b == EOF ? 0 : (uint8_t)b;
			}
			for (size_t k = 0; k < poke_count; k++)
			{
				if (pokes[k].frame == i)
				{
					nes_write(nes, pokes[k].addr, pokes[k].value);
				}
			}
			nes_run_frame(nes);
			if (rgb != NULL)
			{
				write_rgb(&nes->ppu, rgb);
			}
			if (wav.f != NULL)
			{
				wav_drain(&wav, &nes->apu);
			}
		}
		if (replay != NULL)
		{
			fclose(replay);
		}
		if (rgb != NULL && fclose(rgb) != 0)
		{
			fprintf(stderr, "cannot write %s\n", rgb_path);
			status = 1;
		}
		if (wav.f != NULL && !wav_close(&wav))
		{
			fprintf(stderr, "cannot write %s\n", wav_path);
			status = 1;
		}
		// A fingerprint of the last picture: a cheap way to notice that rendering changed.
		printf("after %ld frames: picture %016llX\n", frames,
			   (unsigned long long)va_hash_fnv1a64(nes->ppu.fb, sizeof nes->ppu.fb));
		print_regs(stdout, nes);
		for (const char *p = peek; p != NULL && *p != '\0';)
		{
			char *end = NULL;
			const unsigned long addr = strtoul(p, &end, 16);
			if (end == p || addr > 0xFFFF)
			{
				break;
			}
			printf("peek %04lX = %02X\n", addr, nes_read(nes, (uint16_t)addr));
			p = (*end == ',') ? end + 1 : end;
		}
		if (ppm_path != NULL && !write_ppm(&nes->ppu, ppm_path))
		{
			fprintf(stderr, "cannot write %s\n", ppm_path);
			status = 1;
		}
	}
	else
	{
		for (long i = 0; i < steps; i++)
		{
			nes_step(nes);
		}
		print_regs(stdout, nes);
	}
	if (have_save && frames > 0 && nes_write_save(nes, save_path) != NES_OK)
	{
		fprintf(stderr, "cannot write %s\n", save_path);
		status = 1;
	}
	nes_destroy(nes);
	return status;
}
