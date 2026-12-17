// vanes: the windowed frontend. raylib draws the picture and reads the keyboard and gamepads; the core
// never sees raylib. With no argument it waits for a .nes file dropped on the window.
#include "nes.h"

#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define SCALE		 3
#define AUDIO_CHUNK	 1024 // samples handed to raylib at a time
#define MAX_PADS	 4	  // raylib's gamepad slots
#define TOAST_FRAMES 120

static const struct
{
	int key;
	uint8_t button;
} keymap[] = {{KEY_X, NES_BTN_A},		  {KEY_Z, NES_BTN_B},		 {KEY_RIGHT_SHIFT, NES_BTN_SELECT},
			  {KEY_ENTER, NES_BTN_START}, {KEY_UP, NES_BTN_UP},		 {KEY_DOWN, NES_BTN_DOWN},
			  {KEY_LEFT, NES_BTN_LEFT},	  {KEY_RIGHT, NES_BTN_RIGHT}};

// The game in the window: the console and the files that belong to it.
typedef struct game_s
{
	nes_t *nes;
	char rom[1024];
	char sav[1100];
	char state[1100];
	char name[256];
	bool have_sav;
	bool have_state;
} game_t;

// A message drawn over the picture for a couple of seconds.
typedef struct toast_s
{
	char text[96];
	int frames;
} toast_t;

static void
toast_show(toast_t *toast, const char *text)
{
	snprintf(toast->text, sizeof toast->text, "%s", text);
	toast->frames = TOAST_FRAMES;
}

// The first connected gamepad. Plugging one in mid-game just works, since this is asked every frame.
static int
first_gamepad(void)
{
	for (int i = 0; i < MAX_PADS; i++)
	{
		if (IsGamepadAvailable(i))
		{
			return i;
		}
	}
	return -1;
}

// The buttons of a gamepad plus its left stick as a d-pad. East is A and South is B, like the NES's own
// right-to-left layout on a Nintendo pad; West works as B too for pads that label them the other way.
static uint8_t
gamepad_buttons(int pad)
{
	if (pad < 0)
	{
		return 0;
	}
	uint8_t out = 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) ? NES_BTN_A : 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) ? NES_BTN_B : 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) ? NES_BTN_B : 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_MIDDLE_LEFT) ? NES_BTN_SELECT : 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_MIDDLE_RIGHT) ? NES_BTN_START : 0;
	const float ax = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X);
	const float ay = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y);
	out |= (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_UP) || ay < -0.5f) ? NES_BTN_UP : 0;
	out |= (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_DOWN) || ay > 0.5f) ? NES_BTN_DOWN : 0;
	out |= (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_LEFT) || ax < -0.5f) ? NES_BTN_LEFT : 0;
	out |= (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT) || ax > 0.5f) ? NES_BTN_RIGHT : 0;
	return out;
}

static uint8_t
keyboard_buttons(void)
{
	uint8_t out = 0;
	for (size_t i = 0; i < sizeof keymap / sizeof keymap[0]; i++)
	{
		if (IsKeyDown(keymap[i].key))
		{
			out |= keymap[i].button;
		}
	}
	return out;
}

// "dir/Game (USA).nes" -> "Game (USA)"
static void
rom_title(const char *path, char *out, size_t cap)
{
	const char *base = strrchr(path, '/');
	base = base ? base + 1 : path;
	snprintf(out, cap, "%s", base);
	char *dot = strrchr(out, '.');
	if (dot && dot != out)
	{
		*dot = '\0';
	}
}

static void
set_title(const game_t *game, bool paused)
{
	char title[300];
	if (game->nes == NULL)
	{
		snprintf(title, sizeof title, "vanes");
	}
	else
	{
		snprintf(title, sizeof title, paused ? "vanes - %s (paused)" : "vanes - %s", game->name);
	}
	SetWindowTitle(title);
}

// Writes the battery save, then frees the console.
static void
game_close(game_t *game)
{
	if (game->nes == NULL)
	{
		return;
	}
	if (game->have_sav && nes_write_save(game->nes, game->sav) != NES_OK)
	{
		fprintf(stderr, "cannot write %s\n", game->sav);
	}
	nes_destroy(game->nes);
	game->nes = NULL;
}

