// vanes frontend: the boot intro. The logo is drawn pixel by pixel at the NES's own 256x240, so it goes through
// the same scaling and CRT shader as a game, and a chime is synthesised in code (no asset files).
//
//   frames    what happens
//    0 -  20  the screen warms up: a bright line opens from the middle
//   24 -  60  the logo falls in from the top
//   60 -  72  it lands with a flash and two small hops, the chord sounds
//   76 - 100  a shine sweeps across the letters
//  100 - 124  the subtitle steps up in brightness
//  172 - 200  everything steps down to black
#include "fe.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define LAND_FRAME	  60
#define SHINE_FRAME	  76
#define SUB_FRAME	  100
#define FADE_FRAME	  172
#define LOGO_SCALE	  6
#define LOGO_GAP	  6
#define LOGO_LETTERS  5
#define LOGO_W		  (LOGO_LETTERS * 5 * LOGO_SCALE + (LOGO_LETTERS - 1) * LOGO_GAP)
#define LOGO_H		  (7 * LOGO_SCALE)
#define LOGO_X		  ((NES_SCREEN_W - LOGO_W) / 2)
#define LOGO_Y		  84
#define SUB_SCALE	  2
#define SUB_GAP		  2
#define SUB_Y		  (LOGO_Y + LOGO_H + 22)
#define CHIME_SAMPLES (2 * NES_SAMPLE_RATE)
#define FRAME_SAMPLES 799 // samples per frame at 60.1 Hz

