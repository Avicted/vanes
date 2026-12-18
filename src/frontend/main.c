// vanes: the windowed frontend. raylib draws the picture and reads the keyboard and gamepads; the core
// never sees raylib. With no argument it waits for a .nes file (the O key, or dropped on the window).
#include "fe.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define SCALE		 3
#define NTSC_HZ		 60.0988
#define NTSC_FRAME_S (1.0 / NTSC_HZ)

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

// How the emulation is paced. The picture sets the pace, the sound follows it (see audio.c).
//  - Locked: vsync works and the monitor's refresh rate is (nearly) a whole multiple n of the NES's 60.10 Hz
//    (60, 120, 180, 240 ...): one console frame every n-th vblank, so every frame is shown for exactly the same
//    time, with no tearing and no judder.
//  - Timer: anything else (75 or 144 Hz, or no working vsync): a frame whenever its 1/60.10 s deadline has
//    passed, sleeping until then if the swap does not wait.
typedef struct pace_s
{
	double hz;	  // the monitor's refresh rate
	double hz_at; // when it was last read
	double swap;  // moving average of the time EndDrawing spends waiting: long when vsync works
	int swaps;
	int n; // vblanks per console frame
	int vblank;
	bool vsync; // EndDrawing really waits for the vblank
	bool locked;
	double deadline; // timer mode: when the next frame is due
} pace_t;

static void
pace_refresh(pace_t *p)
{
	const double now = GetTime();
	if (p->hz <= 0 || now - p->hz_at >= 1.0)
	{
		p->hz_at = now;
		p->hz = GetMonitorRefreshRate(GetCurrentMonitor());
		p->hz = p->hz > 0 ? p->hz : 60.0;
	}
	p->n = clamp_int_to((int)(p->hz / NTSC_HZ + 0.5), 1, INT_MAX);
	p->locked = p->vsync && fabs(p->hz / p->n / NTSC_HZ - 1.0) < 0.015;
}

// Ends the frame, and learns from how long that took whether vsync is on.
static void
pace_end_frame(pace_t *p)
{
	const double t0 = GetTime();
	EndDrawing();
	p->swap = p->swaps == 0 ? GetTime() - t0 : p->swap * 0.9 + (GetTime() - t0) * 0.1;
	if (p->swaps < 30)
	{
		p->swaps++;
	}
	else
	{
		p->vsync = p->swap > 0.25 / p->hz;
	}
}

// True when this pass of the loop should run a console frame.
static bool
pace_emulate(pace_t *p)
{
	pace_refresh(p);
	if (p->locked)
	{
		return p->vblank++ % p->n == 0;
	}
	const double now = GetTime();
	if (p->deadline == 0 || now - p->deadline > 0.1)
	{
		p->deadline = now;
	}
	if (now < p->deadline - 0.0005)
	{
		if (p->vsync)
		{
			return false;
		}
		WaitTime(p->deadline - now);
	}
	p->deadline += NTSC_FRAME_S;
	return true;
}

// Waits out the rest of a 60.1 Hz frame that started at `start` (the menu, when vsync is not doing it).
static void
wait_frame(double start)
{
	const double left = NTSC_FRAME_S - (GetTime() - start);
	if (left > 0)
	{
		WaitTime(left);
	}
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
		path_dir(app->game.rom, dir, sizeof dir);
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

// Ends a frame that shows no game (the menu, the splash), and waits it out when vsync does not.
static void
present_idle(pace_t *p, double frame_start)
{
	pace_end_frame(p);
	pace_refresh(p);
	if (!p->vsync)
	{
		wait_frame(frame_start);
	}
}

// Any key, click or pad button: the intro is over.
static bool
intro_skip_requested(void)
{
	bool skip = false;
	while (GetKeyPressed() != 0)
	{
		skip = true;
	}
	skip = skip || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
	for (int b = GAMEPAD_BUTTON_LEFT_FACE_UP; b <= GAMEPAD_BUTTON_RIGHT_THUMB; b++)
	{
		skip = skip || input_pad_pressed(b);
	}
	return skip;
}

// What the emulation is doing, top right; the frame rate only when asked for (F3).
static void
draw_status(const app_t *app, const pace_t *pace, bool ff, bool rewinding, double fps)
{
	char text[128];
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
		char more[64];
		if (pace->locked)
		{
			snprintf(more, sizeof more, "%s%.0f fps   %.0f Hz vsync %d:1", text[0] != '\0' ? "   " : "", fps, pace->hz,
					 pace->n);
		}
		else
		{
			snprintf(more, sizeof more, "%s%.0f fps   %.0f Hz timer", text[0] != '\0' ? "   " : "", fps, pace->hz);
		}
		strncat(text, more, sizeof text - strlen(text) - 1);
		unsigned fill;
		unsigned under;
		audio_stats(&fill, &under);
		snprintf(more, sizeof more, "   snd %u / %u", fill, under);
		strncat(text, more, sizeof text - strlen(text) - 1);
	}
	if (text[0] != '\0')
	{
		const int px = ui_px();
		const int w = ui_measure(text, px, true);
		const int margin = px / 2;
		const int pad = px / 2;
		ui_panel(GetScreenWidth() - w - 2 * pad - margin, margin, w + 2 * pad, px + pad + px / 4, UI_PANEL);
		ui_text(text, GetScreenWidth() - w - pad - margin, margin + pad / 2 + px / 8, px, UI_ACCENT, true);
	}
}

