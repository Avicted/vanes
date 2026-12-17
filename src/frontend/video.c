// vanes frontend: drawing the picture (with the CRT shader), the toast and the UI text.
#include "fe.h"

#include "inter_fonts.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOAST_FRAMES 120
#define PAR_8_7		 (8.0f / 7.0f)
#define FONT_SLOTS	 16

// ---- the CRT shader -------------------------------------------------------------------------------------------
//
// Two small passes blur the picture at its own resolution into a "glow" texture (the light that scatters in the
// glass). Then one pass draws the screen: curved glass, a sharp-but-soft horizontal filter, one Gaussian beam
// per scanline whose width grows with the brightness, an aperture-grille mask, the glow, a vignette, and rounded
// corners. Beams and glow are added in linear light.

static const char *const blur_fragment = "#version 330\n"
										 "in vec2 fragTexCoord;\n"
										 "uniform sampler2D texture0;\n"
										 "uniform vec2 dir;\n"
										 "out vec4 finalColor;\n"
										 "void main()\n"
										 "{\n"
										 "    ivec2 size = textureSize(texture0, 0);\n"
										 "    ivec2 at = ivec2(fragTexCoord * vec2(size));\n"
										 "    vec3 sum = vec3(0.0);\n"
										 "    float total = 0.0;\n"
										 "    for (int k = -6; k <= 6; k++)\n"
										 "    {\n"
										 "        float w = exp(-float(k * k) / (2.0 * 2.2 * 2.2));\n"
										 "        ivec2 p = clamp(at + ivec2(dir) * k, ivec2(0), size - 1);\n"
										 "        sum += texelFetch(texture0, p, 0).rgb * w;\n"
										 "        total += w;\n"
										 "    }\n"
										 "    finalColor = vec4(sum / total, 1.0);\n"
										 "}\n";

static const char *const crt_fragment =
	"#version 330\n"
	"in vec2 fragTexCoord;\n"
	"uniform sampler2D texture0;\n" // the NES picture
	"uniform sampler2D texture1;\n" // its glow (a render texture, so upside down)
	"uniform vec4 srcRect;\n"		// the shown part of the picture, in texels
	"uniform vec2 dstSize;\n"		// the rectangle on the window, in pixels
	"uniform float curve;\n"		// 0 flat, 1 curved glass
	"out vec4 finalColor;\n"
	"vec3 fetch(ivec2 p, ivec2 size)\n"
	"{\n"
	"    return texelFetch(texture0, clamp(p, ivec2(0), size - 1), 0).rgb;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"    ivec2 size = textureSize(texture0, 0);\n"
	"    vec2 texSize = vec2(size);\n"
	// Where on the glass this pixel is: -1..1 on both axes, then bent.
	"    vec2 t = (fragTexCoord * texSize - srcRect.xy) / srcRect.zw;\n"
	"    vec2 p = t * 2.0 - 1.0;\n"
	"    vec2 q = p * (1.0 + curve * (p.yx * p.yx) * vec2(0.035, 0.05));\n"
	// Rounded corners with an anti-aliased edge, measured in output pixels.
	"    vec2 half_px = 0.5 * dstSize;\n"
	"    float radius = curve * 0.045 * min(dstSize.x, dstSize.y);\n"
	"    vec2 e = abs(q) * half_px - (half_px - radius);\n"
	"    float sd = length(max(e, 0.0)) + min(max(e.x, e.y), 0.0) - radius;\n"
	"    float inside = clamp(0.5 - sd, 0.0, 1.0);\n"
	"    if (inside <= 0.0)\n"
	"    {\n"
	"        finalColor = vec4(0.0, 0.0, 0.0, 1.0);\n"
	"        return;\n"
	"    }\n"
	"    vec2 ppx = dstSize / srcRect.zw;\n" // output pixels per picture pixel
	"    vec2 s = srcRect.xy + clamp(q * 0.5 + 0.5, 0.0, 1.0) * srcRect.zw;\n"
	// Horizontal: between two pixels, ease from one to the other over about 0.7 of a pixel (softer when small).
	"    float sx = s.x - 0.5;\n"
	"    float fx = fract(sx);\n"
	"    float width = max(0.7, 1.5 / ppx.x);\n"
	"    float mixx = clamp((fx - 0.5) / width + 0.5, 0.0, 1.0);\n"
	"    mixx = mixx * mixx * (3.0 - 2.0 * mixx);\n"
	"    ivec2 at = ivec2(int(floor(sx)), int(floor(s.y)));\n"
	"    vec3 a = pow(fetch(at, size), vec3(2.2));\n"
	"    vec3 b = pow(fetch(at + ivec2(1, 0), size), vec3(2.2));\n"
	"    vec3 lin = mix(a, b, mixx);\n"
	// Vertical: a Gaussian beam centred on the line, fatter where it is brighter, with its energy kept.
	"    float d = fract(s.y) - 0.5;\n"
	"    vec3 sigma = mix(vec3(0.17), vec3(0.42), clamp(pow(lin, vec3(0.45)), 0.0, 1.0));\n"
	"    vec3 beam = exp(-d * d / (2.0 * sigma * sigma));\n"
	"    vec3 avg = 0.449 + 1.483 * (sigma - 0.18);\n"
	"    float lines = clamp((ppx.y - 1.5) / 2.0, 0.0, 1.0);\n" // no scanlines when there is no room for them
	"    lin *= mix(vec3(1.0), beam / avg, lines);\n"
	// An aperture grille: three columns of output pixels, one per colour.
	"    int col = int(mod(floor(gl_FragCoord.x), 3.0));\n"
	"    vec3 mask = vec3(0.68);\n"
	"    mask[col] = 1.0;\n"
	"    float grille = clamp((ppx.x - 1.0) / 2.0, 0.0, 1.0);\n"
	"    lin *= mix(vec3(1.0), mask / (0.68 + 0.32 / 3.0), grille);\n"
	// Glow: light scattered around bright parts.
	"    vec3 glow = pow(texture(texture1, vec2(s.x / texSize.x, 1.0 - s.y / texSize.y)).rgb, vec3(2.2));\n"
	"    lin += 0.22 * glow;\n"
	"    vec3 col3 = pow(clamp(lin, 0.0, 1.0), vec3(1.0 / 2.2));\n"
	// Glass: darker towards the corners, and a faint sheen at the upper left.
	"    col3 *= 1.0 - curve * 0.22 * dot(p, p) * 0.5;\n"
	"    col3 += curve * 0.025 * smoothstep(0.9, 0.0, length(p - vec2(-0.45, -0.6)));\n"
	"    finalColor = vec4(col3 * inside, 1.0);\n"
	"}\n";