// The letters of "VANES" and "NES EMULATOR" as 5x7 bitmaps, one row per byte, leftmost pixel in bit 4.
static const struct
{
	char c;
	uint8_t row[7];
} font[] = {
	{'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
	{'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}}, {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
	{'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}}, {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
	{'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}}, {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
	{'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}}, {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
	{'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
};

static const char logo_text[] = "VANES";
static const char sub_text[] = "NES EMULATOR";

// NES palette entries for the logo's seven pixel rows, light at the top.
static const uint16_t logo_rows[7] = {0x31, 0x21, 0x21, 0x11, 0x11, 0x12, 0x02};

// Whether pixel (x, y) of `text`, set in 5x7 letters scaled by `scale` with `gap` pixels between them, is lit.
static bool
text_pixel(const char *text, int count, int scale, int gap, int x, int y)
{
	const int cell = 5 * scale + gap;
	if (x < 0 || y < 0 || y >= 7 * scale || x >= count * cell - gap || x % cell >= 5 * scale)
	{
		return false;
	}
	const char c = text[x / cell];
	for (size_t i = 0; i < sizeof font / sizeof font[0]; i++)
	{
		if (font[i].c == c)
		{
			return (font[i].row[y / scale] >> (4 - x % cell / scale) & 1) != 0;
		}
	}
	return false;
}

static void
put(uint8_t *rgba, int x, int y, uint32_t rgb, int level)
{
	if (x < 0 || y < 0 || x >= NES_SCREEN_W || y >= NES_SCREEN_H)
	{
		return;
	}
	uint8_t *p = rgba + ((size_t)y * NES_SCREEN_W + (size_t)x) * 4;
	p[0] = (uint8_t)((rgb >> 16 & 0xFFu) * (unsigned)level / 4u);
	p[1] = (uint8_t)((rgb >> 8 & 0xFFu) * (unsigned)level / 4u);
	p[2] = (uint8_t)((rgb & 0xFFu) * (unsigned)level / 4u);
	p[3] = 255;
}

// How far down the logo has fallen on this frame, and the hops after it: its top row on the screen.
static int
logo_top(int frame)
{
	const int start = 24;
	if (frame < start)
	{
		return -LOGO_H - 8;
	}
	if (frame < LAND_FRAME)
	{
		const float u = (float)(frame - start) / (float)(LAND_FRAME - start);
		return (int)((float)(-LOGO_H - 8) + u * u * (float)(LOGO_Y + LOGO_H + 8));
	}
	const int since = frame - LAND_FRAME;
	if (since < 8)
	{
		return LOGO_Y - (int)(9.0f * sinf((float)since * 3.14159265f / 8.0f));
	}
	if (since < 12)
	{
		return LOGO_Y - (int)(3.0f * sinf((float)(since - 8) * 3.14159265f / 4.0f));
	}
	return LOGO_Y;
}

// 0..4: how bright the whole picture is, in the coarse steps of an NES fade.
static int
fade_level(int frame)
{
	if (frame < FADE_FRAME)
	{
		return 4;
	}
	return clamp_int_to(4 - (frame - FADE_FRAME) * 5 / (INTRO_FRAMES - FADE_FRAME), 0, 4);
}

static void
draw_warmup(uint8_t *rgba, int frame)
{
	const int half = clamp_int_to(frame * 128 / 10, 0, 128);
	const int thick = frame < 10 ? 1 : clamp_int_to(2 - (frame - 10) / 4, 0, 2);
	for (int t = 0; t < thick; t++)
	{
		for (int x = 128 - half; x < 128 + half; x++)
		{
			put(rgba, x, NES_SCREEN_H / 2 - 1 + t, 0xC8D4FF, 4);
		}
	}
}

static void
draw_logo(uint8_t *rgba, int frame, int level)
{
	const int top = logo_top(frame);
	const bool flash = frame >= LAND_FRAME && frame < LAND_FRAME + 3;
	const int shine = frame >= SHINE_FRAME ? (frame - SHINE_FRAME) * 21 - 30 : -1000;
	const int shadow = LOGO_SCALE / 2;
	for (int y = top; y < top + LOGO_H + shadow; y++)
	{
		for (int x = LOGO_X; x < LOGO_X + LOGO_W + shadow; x++)
		{
			const int lx = x - LOGO_X;
			const int ly = y - top;
			if (text_pixel(logo_text, LOGO_LETTERS, LOGO_SCALE, LOGO_GAP, lx, ly))
			{
				uint32_t rgb = nes_ppu_rgb(logo_rows[ly / LOGO_SCALE]);
				if (flash || abs(x + y - shine) < 7)
				{
					rgb = 0xFFFFFF;
				}
				put(rgba, x, y, rgb, level);
			}
			else if (text_pixel(logo_text, LOGO_LETTERS, LOGO_SCALE, LOGO_GAP, lx - shadow, ly - shadow))
			{
				put(rgba, x, y, nes_ppu_rgb(0x01), level);
			}
		}
	}
}

static void
draw_subtitle(uint8_t *rgba, int frame, int level)
{
	const int count = (int)sizeof sub_text - 1;
	const int w = count * (5 * SUB_SCALE + SUB_GAP) - SUB_GAP;
	const int x0 = (NES_SCREEN_W - w) / 2;
	const int steps = clamp_int_to((frame - SUB_FRAME) * 5 / 24, 0, 4);
	const int shown = steps < level ? steps : level;
	for (int y = 0; y < 7 * SUB_SCALE; y++)
	{
		for (int x = 0; x < w; x++)
		{
			if (text_pixel(sub_text, count, SUB_SCALE, SUB_GAP, x, y))
			{
				put(rgba, x0 + x, SUB_Y + y, nes_ppu_rgb(0x10), shown);
			}
		}
	}
	// A thin rule under it that grows from the middle.
	const int rule = clamp_int_to((frame - SUB_FRAME) * w / 24, 0, w);
	for (int x = x0 + (w - rule) / 2; x < x0 + (w + rule) / 2; x++)
	{
		put(rgba, x, SUB_Y + 7 * SUB_SCALE + 6, nes_ppu_rgb(0x11), level);
	}
}

// ---- the chime ------------------------------------------------------------------------------------------------

static int16_t chime[CHIME_SAMPLES];
static bool chime_ready;

typedef enum
{
	WAVE_PULSE,
	WAVE_PULSE_WIDE,
	WAVE_TRIANGLE
} wave_t;

static void
add_note(double start_s, double len_s, double hz, wave_t wave, double volume)
{
	const size_t first = (size_t)(start_s * NES_SAMPLE_RATE);
	const size_t n = (size_t)(len_s * NES_SAMPLE_RATE);
	for (size_t i = 0; i < n && first + i < CHIME_SAMPLES; i++)
	{
		const double phase = fmod((double)i * hz / NES_SAMPLE_RATE, 1.0);
		double v;
		if (wave == WAVE_TRIANGLE)
		{
			v = phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase;
		}
		else
		{
			v = phase < (wave == WAVE_PULSE ? 0.25 : 0.5) ? 1.0 : -1.0;
		}
		const double left = 1.0 - (double)i / (double)n;
		const double attack = i < 96 ? (double)i / 96.0 : 1.0;
		const int sum = chime[first + i] + (int)(v * left * left * attack * volume * 12000.0);
		chime[first + i] = (int16_t)clamp_int_to(sum, -32768, 32767);
	}
}

// The notes sound about 0.1 s before the picture they belong to: the sound card's buffer delays them by that much.
static void
make_chime(void)
{
	memset(chime, 0, sizeof chime);
	add_note(0.00, 0.10, 110.0, WAVE_PULSE_WIDE, 0.7); // the power-on thump
	static const double arp[4] = {523.25, 659.25, 783.99, 1046.50};
	for (int i = 0; i < 4; i++)
	{
		add_note(0.25 + 0.15 * i, 0.14, arp[i], WAVE_PULSE, 0.6);
	}
	add_note(0.90, 1.00, 523.25, WAVE_PULSE_WIDE, 0.4);
	add_note(0.90, 1.00, 659.25, WAVE_PULSE_WIDE, 0.4);
	add_note(0.90, 1.00, 783.99, WAVE_PULSE_WIDE, 0.4);
	add_note(0.90, 1.00, 1046.50, WAVE_PULSE, 0.4);
	add_note(0.90, 1.00, 130.81, WAVE_TRIANGLE, 1.0);
	chime_ready = true;
}

bool
intro_step(intro_t *intro, uint8_t *rgba)
{
	const int frame = intro->frame;
	if (frame >= INTRO_FRAMES)
	{
		return false;
	}
	if (!chime_ready)
	{
		make_chime();
	}
	const size_t from = (size_t)frame * FRAME_SAMPLES;
	if (from < CHIME_SAMPLES)
	{
		const size_t to = from + FRAME_SAMPLES < CHIME_SAMPLES ? from + FRAME_SAMPLES : CHIME_SAMPLES;
		audio_play(chime + from, to - from);
	}

	memset(rgba, 0, (size_t)NES_SCREEN_W * NES_SCREEN_H * 4);
	const int level = fade_level(frame);
	if (frame < 20)
	{
		draw_warmup(rgba, frame);
	}
	if (frame >= 24)
	{
		draw_logo(rgba, frame, level);
	}
	if (frame >= SUB_FRAME)
	{
		draw_subtitle(rgba, frame, level);
	}
	intro->frame++;
	return true;
}