static void
draw_splash(const app_t *app)
{
	const int h = GetScreenHeight();
	const int w = GetScreenWidth();
	const int px = ui_px();
	int y = h / 2 - px * 5;
	draw_centered("vanes", px * 3, y, UI_TEXT, true);
	y += px * 3 + px;
	draw_centered("Press O or drop a .nes file on this window", px, y, UI_DIM, false);
	y += px * 3 / 2;
	draw_centered("Esc opens the menu", px, y, UI_FAINT, false);
	y += px * 2;
	const int shown = app->cfg.recent_count < 9 ? app->cfg.recent_count : 9;
	if (shown == 0)
	{
		return;
	}
	const int row = px * 3 / 2;
	const int card_w = w * 3 / 5 < px * 20 ? px * 20 : w * 3 / 5;
	ui_panel((w - card_w) / 2, y, card_w, shown * row + px, UI_PANEL);
	for (int i = 0; i < shown; i++)
	{
		const char *line = path_base(app->cfg.recent[i]);
		const int ty = y + px / 2 + i * row + px / 8;
		char key[4];
		snprintf(key, sizeof key, "%d", i + 1);
		ui_text(key, (w - card_w) / 2 + px, ty, px, UI_ACCENT, true);
		ui_text(line, (w - card_w) / 2 + px * 3, ty, px, UI_TEXT, false);
	}
}

int
main(int argc, char **argv)
{
	FILE *replay = NULL;
	if (argc == 4 && strcmp(argv[2], "--replay") == 0)
	{
		replay = fopen(argv[3], "rb");
		if (replay == NULL)
		{
			perror(argv[3]);
			return 2;
		}
		argc = 2;
	}
	if (argc > 2)
	{
		fprintf(stderr, "usage: vanes [ROM.nes [--replay FILE]]\n");
		return 2;
	}

	static app_t app;
	config_load(&app.cfg);
	if (replay != NULL)
	{
		app.cfg.mute = true; // a replay is silent; the config is not saved
	}

	SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
	InitWindow(NES_SCREEN_W * SCALE, NES_SCREEN_H * SCALE, "vanes");
	SetWindowMinSize(NES_SCREEN_W, NES_SCREEN_H);
	SetExitKey(KEY_NULL); // Esc opens the menu

	const bool have_audio = audio_init(&app.cfg);
	if (!have_audio)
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

	pace_t pace = {.vsync = true};
	intro_t intro = {0};
	bool intro_on = app.cfg.intro && !app.quit && replay == NULL;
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
			intro_on = false;
		}

		if (intro_on)
		{
			// The picture is held for the vblanks between console frames, like a game's.
			bool shown = true;
			if (intro_skip_requested())
			{
				shown = false;
			}
			else if (pace_emulate(&pace))
			{
				shown = intro_step(&intro, rgba);
				if (shown)
				{
					video_upload(rgba, tex);
				}
			}
			BeginDrawing();
			ClearBackground(BLACK);
			if (shown)
			{
				draw_picture(tex, &app.cfg);
			}
			pace_end_frame(&pace);
			intro_on = shown;
			continue;
		}

		if (was_open)
		{
			menu_update(menu, &app);
		}
		else if (IsKeyPressed(KEY_ESCAPE) || input_pad_pressed(GAMEPAD_BUTTON_MIDDLE))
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
			present_idle(&pace, frame_start);
			continue;
		}

		if (app.pending_state != STATE_NONE && app.game.nes != NULL)
		{
			if (app.pending_state == STATE_SAVE)
			{
				state_save(&app, &image);
			}
			else
			{
				state_load(&app);
			}
		}
		app.pending_state = STATE_NONE;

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
			present_idle(&pace, frame_start);
			continue;
		}

		nes_t *nes = app.game.nes;
		nes->pad[0] = input_buttons(&app.cfg, 0);
		nes->pad[1] = input_buttons(&app.cfg, 1);
		if (replay != NULL)
		{
			const int b = fgetc(replay);
			nes->pad[0] = b == EOF ? 0 : (uint8_t)b;
			nes->pad[1] = 0;
		}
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
					(IsKeyDown(KEY_BACKSPACE) || input_pad_down(GAMEPAD_BUTTON_LEFT_TRIGGER_1) ||
					 input_pad_down(GAMEPAD_BUTTON_LEFT_TRIGGER_2));
		ff = !app.paused && !rewinding &&
			 (IsKeyDown(KEY_TAB) || input_pad_down(GAMEPAD_BUTTON_RIGHT_TRIGGER_1) ||
			  input_pad_down(GAMEPAD_BUTTON_RIGHT_TRIGGER_2));

		const bool tick = pace_emulate(&pace); // also what sleeps, when nothing else is waiting for the vblank
		if (rewinding)
		{
			if (tick && rewind_pop(&app.rewind, nes))
			{
				audio_discard(nes);
			}
		}
		else if (!app.paused && tick)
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
				audio_discard(nes);
			}
			else
			{
				audio_feed(nes);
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
		draw_status(&app, &pace, ff, rewinding, fps);
		draw_toast(&app.toast);
		pace_end_frame(&pace);

		if (IsKeyPressed(KEY_F8))
		{
			// The NES picture alone, unscaled.
			char shot[PATH_CAP + 300];
			screenshot_path(&app, shot, sizeof shot);
			toast_show(&app.toast, ExportImage(image, shot) ? "screenshot saved" : "cannot save screenshot");
		}
	}

	game_close(&app.game);
	rewind_free(&app.rewind);
	if (replay != NULL)
	{
		fclose(replay);
	}
	else if (app.cfg_dirty)
	{
		config_save(&app.cfg);
	}
	menu_destroy(menu);
	audio_close();
	video_close();
	ui_close();
	UnloadTexture(tex);
	CloseWindow();
	return status;
}
