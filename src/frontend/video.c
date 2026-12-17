// vanes frontend: drawing the picture, the toast and text.
#include "fe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOAST_FRAMES 120
#define PAR_8_7		 (8.0f / 7.0f)

// Scanlines: each source line is brightest in its middle and fades towards its edges, and a faint RGB mask
// dims two of every three output columns per channel.
static const char *const crt_fragment = "#version 330\n"
										"in vec2 fragTexCoord;\n"
										"uniform sampler2D texture0;\n"
										"uniform vec2 srcSize;\n"
										"out vec4 finalColor;\n"
										"void main()\n"
										"{\n"
										"    vec3 c = texture(texture0, fragTexCoord).rgb;\n"
										"    float line = fract(fragTexCoord.y * srcSize.y);\n"
										"    float scan = 0.72 + 0.28 * cos(6.2831853 * (line - 0.5));\n"
										"    int col = int(mod(floor(gl_FragCoord.x), 3.0));\n"
										"    vec3 mask = vec3(0.82);\n"
										"    mask[col] = 1.0;\n"
										"    finalColor = vec4(c * scan * mask * 1.2, 1.0);\n"
										"}\n";

static uint32_t colour_lut[512]; // PPU pixel (palette index and emphasis bits) to 0xRRGGBB
static Shader crt;
static bool have_crt;
static int filter = -1; // the texture filter last set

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
video_init(void)
{
	(void)video_set_palette("");
	crt = LoadShaderFromMemory(NULL, crt_fragment);
	have_crt = IsShaderValid(crt);
	if (have_crt)
	{
		const float size[2] = {NES_SCREEN_W, NES_SCREEN_H};
		SetShaderValue(crt, GetShaderLocation(crt, "srcSize"), size, SHADER_UNIFORM_VEC2);
	}
}

void
video_close(void)
{
	if (have_crt)
	{
		UnloadShader(crt);
		have_crt = false;
	}
}

bool
video_set_palette(const char *path)
{
	for (unsigned i = 0; i < 512; i++)
	{
		colour_lut[i] = nes_ppu_rgb((uint16_t)i);
	}
	if (path[0] == '\0')
	{
		return true;
	}
	nes_bytes_t file = VA_VEC_INIT;
	// 64 colours, or all 512 (the 8 emphasis combinations of 64) as RGB triplets.
	const bool ok = nes_read_file(path, &file) == NES_OK && (file.len == 192 || file.len == 1536);
	if (ok)
	{
		for (unsigned i = 0; i < 512; i++)
		{
			const size_t at = file.len == 1536 ? (size_t)i * 3 : (size_t)(i & 0x3Fu) * 3;
			uint32_t channel[3] = {file.data[at], file.data[at + 1], file.data[at + 2]};
			if (file.len == 192)
			{
				// Same dimming as nes_ppu_rgb: an emphasis bit darkens the other two channels.
				for (unsigned bit = 0; bit < 3; bit++)
				{
					for (unsigned c = 0; (i >> (6 + bit) & 1u) != 0 && c < 3; c++)
					{
						channel[c] = c == bit ? channel[c] : channel[c] * 209u / 256u;
					}
				}
			}
			colour_lut[i] = (channel[0] << 16) | (channel[1] << 8) | channel[2];
		}
	}
	VA_VEC_DESTROY(&file);
	return ok;
}

void
update_picture(const nes_t *nes, uint8_t *rgba, Texture2D tex)
{
	for (size_t i = 0; i < sizeof nes->ppu.fb / sizeof nes->ppu.fb[0]; i++)
	{
		const uint32_t rgb = colour_lut[nes->ppu.fb[i] & 0x1FFu];
		rgba[i * 4 + 0] = (uint8_t)(rgb >> 16);
		rgba[i * 4 + 1] = (uint8_t)(rgb >> 8);
		rgba[i * 4 + 2] = (uint8_t)rgb;
		rgba[i * 4 + 3] = 255;
	}
	UpdateTexture(tex, rgba);
}

void
draw_picture(Texture2D tex, const settings_t *cfg)
{
	const int want = cfg->smooth ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT;
	if (want != filter)
	{
		SetTextureFilter(tex, want);
		filter = want;
	}

	const int cx = cfg->crop_lr ? 8 : 0;
	const int cy = cfg->crop_tb ? 8 : 0;
	const Rectangle src = {(float)cx, (float)cy, (float)(NES_SCREEN_W - 2 * cx), (float)(NES_SCREEN_H - 2 * cy)};
	const float pw = src.width * (cfg->par87 ? PAR_8_7 : 1.0f);
	const float ph = src.height;
	const float win_w = (float)GetScreenWidth();
	const float win_h = (float)GetScreenHeight();

	Rectangle dst = {0, 0, win_w, win_h};
	if (cfg->scale_mode != SCALE_STRETCH)
	{
		float scale = win_w / pw < win_h / ph ? win_w / pw : win_h / ph;
		if (cfg->scale_mode == SCALE_INTEGER && scale >= 1.0f)
		{
			scale = (float)(int)scale;
		}
		dst.width = pw * scale;
		dst.height = ph * scale;
		dst.x = (win_w - dst.width) / 2;
		dst.y = (win_h - dst.height) / 2;
	}

	if (cfg->crt && have_crt)
	{
		BeginShaderMode(crt);
	}
	DrawTexturePro(tex, src, dst, (Vector2){0, 0}, 0, WHITE);
	if (cfg->crt && have_crt)
	{
		EndShaderMode();
	}
}
