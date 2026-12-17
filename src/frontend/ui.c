// vanes frontend: the UI font (Inter, built into the binary), text and panels, and the toast.
#include "fe.h"

#include "inter_fonts.h"

#include <math.h>
#include <stdio.h>

#define TOAST_FRAMES 120
#define FONT_SLOTS	 16

// ---- the UI font ----------------------------------------------------------------------------------------------

// Basic Latin, Latin-1 and a few marks: enough for file names in most Western languages.
static int
glyph_set(int *out)
{
	int n = 0;
	for (int c = 32; c < 127; c++)
	{
		out[n++] = c;
	}
	for (int c = 160; c < 256; c++)
	{
		out[n++] = c;
	}
	static const int extra[] = {0x2026, 0x2013, 0x2014, 0x2018, 0x2019, 0x201C,
								0x201D, 0x2022, 0x2190, 0x2191, 0x2192, 0x2193};
	for (size_t i = 0; i < sizeof extra / sizeof extra[0]; i++)
	{
		out[n++] = extra[i];
	}
	return n;
}

static struct
{
	Font font;
	int px;
	bool bold;
	unsigned used; // when it was last asked for; the oldest goes first
} fonts[FONT_SLOTS];
static unsigned font_clock;

static const Font *
ui_font(int px, bool bold)
{
	int free_slot = -1;
	int oldest = 0;
	font_clock++;
	for (int i = 0; i < FONT_SLOTS; i++)
	{
		if (fonts[i].font.texture.id != 0 && fonts[i].px == px && fonts[i].bold == bold)
		{
			fonts[i].used = font_clock;
			return &fonts[i].font;
		}
		if (fonts[i].font.texture.id == 0)
		{
			free_slot = i;
		}
		else if (fonts[i].used < fonts[oldest].used)
		{
			oldest = i;
		}
	}
	const int slot = free_slot >= 0 ? free_slot : oldest;
	if (free_slot < 0)
	{
		UnloadFont(fonts[slot].font);
		fonts[slot].font = (Font){0};
	}
	int codepoints[256];
	const int count = glyph_set(codepoints);
	const unsigned char *data = bold ? Inter_SemiBold_ttf : Inter_Medium_ttf;
	const int len = (int)(bold ? Inter_SemiBold_ttf_len : Inter_Medium_ttf_len);
	Font font = LoadFontFromMemory(".ttf", data, len, px, codepoints, count);
	if (font.texture.id == 0)
	{
		static Font fallback;
		fallback = GetFontDefault();
		return &fallback;
	}
	SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
	fonts[slot].font = font;
	fonts[slot].px = px;
	fonts[slot].bold = bold;
	fonts[slot].used = font_clock;
	return &fonts[slot].font;
}

int
ui_px(void)
{
	const int px = GetScreenHeight() / 30;
	return clamp_int_to(px, 14, 44);
}

void
ui_text(const char *text, int x, int y, int px, Color color, bool bold)
{
	DrawTextEx(*ui_font(px, bold), text, (Vector2){(float)x, (float)y}, (float)px, 0, color);
}

int
ui_measure(const char *text, int px, bool bold)
{
	return (int)ceilf(MeasureTextEx(*ui_font(px, bold), text, (float)px, 0).x);
}

void
ui_panel(int x, int y, int w, int h, Color color)
{
	DrawRectangleRounded((Rectangle){(float)x, (float)y, (float)w, (float)h}, 0.3f, 12, color);
}

// ---- toast and text -------------------------------------------------------------------------------------------

void
toast_show(toast_t *toast, const char *text)
{
	snprintf(toast->text, sizeof toast->text, "%s", text);
	toast->frames = TOAST_FRAMES;
}

void
draw_toast(toast_t *toast)
{
	if (toast->frames <= 0)
	{
		return;
	}
	// Fades out over the last quarter second.
	const float fade = toast->frames > 15 ? 1.0f : (float)toast->frames / 15.0f;
	toast->frames--;
	const int px = ui_px();
	const int pad = px / 2;
	const int w = ui_measure(toast->text, px, false);
	const int margin = px / 2;
	ui_panel(margin, margin, w + 2 * pad, px + pad + px / 4, Fade(UI_PANEL, fade));
	ui_text(toast->text, margin + pad, margin + pad / 2 + px / 8, px, Fade(UI_TEXT, fade), false);
}

void
draw_centered(const char *text, int size, int y, Color color, bool bold)
{
	ui_text(text, (GetScreenWidth() - ui_measure(text, size, bold)) / 2, y, size, color, bold);
}

void
ui_close(void)
{
	for (int i = 0; i < FONT_SLOTS; i++)
	{
		if (fonts[i].font.texture.id != 0)
		{
			UnloadFont(fonts[i].font);
			fonts[i].font = (Font){0};
		}
	}
}
