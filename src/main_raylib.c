// vanes: the windowed frontend. raylib draws the picture and reads the keyboard; the core never
// sees raylib.
#include "nes.h"

#include <raylib.h>
#include <stdio.h>
#include <string.h>

#define SCALE		3
#define AUDIO_CHUNK 1024 // samples handed to raylib at a time

static const struct
{
	int key;
	uint8_t button;
} keymap[] = {{KEY_X, NES_BTN_A},		  {KEY_Z, NES_BTN_B},		 {KEY_RIGHT_SHIFT, NES_BTN_SELECT},
			  {KEY_ENTER, NES_BTN_START}, {KEY_UP, NES_BTN_UP},		 {KEY_DOWN, NES_BTN_DOWN},
			  {KEY_LEFT, NES_BTN_LEFT},	  {KEY_RIGHT, NES_BTN_RIGHT}};

// The d-pad and buttons of the first gamepad, plus its left stick as a d-pad.
static uint8_t
gamepad_buttons(void)
{
	if (!IsGamepadAvailable(0))
	{
		return 0;
	}
	uint8_t pad = 0;
	pad |= IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) ? NES_BTN_A : 0;
	pad |= IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) ? NES_BTN_B : 0;
	pad |= IsGamepadButtonDown(0, GAMEPAD_BUTTON_MIDDLE_LEFT) ? NES_BTN_SELECT : 0;
	pad |= IsGamepadButtonDown(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) ? NES_BTN_START : 0;
	const float ax = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
	const float ay = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
	pad |= (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP) || ay < -0.5f) ? NES_BTN_UP : 0;
	pad |= (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN) || ay > 0.5f) ? NES_BTN_DOWN : 0;
	pad |= (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT) || ax < -0.5f) ? NES_BTN_LEFT : 0;
	pad |= (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT) || ax > 0.5f) ? NES_BTN_RIGHT : 0;
	return pad;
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

int
main(int argc, char **argv)
{
	if (argc != 2)
	{
		fprintf(stderr, "usage: vanes ROM.nes\n");
		return 2;
	}
	nes_bytes_t file = VA_VEC_INIT;
	nes_err_t err = nes_read_file(argv[1], &file);
	nes_t *nes = NULL;
	if (err == NES_OK)
	{
		err = nes_create(&nes, file.data, file.len);
	}
	VA_VEC_DESTROY(&file);
	if (err != NES_OK)
	{
		fprintf(stderr, "%s: %s\n", argv[1], nes_err_str(err));
		return 1;
	}

	char save_path[1024];
	const bool have_save = nes_save_path(argv[1], save_path, sizeof save_path);
	if (have_save && nes_load_save(nes, save_path) != NES_OK)
	{
		fprintf(stderr, "%s: ignoring a save file of the wrong size\n", save_path);
	}

	SetConfigFlags(FLAG_WINDOW_RESIZABLE);
	char title[300] = "vanes";
	char name[256];
	rom_title(argv[1], name, sizeof name);
	snprintf(title, sizeof title, "vanes - %s", name);
	InitWindow(NES_SCREEN_W * SCALE, NES_SCREEN_H * SCALE, title);
	SetWindowMinSize(NES_SCREEN_W, NES_SCREEN_H);
	SetExitKey(KEY_ESCAPE);

	// The sound card is the clock: a frame is only emulated once it has drained the backlog, so the
	// speed is the exact NTSC 60.10 Hz and the picture follows the sound.
	InitAudioDevice();
	SetAudioStreamBufferSizeDefault(AUDIO_CHUNK);
	const AudioStream stream = LoadAudioStream(NES_SAMPLE_RATE, 16, 1);
	PlayAudioStream(stream);

	static uint8_t rgba[NES_SCREEN_W * NES_SCREEN_H * 4];
	const Image image = {rgba, NES_SCREEN_W, NES_SCREEN_H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
	const Texture2D tex = LoadTextureFromImage(image);
	SetTextureFilter(tex, TEXTURE_FILTER_POINT);

	bool paused = false;
	int shots = 0;
	while (!WindowShouldClose())
	{
		uint8_t pad = 0;
		for (size_t i = 0; i < sizeof keymap / sizeof keymap[0]; i++)
		{
			if (IsKeyDown(keymap[i].key))
			{
				pad |= keymap[i].button;
			}
		}
		nes->pad[0] = pad | gamepad_buttons();
		if (IsKeyPressed(KEY_R))
		{
			nes_reset(nes);
		}
		if (IsKeyPressed(KEY_P))
		{
			paused = !paused;
			snprintf(title, sizeof title, paused ? "vanes - %s (paused)" : "vanes - %s", name);
			SetWindowTitle(title);
		}
		if (IsKeyPressed(KEY_F11) || (IsKeyDown(KEY_LEFT_ALT) && IsKeyPressed(KEY_ENTER)))
		{
			ToggleBorderlessWindowed();
		}

		if (!paused)
		{
			nes_run_frame(nes);
		}
		for (size_t i = 0; i < sizeof nes->ppu.fb; i++)
		{
			const uint32_t rgb = nes_palette_rgb[nes->ppu.fb[i] & 0x3Fu];
			rgba[i * 4 + 0] = (uint8_t)(rgb >> 16);
			rgba[i * 4 + 1] = (uint8_t)(rgb >> 8);
			rgba[i * 4 + 2] = (uint8_t)rgb;
			rgba[i * 4 + 3] = 255;
		}
		UpdateTexture(tex, rgba);

		// The largest whole multiple of the picture that fits, centred.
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
		BeginDrawing();
		ClearBackground(BLACK);
		DrawTexturePro(tex, src, dst, (Vector2){0, 0}, 0, WHITE);
		EndDrawing();

		if (IsKeyPressed(KEY_F12))
		{
			// The NES picture alone, unscaled, as vanes-N.png in the current directory.
			char shot[64];
			snprintf(shot, sizeof shot, "vanes-%d.png", ++shots);
			(void)ExportImage(image, shot);
		}
		if (paused)
		{
			// No frame was emulated, so there is no sound to wait for.
			WaitTime(1.0 / 60);
			continue;
		}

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
				break;
			}
			WaitTime(0.001);
		}
	}

	if (have_save && nes_write_save(nes, save_path) != NES_OK)
	{
		fprintf(stderr, "cannot write %s\n", save_path);
	}
	UnloadAudioStream(stream);
	CloseAudioDevice();

	UnloadTexture(tex);
	CloseWindow();
	nes_destroy(nes);
	return 0;
}