// Loads a ROM into `game`, replacing what was there. On failure the old game stays.
static bool
game_open(game_t *game, const char *path, toast_t *toast)
{
	nes_bytes_t file = VA_VEC_INIT;
	nes_t *nes = NULL;
	nes_err_t err = nes_read_file(path, &file);
	if (err == NES_OK)
	{
		err = nes_create(&nes, file.data, file.len);
	}
	VA_VEC_DESTROY(&file);
	if (err != NES_OK)
	{
		fprintf(stderr, "%s: %s\n", path, nes_err_str(err));
		char text[96];
		snprintf(text, sizeof text, "cannot load: %s", nes_err_str(err));
		toast_show(toast, text);
		return false;
	}
	game_close(game);
	game->nes = nes;
	snprintf(game->rom, sizeof game->rom, "%s", path);
	rom_title(path, game->name, sizeof game->name);
	game->have_sav = nes_save_path(path, game->sav, sizeof game->sav);
	game->have_state = nes_state_path(path, game->state, sizeof game->state);
	if (game->have_sav && nes_load_save(nes, game->sav) != NES_OK)
	{
		fprintf(stderr, "%s: ignoring a save file of the wrong size\n", game->sav);
	}
	return true;
}

static void
state_save(game_t *game, toast_t *toast)
{
	uint8_t *blob = NULL;
	size_t len = 0;
	if (!game->have_state || nes_save_state(game->nes, &blob, &len) != NES_OK)
	{
		toast_show(toast, "cannot save state");
		return;
	}
	toast_show(toast, nes_write_file(game->state, blob, len) == NES_OK ? "state saved" : "cannot write state file");
	free(blob);
}

static void
state_load(game_t *game, toast_t *toast)
{
	nes_bytes_t file = VA_VEC_INIT;
	nes_err_t err = game->have_state ? nes_read_file(game->state, &file) : NES_ERR_IO;
	if (err == NES_OK)
	{
		err = nes_load_state(game->nes, file.data, file.len);
	}
	VA_VEC_DESTROY(&file);
	toast_show(toast, err == NES_OK ? "state loaded" : err == NES_ERR_IO ? "no saved state" : "state does not match");
}

static bool
has_nes_extension(const char *path)
{
	const char *dot = strrchr(path, '.');
	return dot != NULL && strcasecmp(dot, ".nes") == 0;
}

// A .nes file dropped on the window; "" when nothing was dropped.
static void
dropped_rom(char *out, size_t cap)
{
	out[0] = '\0';
	if (!IsFileDropped())
	{
		return;
	}
	const FilePathList list = LoadDroppedFiles();
	for (unsigned i = 0; i < list.count; i++)
	{
		if (has_nes_extension(list.paths[i]))
		{
			snprintf(out, cap, "%s", list.paths[i]);
			break;
		}
	}
	UnloadDroppedFiles(list);
}

static void
draw_centered(const char *text, int size, int y, Color color)
{
	DrawText(text, (GetScreenWidth() - MeasureText(text, size)) / 2, y, size, color);
}

// Converts the PPU's palette indices to the texture.
static void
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

// The largest whole multiple of the picture that fits the window, centred.
static void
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

static void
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

// The sound card is the clock: the next frame is only emulated once it has drained the backlog, so the
// speed is the exact NTSC 60.10 Hz and the picture follows the sound.
static void
audio_pace(nes_t *nes, AudioStream stream)
{
	for (;;)
	{
		if (IsAudioStreamProcessed(stream) && nes_apu_available(&nes->apu) >= AUDIO_CHUNK)
		{
			int16_t chunk[AUDIO_CHUNK];
			(void)nes_apu_drain(&nes->apu, chunk, AUDIO_CHUNK);
			UpdateAudioStream(stream, chunk, AUDIO_CHUNK);
		}
		if (nes_apu_available(&nes->apu) < 2 * AUDIO_CHUNK)
		{
			return;
		}
		WaitTime(0.001);
	}
}

// Without a sound device there is no clock to follow: throw the samples away and run at 60 frames a second.
static void
silent_pace(nes_t *nes)
{
	int16_t chunk[AUDIO_CHUNK];
	while (nes_apu_drain(&nes->apu, chunk, AUDIO_CHUNK) != 0)
	{
	}
}

