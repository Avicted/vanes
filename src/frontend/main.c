// vanes: the windowed frontend. raylib draws the picture and reads the keyboard and gamepads; the core
// never sees raylib. With no argument it waits for a .nes file (the O key, or dropped on the window).
#include "fe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define SCALE		 3
#define AUDIO_CHUNK	 1024 // samples handed to raylib at a time
#define NTSC_FRAME_S (1.0 / 60.0988)

static void
set_title(const app_t *app)
{
	static char last[320];
	char title[320];
	if (app->game.nes == NULL)
	{
		snprintf(title, sizeof title, "vanes");
	}
	else
	{
		snprintf(title, sizeof title, app->paused ? "vanes - %s (paused)" : "vanes - %s", app->game.name);
	}
	if (strcmp(title, last) != 0)
	{
		SetWindowTitle(title);
		snprintf(last, sizeof last, "%s", title);
	}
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
drop_audio(nes_t *nes)
{
	int16_t chunk[AUDIO_CHUNK];
	while (nes_apu_drain(&nes->apu, chunk, AUDIO_CHUNK) != 0)
	{
	}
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

// Waits out the rest of a 60.1 Hz frame that started at `start`.
static void
wait_frame(double start)
{
	const double left = NTSC_FRAME_S - (GetTime() - start);
	if (left > 0)
	{
		WaitTime(left);
	}
}

static bool
any_pad_down(int button)
{
	for (int i = 0; i < 4; i++)
	{
		if (IsGamepadAvailable(i) && IsGamepadButtonDown(i, button))
		{
			return true;
		}
	}
	return false;
}

static bool
any_pad_pressed(int button)
{
	for (int i = 0; i < 4; i++)
	{
		if (IsGamepadAvailable(i) && IsGamepadButtonPressed(i, button))
		{
			return true;
		}
	}
	return false;
}

// "<dir>/<rom>-N.png" for the first N that is free; the dir is the screenshot folder, or the ROM's own.
static void
screenshot_path(const app_t *app, char *out, size_t cap)
{
	char dir[PATH_CAP];
	if (app->cfg.shots_dir[0] != '\0')
	{
		snprintf(dir, sizeof dir, "%s", app->cfg.shots_dir);
	}
	else
	{
		snprintf(dir, sizeof dir, "%s", app->game.rom);
		char *slash = strrchr(dir, '/');
		snprintf(dir, sizeof dir, "%.*s", slash != NULL ? (int)(slash - dir) : 0, app->game.rom);
		if (dir[0] == '\0')
		{
			snprintf(dir, sizeof dir, slash != NULL ? "/" : ".");
		}
	}
	for (int n = 1; n < 10000; n++)
	{
		snprintf(out, cap, "%s/%s-%d.png", dir, app->game.name, n);
		if (!FileExists(out))
		{
			return;
		}
	}
}

// What the emulation is doing, top right; the frame rate only when asked for (F3).
static void
draw_status(const app_t *app, bool ff, bool rewinding, double fps)
{
	char text[64];
	text[0] = '\0';
	if (app->paused)
	{
		snprintf(text, sizeof text, "PAUSED");
	}
	else if (rewinding)
	{
		snprintf(text, sizeof text, "REWIND");
	}
	else if (ff)
	{
		snprintf(text, sizeof text, "FAST x%d", app->cfg.ff_speed);
	}
	if (app->show_fps)
	{
		char fpsText[32];
		snprintf(fpsText, sizeof fpsText, "%s%.0f fps %.0f%%", text[0] != '\0' ? "  " : "", fps, fps * 100.0 / 60.0988);
		strncat(text, fpsText, sizeof text - strlen(text) - 1);
	}
	if (text[0] != '\0')
	{
		const int w = MeasureText(text, 20);
		DrawRectangle(GetScreenWidth() - w - 24, 8, w + 16, 32, Fade(BLACK, 0.7f));
		DrawText(text, GetScreenWidth() - w - 16, 14, 20, RAYWHITE);
	}
}

static void
draw_splash(const app_t *app)
{
	const int h = GetScreenHeight();
	draw_centered("vanes", 40, h / 2 - 90, RAYWHITE);
	draw_centered("press O or drop a .nes file on this window", 20, h / 2 - 40, GRAY);
	draw_centered("Esc: menu", 20, h / 2 - 15, GRAY);
	for (int i = 0; i < app->cfg.recent_count && i < 9; i++)
	{
		char line[PATH_CAP];
		const char *slash = strrchr(app->cfg.recent[i], '/');
		snprintf(line, sizeof line, "%d  %s", i + 1, slash != NULL ? slash + 1 : app->cfg.recent[i]);
		draw_centered(line, 20, h / 2 + 20 + i * 24, LIGHTGRAY);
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

	static app_t app;
	config_load(&app.cfg);

	SetConfigFlags(FLAG_WINDOW_RESIZABLE);
	InitWindow(NES_SCREEN_W * SCALE, NES_SCREEN_H * SCALE, "vanes");
	SetWindowMinSize(NES_SCREEN_W, NES_SCREEN_H);
	SetExitKey(KEY_NULL); // Esc opens the menu

	InitAudioDevice();
	const bool have_audio = IsAudioDeviceReady();
	AudioStream stream = {0};
	if (have_audio)
	{
		SetAudioStreamBufferSizeDefault(AUDIO_CHUNK);
		stream = LoadAudioStream(NES_SAMPLE_RATE, 16, 1);
		PlayAudioStream(stream);
		SetMasterVolume(app.cfg.mute ? 0.0f : (float)app.cfg.volume / 10.0f);
	}
	else
	{
		fprintf(stderr, "no audio device: running without sound\n");
	}

	static uint8_t rgba[NES_SCREEN_W * NES_SCREEN_H * 4];
	const Image image = {rgba, NES_SCREEN_W, NES_SCREEN_H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
	const Texture2D tex = LoadTextureFromImage(image);
	video_init();
	if (app.cfg.palette[0] != '\0' && !video_set_palette(app.cfg.palette))
	{
		fprintf(stderr, "%s: not a usable palette, using the built-in one\n", app.cfg.palette);
		app.cfg.palette[0] = '\0';
	}

	menu_t *menu = menu_create();
	int status = 0;
	if (menu == NULL || (argc == 2 && !game_open(&app, argv[1])))
	{
		status = 1;
		app.quit = true;
	}

	bool ff = false;
	bool rewinding = false;
	double fps = 60.0;
	double fps_since = GetTime();
	int fps_frames = 0;
	while (!app.quit && !WindowShouldClose())
	{
		const double frame_start = GetTime();
		const bool was_open = menu_is_open(menu);

		char dropped[PATH_CAP];
		dropped_rom(dropped, sizeof dropped);
		if (dropped[0] != '\0' && game_open(&app, dropped))
		{
			app.paused = false;
			if (was_open)
			{
				menu_close(menu, &app);
			}
		}

		if (was_open)
		{
			menu_update(menu, &app);
		}
		else if (IsKeyPressed(KEY_ESCAPE) || any_pad_pressed(GAMEPAD_BUTTON_MIDDLE))
		{
			menu_open(menu, &app);
		}
		else if (IsKeyPressed(KEY_O))
		{
			menu_open_browser(menu, &app);
		}
		set_title(&app);

		if (menu_is_open(menu))
		{
			BeginDrawing();
			ClearBackground(BLACK);
			if (app.game.nes != NULL)
			{
				draw_picture(tex, &app.cfg);
			}
			menu_draw(menu, &app);
			draw_toast(&app.toast);
			EndDrawing();
			wait_frame(frame_start);
			continue;
		}

		if (app.pending_state != 0 && app.game.nes != NULL)
		{
			if (app.pending_state == 1)
			{
				state_save(&app, &image);
			}
			else
			{
				state_load(&app);
			}
		}
		app.pending_state = 0;

		if (app.game.nes == NULL)
		{
			for (int i = 0; i < app.cfg.recent_count && i < 9; i++)
			{
				if (IsKeyPressed(KEY_ONE + i))
				{
					char path[PATH_CAP];
					snprintf(path, sizeof path, "%s", app.cfg.recent[i]);
					(void)game_open(&app, path);
					break;
				}
			}
			BeginDrawing();
			ClearBackground(BLACK);
			draw_splash(&app);
			draw_toast(&app.toast);
			EndDrawing();
			wait_frame(frame_start);
			continue;
		}

		nes_t *nes = app.game.nes;
		nes->pad[0] = input_buttons(&app.cfg, 0);
		nes->pad[1] = input_buttons(&app.cfg, 1);
		if (IsKeyPressed(KEY_R))
		{
			nes_reset(nes);
			rewind_reset(&app.rewind);
		}
		if (IsKeyPressed(KEY_P))
		{
			app.paused = !app.paused;
		}
		if (IsKeyPressed(KEY_F5))
		{
			state_save(&app, &image);
		}
		if (IsKeyPressed(KEY_F9))
		{
			state_load(&app);
		}
		if (IsKeyPressed(KEY_LEFT_BRACKET) || IsKeyPressed(KEY_RIGHT_BRACKET))
		{
			app.slot = (app.slot + (IsKeyPressed(KEY_RIGHT_BRACKET) ? 1 : MAX_SLOT)) % (MAX_SLOT + 1);
			char text[32];
			snprintf(text, sizeof text, "state slot %d", app.slot);
			toast_show(&app.toast, text);
		}
		if (IsKeyPressed(KEY_F3))
		{
			app.show_fps = !app.show_fps;
		}
		if (IsKeyPressed(KEY_F11) || ((IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) && IsKeyPressed(KEY_ENTER)))
		{
			ToggleBorderlessWindowed();
		}

		rewinding = !app.paused && app.rewind.cap > 0 &&
					(IsKeyDown(KEY_BACKSPACE) || any_pad_down(GAMEPAD_BUTTON_LEFT_TRIGGER_1) ||
					 any_pad_down(GAMEPAD_BUTTON_LEFT_TRIGGER_2));
		ff = !app.paused && !rewinding &&
			 (IsKeyDown(KEY_TAB) || any_pad_down(GAMEPAD_BUTTON_RIGHT_TRIGGER_1) ||
			  any_pad_down(GAMEPAD_BUTTON_RIGHT_TRIGGER_2));

		if (rewinding)
		{
			(void)rewind_pop(&app.rewind, nes);
			drop_audio(nes);
		}
		else if (!app.paused)
		{
			const int frames = ff ? app.cfg.ff_speed : 1;
			for (int i = 0; i < frames; i++)
			{
				rewind_push(&app.rewind, nes);
				nes_run_frame(nes);
				fps_frames++;
			}
			if (ff)
			{
				drop_audio(nes);
			}
		}
		update_picture(nes, rgba, tex);
		const double now = GetTime();
		if (now - fps_since >= 1.0)
		{
			fps = fps_frames / (now - fps_since);
			fps_frames = 0;
			fps_since = now;
		}
		BeginDrawing();
		ClearBackground(BLACK);
		draw_picture(tex, &app.cfg);
		draw_status(&app, ff, rewinding, fps);
		draw_toast(&app.toast);
		EndDrawing();

		if (IsKeyPressed(KEY_F12))
		{
			// The NES picture alone, unscaled.
			char shot[PATH_CAP + 300];
			screenshot_path(&app, shot, sizeof shot);
			toast_show(&app.toast, ExportImage(image, shot) ? "screenshot saved" : "cannot save screenshot");
		}
		if (app.paused || rewinding || ff)
		{
			wait_frame(frame_start); // no sound to follow (or none worth following)
		}
		else if (have_audio)
		{
			audio_pace(nes, stream);
		}
		else
		{
			drop_audio(nes);
			wait_frame(frame_start);
		}
	}

	game_close(&app.game);
	free(app.rewind.buf);
	if (app.cfg_dirty)
	{
		config_save(&app.cfg);
	}
	menu_destroy(menu);
	if (have_audio)
	{
		UnloadAudioStream(stream);
	}
	CloseAudioDevice();
	video_close();
	UnloadTexture(tex);
	CloseWindow();
	return status;
}
