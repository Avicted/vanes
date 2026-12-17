// vanes frontend: drawing the picture, the toast and text.
#include "fe.h"

#include <stdio.h>

#define TOAST_FRAMES 120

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
	toast->frames--;
	const int w = MeasureText(toast->text, 20);
	DrawRectangle(8, 8, w + 16, 32, Fade(BLACK, 0.7f));
	DrawText(toast->text, 16, 14, 20, RAYWHITE);
}

void
draw_centered(const char *text, int size, int y, Color color)
{
	DrawText(text, (GetScreenWidth() - MeasureText(text, size)) / 2, y, size, color);
}

void
update_picture(const nes_t *nes, uint8_t *rgba, Texture2D tex)
{
	for (size_t i = 0; i < sizeof nes->ppu.fb / sizeof nes->ppu.fb[0]; i++)
	{
		const uint32_t rgb = nes_ppu_rgb(nes->ppu.fb[i]);
		rgba[i * 4 + 0] = (uint8_t)(rgb >> 16);
		rgba[i * 4 + 1] = (uint8_t)(rgb >> 8);
		rgba[i * 4 + 2] = (uint8_t)rgb;
		rgba[i * 4 + 3] = 255;
	}
	UpdateTexture(tex, rgba);
}

void
draw_picture(Texture2D tex)
{
	const int sx = GetScreenWidth() / NES_SCREEN_W;
	const int sy = GetScreenHeight() / NES_SCREEN_H;
	int scale = sx < sy ? sx : sy;
	if (scale < 1)
	{
		scale = 1;
	}
	const float w = (float)(NES_SCREEN_W * scale);
	const float h = (float)(NES_SCREEN_H * scale);
	const Rectangle src = {0, 0, NES_SCREEN_W, NES_SCREEN_H};
	const Rectangle dst = {((float)GetScreenWidth() - w) / 2, ((float)GetScreenHeight() - h) / 2, w, h};
	DrawTexturePro(tex, src, dst, (Vector2){0, 0}, 0, WHITE);
}