int
main(int argc, char **argv)
{
	if (argc > 2)
	{
		fprintf(stderr, "usage: vanes [ROM.nes]\n");
		return 2;
	}

	SetConfigFlags(FLAG_WINDOW_RESIZABLE);
	InitWindow(NES_SCREEN_W * SCALE, NES_SCREEN_H * SCALE, "vanes");
	SetWindowMinSize(NES_SCREEN_W, NES_SCREEN_H);
	SetExitKey(KEY_ESCAPE);

	InitAudioDevice();
	const bool have_audio = IsAudioDeviceReady();
	AudioStream stream = {0};
	if (have_audio)
	{
		SetAudioStreamBufferSizeDefault(AUDIO_CHUNK);
		stream = LoadAudioStream(NES_SAMPLE_RATE, 16, 1);
		PlayAudioStream(stream);
	}
	else
	{
		fprintf(stderr, "no audio device: running without sound\n");
	}

	static uint8_t rgba[NES_SCREEN_W * NES_SCREEN_H * 4];
	const Image image = {rgba, NES_SCREEN_W, NES_SCREEN_H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
	const Texture2D tex = LoadTextureFromImage(image);
	SetTextureFilter(tex, TEXTURE_FILTER_POINT);

	game_t game;
	memset(&game, 0, sizeof game);
	toast_t toast;
	memset(&toast, 0, sizeof toast);
	if (argc == 2 && !game_open(&game, argv[1], &toast))
	{
		CloseWindow();
		return 1;
	}
	set_title(&game, false);

	bool paused = false;
	int shots = 0;
	while (!WindowShouldClose())
	{
		char dropped[1024];
		dropped_rom(dropped, sizeof dropped);
		if (dropped[0] != '\0' && game_open(&game, dropped, &toast))
		{
			paused = false;
			set_title(&game, paused);
		}

		if (game.nes == NULL)
		{
			BeginDrawing();
			ClearBackground(BLACK);
			draw_centered("vanes", 40, GetScreenHeight() / 2 - 40, RAYWHITE);
			draw_centered("drop a .nes file on this window", 20, GetScreenHeight() / 2 + 10, GRAY);
			draw_toast(&toast);
			EndDrawing();
			continue;
		}

		nes_t *nes = game.nes;
		nes->pad[0] = keyboard_buttons() | gamepad_buttons(first_gamepad());
		if (IsKeyPressed(KEY_R))
		{
			nes_reset(nes);
		}
		if (IsKeyPressed(KEY_P))
		{
			paused = !paused;
			set_title(&game, paused);
		}
		if (IsKeyPressed(KEY_F5))
		{
			state_save(&game, &toast);
		}
		if (IsKeyPressed(KEY_F9))
		{
			state_load(&game, &toast);
		}
		if (IsKeyPressed(KEY_F11) || (IsKeyDown(KEY_LEFT_ALT) && IsKeyPressed(KEY_ENTER)))
		{
			ToggleBorderlessWindowed();
		}

		if (!paused)
		{
			nes_run_frame(nes);
		}
		update_picture(nes, rgba, tex);
		BeginDrawing();
		ClearBackground(BLACK);
		draw_picture(tex);
		draw_toast(&toast);
		EndDrawing();

		if (IsKeyPressed(KEY_F12))
		{
			// The NES picture alone, unscaled, as vanes-N.png in the current directory.
			char shot[64];
			snprintf(shot, sizeof shot, "vanes-%d.png", ++shots);
			(void)ExportImage(image, shot);
			toast_show(&toast, shot);
		}
		if (paused)
		{
			WaitTime(1.0 / 60); // no frame was emulated, so there is no sound to wait for
		}
		else if (have_audio)
		{
			audio_pace(nes, stream);
		}
		else
		{
			silent_pace(nes);
			WaitTime(1.0 / 60.0988);
		}
	}

	game_close(&game);
	if (have_audio)
	{
		UnloadAudioStream(stream);
	}
	CloseAudioDevice();
	UnloadTexture(tex);
	CloseWindow();
	return 0;
}
