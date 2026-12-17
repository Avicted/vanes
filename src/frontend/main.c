// vanes: the windowed frontend. raylib draws the picture and reads the keyboard and gamepads; the core
// never sees raylib. With no argument it waits for a .nes file dropped on the window.
#include "fe.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#define SCALE		3
#define AUDIO_CHUNK 1024 // samples handed to raylib at a time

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
		nes->pad[0] = input_buttons();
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