static uint32_t colour_lut[512]; // PPU pixel (palette index and emphasis bits) to 0xRRGGBB
static Shader crt;
static Shader blur;
static RenderTexture2D glow_a; // horizontal blur of the picture
static RenderTexture2D glow_b; // and the vertical blur of that
static bool have_crt;
static bool glow_dirty = true;
static int filter = -1; // the texture filter last set
static int crt_src_rect;
static int crt_dst_size;
static int crt_curve;
static int crt_glow;
static int blur_dir;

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
	return px < 14 ? 14 : px > 44 ? 44 : px;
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

// ---- video ----------------------------------------------------------------------------------------------------

static RenderTexture2D
glow_target(void)
{
	RenderTexture2D rt = LoadRenderTexture(NES_SCREEN_W, NES_SCREEN_H);
	SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR);
	SetTextureWrap(rt.texture, TEXTURE_WRAP_CLAMP);
	return rt;
}

void
video_init(void)
{
	(void)video_set_palette("");
	crt = LoadShaderFromMemory(NULL, crt_fragment);
	blur = LoadShaderFromMemory(NULL, blur_fragment);
	have_crt = IsShaderValid(crt) && IsShaderValid(blur);
	if (!have_crt)
	{
		fprintf(stderr, "the CRT shader did not compile; drawing the plain picture\n");
		return;
	}
	glow_a = glow_target();
	glow_b = glow_target();
	crt_src_rect = GetShaderLocation(crt, "srcRect");
	crt_dst_size = GetShaderLocation(crt, "dstSize");
	crt_curve = GetShaderLocation(crt, "curve");
	crt_glow = GetShaderLocation(crt, "texture1");
	blur_dir = GetShaderLocation(blur, "dir");
}

void
video_close(void)
{
	if (have_crt)
	{
		UnloadShader(crt);
		UnloadShader(blur);
		UnloadRenderTexture(glow_a);
		UnloadRenderTexture(glow_b);
		have_crt = false;
	}
	for (int i = 0; i < FONT_SLOTS; i++)
	{
		if (fonts[i].font.texture.id != 0)
		{
			UnloadFont(fonts[i].font);
			fonts[i].font = (Font){0};
		}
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
	glow_dirty = true;
}

// Blurs the picture across, then down, into glow_b.
static void
make_glow(Texture2D tex)
{
	const Rectangle all = {0, 0, NES_SCREEN_W, NES_SCREEN_H};
	const Rectangle flipped = {0, 0, NES_SCREEN_W, -NES_SCREEN_H};
	const float across[2] = {1, 0};
	const float down[2] = {0, 1};

	BeginTextureMode(glow_a);
	BeginShaderMode(blur);
	SetShaderValue(blur, blur_dir, across, SHADER_UNIFORM_VEC2);
	DrawTexturePro(tex, all, all, (Vector2){0, 0}, 0, WHITE);
	EndShaderMode();
	EndTextureMode();

	BeginTextureMode(glow_b);
	BeginShaderMode(blur);
	SetShaderValue(blur, blur_dir, down, SHADER_UNIFORM_VEC2);
	DrawTexturePro(glow_a.texture, flipped, all, (Vector2){0, 0}, 0, WHITE);
	EndShaderMode();
	EndTextureMode();
	glow_dirty = false;
}

void
draw_picture(Texture2D tex, const settings_t *cfg)
{
	const bool shaded = cfg->crt && have_crt;
	const int want = cfg->smooth && !shaded ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT;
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

	if (!shaded)
	{
		DrawTexturePro(tex, src, dst, (Vector2){0, 0}, 0, WHITE);
		return;
	}

	if (glow_dirty)
	{
		make_glow(tex);
	}
	const float rect[4] = {src.x, src.y, src.width, src.height};
	const float size[2] = {dst.width, dst.height};
	const float curve = cfg->crt_curve ? 1.0f : 0.0f;
	BeginShaderMode(crt);
	SetShaderValue(crt, crt_src_rect, rect, SHADER_UNIFORM_VEC4);
	SetShaderValue(crt, crt_dst_size, size, SHADER_UNIFORM_VEC2);
	SetShaderValue(crt, crt_curve, &curve, SHADER_UNIFORM_FLOAT);
	SetShaderValueTexture(crt, crt_glow, glow_b.texture);
	DrawTexturePro(tex, src, dst, (Vector2){0, 0}, 0, WHITE);
	EndShaderMode();
}
