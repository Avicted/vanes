// vanes frontend: the menu drawn over the picture (Esc). It is a stack of pages of text items, driven by the
// keyboard or a gamepad; the file browser and the key binding screens are pages too. No GUI library.
#include "fe.h"

#include <dirent.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAX_ITEMS 768
#define LABEL_CAP 272
#define MAX_DEPTH 8

typedef enum
{
	PG_MAIN,
	PG_BROWSER,
	PG_RECENT,
	PG_STATES,
	PG_VIDEO,
	PG_INPUT,
	PG_BINDINGS,
	PG_AUDIO,
	PG_GAMEPLAY
} page_t;

typedef enum
{
	IT_NONE,
	IT_BACK,
	IT_RESUME,
	IT_OPEN,
	IT_GAME, // the bundled Hollowdeep game, when its ROM has been built
	IT_RECENT,
	IT_STATES,
	IT_RESET,
	IT_VIDEO,
	IT_INPUT,
	IT_AUDIO,
	IT_GAMEPLAY,
	IT_QUIT,
	IT_BROWSE, // a file or folder in the browser
	IT_RECENT_ROM,
	IT_SLOT,
	IT_SAVE,
	IT_LOAD,
	IT_SCALE,
	IT_PAR,
	IT_CROP_TB,
	IT_CROP_LR,
	IT_CRT,
	IT_CRT_CURVE,
	IT_INTRO,
	IT_SMOOTH,
	IT_PALETTE,
	IT_PAL_BUILTIN,
	IT_PLAYER,
	IT_DEFAULTS,
	IT_BINDING,
	IT_VOLUME,
	IT_MUTE,
	IT_FF_SPEED,
	IT_REWIND
} item_id_t;

typedef struct item_s
{
	item_id_t id;
	int arg;
	char label[LABEL_CAP];
} item_t;

typedef struct frame_s
{
	page_t page;
	int sel;
	int arg; // the player on the bindings page
} frame_t;

typedef enum
{
	BROWSE_ROM,
	BROWSE_PAL
} browse_t;

struct menu_s
{
	bool open;
	frame_t stack[MAX_DEPTH];
	int depth;
	item_t *items;
	int count;
	int scroll;
	bool dirty; // rebuild the items
	browse_t browse;
	char dir[PATH_CAP];
	int capture; // the button being rebound, or -1
	Texture2D thumb;
	int thumb_slot; // the slot the texture shows, or -1
};

typedef struct nav_s
{
	bool up, down, left, right, ok, back, page_up, page_down;
} nav_t;

menu_t *
menu_create(void)
{
	menu_t *m = (menu_t *)calloc(1, sizeof *m);
	if (m != NULL)
	{
		m->items = (item_t *)calloc(MAX_ITEMS, sizeof(item_t));
		if (m->items == NULL)
		{
			free(m);
			return NULL;
		}
		m->capture = -1;
		m->thumb_slot = -1;
	}
	return m;
}

static void
thumb_clear(menu_t *m)
{
	if (m->thumb_slot >= 0)
	{
		UnloadTexture(m->thumb);
		m->thumb_slot = -1;
	}
}

void
menu_destroy(menu_t *m)
{
	if (m != NULL)
	{
		thumb_clear(m);
		free(m->items);
		free(m);
	}
}

bool
menu_is_open(const menu_t *m)
{
	return m->open;
}

static frame_t *
top(menu_t *m)
{
	return &m->stack[m->depth - 1];
}

static void
add(menu_t *m, item_id_t id, int arg, const char *fmt, ...) __attribute__((format(printf, 4, 5)));

static void
add(menu_t *m, item_id_t id, int arg, const char *fmt, ...)
{
	if (m->count >= MAX_ITEMS)
	{
		return;
	}
	item_t *it = &m->items[m->count++];
	it->id = id;
	it->arg = arg;
	va_list args;
	va_start(args, fmt);
	(void)vsnprintf(it->label, sizeof it->label, fmt, args);
	va_end(args);
}

static const char *
on_off(bool v)
{
	return v ? "On" : "Off";
}

// ---- opening and closing ------------------------------------------------------------------------------------

static void
push(menu_t *m, page_t page, int arg)
{
	if (m->depth < MAX_DEPTH)
	{
		m->stack[m->depth++] = (frame_t){page, 0, arg};
	}
	m->dirty = true;
	m->scroll = 0;
	thumb_clear(m);
}

static void
build_items(menu_t *m, const app_t *app);

void
menu_open(menu_t *m, app_t *app)
{
	m->open = true;
	m->depth = 1;
	m->stack[0] = (frame_t){PG_MAIN, 0, 0};
	m->capture = -1;
	m->scroll = 0;
	build_items(m, app);
	m->dirty = false;
}

void
menu_close(menu_t *m, app_t *app)
{
	m->open = false;
	thumb_clear(m);
	if (app->cfg_dirty)
	{
		config_save(&app->cfg);
		app->cfg_dirty = false;
	}
}

// ---- the file browser ---------------------------------------------------------------------------------------

static bool
has_extension(const char *name, const char *ext)
{
	const size_t n = strlen(name);
	const size_t e = strlen(ext);
	return n > e && strcasecmp(name + n - e, ext) == 0;
}

static int
compare_entries(const void *a, const void *b)
{
	const item_t *x = (const item_t *)a;
	const item_t *y = (const item_t *)b;
	const bool dx = x->label[strlen(x->label) - 1] == '/';
	const bool dy = y->label[strlen(y->label) - 1] == '/';
	return dx != dy ? (dx ? -1 : 1) : strcasecmp(x->label, y->label);
}

// Lists `dir` (folders and the files that fit the browse mode) into the items.
static void
browse_dir(menu_t *m, app_t *app, const char *dir)
{
	char real[PATH_MAX];
	if (!path_resolve(dir, real, sizeof real))
	{
#ifdef _WIN32
		snprintf(real, sizeof real, "C:/");
#else
		snprintf(real, sizeof real, "/");
#endif
	}
#ifdef _WIN32
	const bool at_root = real[0] != '\0' && real[1] == ':' && real[2] == '/' && real[3] == '\0';
#else
	const bool at_root = strcmp(real, "/") == 0;
#endif
	DIR *d = opendir(real);
	if (d == NULL)
	{
		toast_show(&app->toast, "cannot open that folder");
		return;
	}
	snprintf(m->dir, sizeof m->dir, "%s", real);
	m->count = 0;
	if (m->browse == BROWSE_PAL)
	{
		add(m, IT_PAL_BUILTIN, 0, "(built-in palette)");
	}
	if (!at_root)
	{
		add(m, IT_BROWSE, 0, "../");
	}
	const int first = m->count;
	const char *ext = m->browse == BROWSE_ROM ? ".nes" : ".pal";
	const struct dirent *e;
	while ((e = readdir(d)) != NULL && m->count < MAX_ITEMS)
	{
		if (e->d_name[0] == '.')
		{
			continue;
		}
		char path[PATH_MAX + 300];
		snprintf(path, sizeof path, "%s/%s", real, e->d_name);
		struct stat st;
		if (stat(path, &st) != 0)
		{
			continue;
		}
		if (S_ISDIR(st.st_mode))
		{
			add(m, IT_BROWSE, 0, "%s/", e->d_name);
		}
		else if (S_ISREG(st.st_mode) && has_extension(e->d_name, ext))
		{
			add(m, IT_BROWSE, 0, "%s", e->d_name);
		}
	}
	(void)closedir(d);
	qsort(m->items + first, (size_t)(m->count - first), sizeof(item_t), compare_entries);
	top(m)->sel = 0;
	m->scroll = 0;
}

static void
browse_start(menu_t *m, app_t *app, browse_t mode, const char *dir)
{
	m->browse = mode;
	push(m, PG_BROWSER, 0);
	browse_dir(m, app, dir[0] != '\0' ? dir : ".");
	m->dirty = false; // the items are the folder's listing
}

void
menu_open_browser(menu_t *m, app_t *app)
{
	menu_open(m, app);
	m->depth = 0;
	m->browse = BROWSE_ROM;
	push(m, PG_BROWSER, 0);
	browse_dir(m, app, app->cfg.last_dir[0] != '\0' ? app->cfg.last_dir : ".");
	m->dirty = false;
}

// ---- building the pages -------------------------------------------------------------------------------------

static const char *const scale_names[SCALE_MODES] = {"Integer", "Fit", "Stretch"};
static const char *const button_names[NUM_BTN] = {"A", "B", "Select", "Start", "Up", "Down", "Left", "Right"};

static void
slot_time(const app_t *app, int slot, char *out, size_t cap)
{
	char path[PATH_CAP + 32];
	struct stat st;
	snprintf(out, cap, "empty");
	if (game_state_path(&app->game, slot, path, sizeof path) && stat(path, &st) == 0)
	{
		const struct tm *tm = localtime(&st.st_mtime);
		if (tm == NULL || strftime(out, cap, "%Y-%m-%d %H:%M", tm) == 0)
		{
			snprintf(out, cap, "saved");
		}
	}
}

static void
build_items(menu_t *m, const app_t *app)
{
	const settings_t *cfg = &app->cfg;
	const bool have_game = app->game.nes != NULL;
	m->count = 0;
	switch (top(m)->page)
	{
	case PG_MAIN:
		if (have_game)
		{
			add(m, IT_RESUME, 0, "Resume");
		}
		add(m, IT_OPEN, 0, "Open ROM...");
		if (access(game_rom_path(), R_OK) == 0)
		{
			add(m, IT_GAME, 0, "Play Hollowdeep");
		}
		add(m, IT_RECENT, 0, "Recent ROMs >");
		if (have_game)
		{
			add(m, IT_STATES, 0, "Save / load state >");
			add(m, IT_RESET, 0, "Reset");
		}
		add(m, IT_VIDEO, 0, "Video >");
		add(m, IT_INPUT, 0, "Input >");
		add(m, IT_AUDIO, 0, "Audio >");
		add(m, IT_GAMEPLAY, 0, "Gameplay >");
		add(m, IT_QUIT, 0, "Quit");
		break;
	case PG_BROWSER:
		break; // the listing is built when a folder is entered
	case PG_RECENT:
		for (int i = 0; i < cfg->recent_count; i++)
		{
			add(m, IT_RECENT_ROM, i, "%s", path_base(cfg->recent[i]));
		}
		if (cfg->recent_count == 0)
		{
			add(m, IT_NONE, 0, "(nothing opened yet)");
		}
		add(m, IT_BACK, 0, "Back");
		break;
	case PG_STATES:
	{
		char when[48];
		slot_time(app, app->slot, when, sizeof when);
		add(m, IT_SLOT, 0, "Slot: < %d >  %s", app->slot, when);
		add(m, IT_SAVE, 0, "Save to this slot");
		add(m, IT_LOAD, 0, "Load from this slot");
		add(m, IT_BACK, 0, "Back");
		break;
	}
	case PG_VIDEO:
		add(m, IT_SCALE, 0, "Scaling: < %s >", scale_names[cfg->scale_mode]);
		add(m, IT_PAR, 0, "Pixel aspect: < %s >", cfg->par87 ? "8:7 (TV)" : "square");
		add(m, IT_CROP_TB, 0, "Hide top and bottom 8 lines: < %s >", on_off(cfg->crop_tb));
		add(m, IT_CROP_LR, 0, "Hide left and right 8 columns: < %s >", on_off(cfg->crop_lr));
		add(m, IT_CRT, 0, "CRT shader: < %s >", on_off(cfg->crt));
		add(m, IT_CRT_CURVE, 0, "CRT curved glass: < %s >", on_off(cfg->crt_curve));
		add(m, IT_SMOOTH, 0, "Smooth filter: < %s >", on_off(cfg->smooth));
		add(m, IT_INTRO, 0, "Boot intro: < %s >", on_off(cfg->intro));
		add(m, IT_PALETTE, 0, "Palette: %s", cfg->palette[0] != '\0' ? path_base(cfg->palette) : "built-in");
		add(m, IT_BACK, 0, "Back");
		break;
	case PG_INPUT:
		add(m, IT_PLAYER, 0, "Player 1 >");
		add(m, IT_PLAYER, 1, "Player 2 >");
		add(m, IT_DEFAULTS, 0, "Reset all bindings to defaults");
		add(m, IT_BACK, 0, "Back");
		break;
	case PG_BINDINGS:
	{
		const int p = top(m)->arg;
		for (int b = 0; b < NUM_BTN; b++)
		{
			if (m->capture == b)
			{
				add(m, IT_BINDING, b, "%s: press a key or a pad button (Esc cancels)", button_names[b]);
			}
			else
			{
				add(m, IT_BINDING, b, "%s:   key %s   pad %s", button_names[b], key_name(cfg->key[p][b]),
					pad_button_name(cfg->pad[p][b]));
			}
		}
		add(m, IT_BACK, 0, "Back");
		break;
	}
	case PG_AUDIO:
		add(m, IT_VOLUME, 0, "Volume: < %d / 10 >", cfg->volume);
		add(m, IT_MUTE, 0, "Mute: < %s >", on_off(cfg->mute));
		add(m, IT_BACK, 0, "Back");
		break;
	case PG_GAMEPLAY:
		add(m, IT_FF_SPEED, 0, "Fast-forward speed: < x%d >", cfg->ff_speed);
		add(m, IT_REWIND, 0, "Rewind (about 10 s, costs memory): < %s >", on_off(cfg->rewind));
		add(m, IT_BACK, 0, "Back");
		break;
	}
	if (top(m)->sel >= m->count)
	{
		top(m)->sel = m->count > 0 ? m->count - 1 : 0;
	}
}

static const char *
page_title(const menu_t *m)
{
	switch (m->stack[m->depth - 1].page)
	{
	case PG_MAIN:
		return "vanes";
	case PG_BROWSER:
		return m->browse == BROWSE_ROM ? "Open ROM" : "Choose a palette (.pal)";
	case PG_RECENT:
		return "Recent ROMs";
	case PG_STATES:
		return "Save states";
	case PG_VIDEO:
		return "Video";
	case PG_INPUT:
		return "Input";
	case PG_BINDINGS:
		return m->stack[m->depth - 1].arg == 0 ? "Player 1 bindings" : "Player 2 bindings";
	case PG_AUDIO:
		return "Audio";
	case PG_GAMEPLAY:
		return "Gameplay";
	}
	return "";
}

// ---- input ----------------------------------------------------------------------------------------------------

// The left stick as four buttons: true on the frame it crosses the threshold.
static bool
stick_edge(int axis, float sign, bool *was)
{
	bool now = false;
	for (int i = 0; i < 4; i++)
	{
		now = now || (IsGamepadAvailable(i) && GetGamepadAxisMovement(i, axis) * sign > 0.6f);
	}
	const bool edge = now && !*was;
	*was = now;
	return edge;
}

static nav_t
read_nav(void)
{
	static bool sx_left, sx_right, sy_up, sy_down;
	nav_t n;
	n.up = IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP) || input_pad_pressed(GAMEPAD_BUTTON_LEFT_FACE_UP);
	n.down = IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN) || input_pad_pressed(GAMEPAD_BUTTON_LEFT_FACE_DOWN);
	n.left = IsKeyPressed(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT) || input_pad_pressed(GAMEPAD_BUTTON_LEFT_FACE_LEFT);
	n.right =
		IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT) || input_pad_pressed(GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
	n.ok = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) ||
		   input_pad_pressed(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) || input_pad_pressed(GAMEPAD_BUTTON_MIDDLE_RIGHT);
	n.back = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE) ||
			 input_pad_pressed(GAMEPAD_BUTTON_RIGHT_FACE_DOWN) || input_pad_pressed(GAMEPAD_BUTTON_MIDDLE);
	n.page_up = IsKeyPressed(KEY_PAGE_UP);
	n.page_down = IsKeyPressed(KEY_PAGE_DOWN);
	n.up = stick_edge(GAMEPAD_AXIS_LEFT_Y, -1.0f, &sy_up) || n.up;
	n.down = stick_edge(GAMEPAD_AXIS_LEFT_Y, 1.0f, &sy_down) || n.down;
	n.left = stick_edge(GAMEPAD_AXIS_LEFT_X, -1.0f, &sx_left) || n.left;
	n.right = stick_edge(GAMEPAD_AXIS_LEFT_X, 1.0f, &sx_right) || n.right;
	return n;
}

static int
visible_rows(void)
{
	const int fs = ui_px();
	const int rows = (GetScreenHeight() - 10 * fs) / (fs * 3 / 2);
	return rows < 1 ? 1 : rows;
}

static int
cycle(int value, int count, int dir)
{
	return ((value + dir) % count + count) % count;
}

static void
go_back(menu_t *m, app_t *app)
{
	if (m->depth <= 1)
	{
		menu_close(m, app);
		return;
	}
	m->depth--;
	m->dirty = true;
	m->scroll = 0;
	m->capture = -1;
	thumb_clear(m);
}

static void
open_browser_item(menu_t *m, app_t *app, const item_t *it)
{
	char path[PATH_CAP + 300];
	if (it->label[strlen(it->label) - 1] == '/')
	{
		snprintf(path, sizeof path, "%s/%s", m->dir, it->label);
		browse_dir(m, app, path);
		return;
	}
	snprintf(path, sizeof path, "%s/%s", m->dir, it->label);
	if (m->browse == BROWSE_ROM)
	{
		if (game_open(app, path))
		{
			app->paused = false;
			menu_close(m, app);
		}
		return;
	}
	if (video_set_palette(path))
	{
		snprintf(app->cfg.palette, sizeof app->cfg.palette, "%.4095s", path);
		app->cfg_dirty = true;
		go_back(m, app);
	}
	else
	{
		toast_show(&app->toast, "not a palette (192 or 1536 bytes)");
	}
}

// Enter (dir 0), or left/right (dir -1, +1) on the selected item.
static void
activate(menu_t *m, app_t *app, const item_t *it, int dir)
{
	settings_t *cfg = &app->cfg;
	const int step = dir == 0 ? 1 : dir;
	const bool enter = dir == 0;
	m->dirty = it->id != IT_BROWSE; // a folder listing is not rebuilt from the settings
	switch (it->id)
	{
	case IT_NONE:
		break;
	case IT_BACK:
		if (enter)
		{
			go_back(m, app);
		}
		break;
	case IT_RESUME:
		if (enter)
		{
			menu_close(m, app);
		}
		break;
	case IT_OPEN:
		if (enter)
		{
			browse_start(m, app, BROWSE_ROM, cfg->last_dir);
		}
		break;
	case IT_GAME:
		if (enter && game_open(app, game_rom_path()))
		{
			app->paused = false;
			menu_close(m, app);
		}
		break;
	case IT_RECENT:
	case IT_STATES:
	case IT_VIDEO:
	case IT_INPUT:
	case IT_AUDIO:
	case IT_GAMEPLAY:
	{
		static const struct
		{
			item_id_t id;
			page_t page;
		} pages[] = {{IT_RECENT, PG_RECENT}, {IT_STATES, PG_STATES}, {IT_VIDEO, PG_VIDEO},
					 {IT_INPUT, PG_INPUT},	 {IT_AUDIO, PG_AUDIO},	 {IT_GAMEPLAY, PG_GAMEPLAY}};
		for (size_t i = 0; enter && i < sizeof pages / sizeof pages[0]; i++)
		{
			if (pages[i].id == it->id)
			{
				push(m, pages[i].page, 0);
			}
		}
		break;
	}
	case IT_RESET:
		if (enter)
		{
			nes_reset(app->game.nes);
			rewind_reset(&app->rewind);
			toast_show(&app->toast, "reset");
			menu_close(m, app);
		}
		break;
	case IT_QUIT:
		if (enter)
		{
			app->quit = true;
		}
		break;
	case IT_BROWSE:
		if (enter)
		{
			open_browser_item(m, app, it);
		}
		break;
	case IT_PAL_BUILTIN:
		if (enter)
		{
			(void)video_set_palette("");
			cfg->palette[0] = '\0';
			app->cfg_dirty = true;
			go_back(m, app);
		}
		break;
	case IT_RECENT_ROM:
		if (enter && game_open(app, cfg->recent[it->arg]))
		{
			app->paused = false;
			menu_close(m, app);
		}
		break;
	case IT_SLOT:
		app->slot = cycle(app->slot, MAX_SLOT + 1, step);
		break;
	case IT_SAVE:
	case IT_LOAD:
		if (enter)
		{
			// Save needs the picture, which the main loop owns: ask it to do the save after the menu closes.
			app->pending_state = it->id == IT_SAVE ? STATE_SAVE : STATE_LOAD;
			menu_close(m, app);
		}
		break;
	case IT_SCALE:
		cfg->scale_mode = cycle(cfg->scale_mode, SCALE_MODES, step);
		app->cfg_dirty = true;
		break;
	case IT_PAR:
		cfg->par87 = !cfg->par87;
		app->cfg_dirty = true;
		break;
	case IT_CROP_TB:
		cfg->crop_tb = !cfg->crop_tb;
		app->cfg_dirty = true;
		break;
	case IT_CROP_LR:
		cfg->crop_lr = !cfg->crop_lr;
		app->cfg_dirty = true;
		break;
	case IT_CRT:
		cfg->crt = !cfg->crt;
		app->cfg_dirty = true;
		break;
	case IT_CRT_CURVE:
		cfg->crt_curve = !cfg->crt_curve;
		app->cfg_dirty = true;
		break;
	case IT_INTRO:
		cfg->intro = !cfg->intro;
		app->cfg_dirty = true;
		break;
	case IT_SMOOTH:
		cfg->smooth = !cfg->smooth;
		app->cfg_dirty = true;
		break;
	case IT_PALETTE:
		if (enter)
		{
			char start_dir[PATH_CAP];
			if (cfg->palette[0] != '\0')
			{
				path_dir(cfg->palette, start_dir, sizeof start_dir);
			}
			else
			{
				snprintf(start_dir, sizeof start_dir, "%s", cfg->last_dir);
			}
			browse_start(m, app, BROWSE_PAL, start_dir);
		}
		break;
	case IT_PLAYER:
		if (enter)
		{
			push(m, PG_BINDINGS, it->arg);
		}
		break;
	case IT_DEFAULTS:
		if (enter)
		{
			settings_t fresh;
			config_defaults(&fresh);
			memcpy(cfg->key, fresh.key, sizeof cfg->key);
			memcpy(cfg->pad, fresh.pad, sizeof cfg->pad);
			app->cfg_dirty = true;
			toast_show(&app->toast, "bindings reset");
		}
		break;
	case IT_BINDING:
		if (enter)
		{
			while (GetKeyPressed() != 0)
			{
			}
			m->capture = it->arg;
		}
		break;
	case IT_VOLUME:
		cfg->volume = clamp_int_to(cfg->volume + step, 0, 10);
		cfg->mute = false;
		audio_set_volume(cfg);
		app->cfg_dirty = true;
		break;
	case IT_MUTE:
		cfg->mute = !cfg->mute;
		audio_set_volume(cfg);
		app->cfg_dirty = true;
		break;
	case IT_FF_SPEED:
		cfg->ff_speed = clamp_int_to(cfg->ff_speed + step, FF_MIN, FF_MAX);
		app->cfg_dirty = true;
		break;
	case IT_REWIND:
		cfg->rewind = !cfg->rewind;
		if (app->game.nes != NULL)
		{
			rewind_init(&app->rewind, app->game.nes, cfg->rewind);
		}
		app->cfg_dirty = true;
		break;
	}
}

// Keys the main loop already uses; binding one to a button would fire both.
static bool
key_is_reserved(int key)
{
	static const int reserved[] = {KEY_P,  KEY_R,	KEY_O,	 KEY_F3,		KEY_F5,			  KEY_F8,
								   KEY_F9, KEY_F11, KEY_TAB, KEY_BACKSPACE, KEY_LEFT_BRACKET, KEY_RIGHT_BRACKET};
	for (size_t i = 0; i < sizeof reserved / sizeof reserved[0]; i++)
	{
		if (reserved[i] == key)
		{
			return true;
		}
	}
	return false;
}

static void
update_capture(menu_t *m, app_t *app)
{
	const int player = top(m)->arg;
	const int key = GetKeyPressed();
	const int button = GetGamepadButtonPressed();
	if (key == KEY_ESCAPE)
	{
		m->capture = -1;
	}
	else if (key != 0 && key_is_reserved(key))
	{
		toast_show(&app->toast, "that key is used by the emulator");
	}
	else if (key != 0)
	{
		app->cfg.key[player][m->capture] = key;
		app->cfg_dirty = true;
		m->capture = -1;
	}
	else if (button > 0)
	{
		app->cfg.pad[player][m->capture] = button;
		app->cfg_dirty = true;
		m->capture = -1;
	}
	m->dirty = true;
}

static void
update_thumb(menu_t *m, const app_t *app)
{
	if (top(m)->page != PG_STATES)
	{
		return;
	}
	if (m->thumb_slot == app->slot)
	{
		return;
	}
	thumb_clear(m);
	char path[PATH_CAP + 40];
	if (game_thumb_path(&app->game, app->slot, path, sizeof path) && FileExists(path))
	{
		m->thumb = LoadTexture(path);
		m->thumb_slot = app->slot;
		return;
	}
	m->thumb_slot = -1;
}

void
menu_update(menu_t *m, app_t *app)
{
	if (m->dirty)
	{
		if (top(m)->page != PG_BROWSER)
		{
			build_items(m, app);
		}
		m->dirty = false;
	}
	if (m->capture >= 0)
	{
		update_capture(m, app);
		return;
	}
	const nav_t nav = read_nav();
	frame_t *f = top(m);
	const int rows = visible_rows();
	if (nav.up && m->count > 0)
	{
		f->sel = cycle(f->sel, m->count, -1);
	}
	if (nav.down && m->count > 0)
	{
		f->sel = cycle(f->sel, m->count, 1);
	}
	if (nav.page_up)
	{
		f->sel = f->sel - rows < 0 ? 0 : f->sel - rows;
	}
	if (nav.page_down && m->count > 0)
	{
		f->sel = f->sel + rows >= m->count ? m->count - 1 : f->sel + rows;
	}
	if (nav.back)
	{
		go_back(m, app);
		return;
	}
	if (m->count > 0)
	{
		const item_t it = m->items[f->sel]; // a copy: activating may rebuild the list
		if (nav.ok)
		{
			activate(m, app, &it, 0);
		}
		else if (nav.left || nav.right)
		{
			activate(m, app, &it, nav.left ? -1 : 1);
		}
	}
	if (!m->open)
	{
		return;
	}
	f = top(m);
	if (f->sel < m->scroll)
	{
		m->scroll = f->sel;
	}
	if (f->sel >= m->scroll + rows)
	{
		m->scroll = f->sel - rows + 1;
	}
	update_thumb(m, app);
}

// ---- drawing --------------------------------------------------------------------------------------------------

// Fits the end of a long path into `maxw` pixels, as "...tail".
static void
fit_tail(const char *text, int fs, int maxw, char *out, size_t cap)
{
	const char *p = text;
	while (*p != '\0' && ui_measure(p, fs, false) + (p == text ? 0 : ui_measure("...", fs, false)) > maxw)
	{
		p++;
	}
	snprintf(out, cap, "%s%s", p == text ? "" : "...", p);
}

void
menu_draw(menu_t *m, const app_t *app)
{
	const int w = GetScreenWidth();
	const int h = GetScreenHeight();
	const int fs = ui_px();
	const int row = fs * 3 / 2;
	const int pad = fs;
	DrawRectangle(0, 0, w, h, Fade((Color){8, 9, 14, 255}, 0.86f));

	if (top(m)->page == PG_BROWSER)
	{
		char tail[PATH_CAP];
		fit_tail(m->dir, fs, w - 2 * pad, tail, sizeof tail);
		ui_text(page_title(m), pad, pad, fs * 3 / 2, UI_TEXT, true);
		ui_text(tail, pad, pad + row + fs / 2, fs, UI_DIM, false);
	}
	else
	{
		ui_text(page_title(m), pad, pad, fs * 3 / 2, UI_TEXT, true);
	}

	const int rows = visible_rows();
	const int y0 = pad + 3 * row;
	const bool states = top(m)->page == PG_STATES;
	const int list_w = states ? w / 2 : w - 2 * pad;
	for (int i = 0; i < rows && m->scroll + i < m->count; i++)
	{
		const int idx = m->scroll + i;
		const bool sel = idx == top(m)->sel;
		const int y = y0 + i * row;
		if (sel)
		{
			ui_panel(pad / 2, y - fs / 4, list_w + pad, row, Fade(UI_ACCENT, 0.22f));
			DrawRectangle(pad / 2, y - fs / 4 + row / 5, fs / 6, row - 2 * (row / 5), UI_ACCENT);
		}
		char text[LABEL_CAP];
		fit_tail(m->items[idx].label, fs, list_w - fs, text, sizeof text);
		ui_text(text, pad + fs / 3, y, fs, sel ? UI_TEXT : UI_DIM, sel);
	}
	if (m->scroll + rows < m->count)
	{
		ui_text("\xE2\x80\xA6", pad + fs / 3, y0 + rows * row, fs, UI_FAINT, false);
	}

	if (states)
	{
		const int tx = w / 2 + pad;
		const int tw = w - tx - pad;
		const int th = tw * NES_SCREEN_H / NES_SCREEN_W;
		ui_panel(tx, y0, tw, th, Fade(UI_PANEL, 0.9f));
		if (m->thumb_slot == app->slot)
		{
			DrawTexturePro(m->thumb, (Rectangle){0, 0, (float)m->thumb.width, (float)m->thumb.height},
						   (Rectangle){(float)tx, (float)y0, (float)tw, (float)th}, (Vector2){0, 0}, 0, WHITE);
		}
		else
		{
			ui_text("no picture", tx + fs, y0 + th / 2 - fs / 2, fs, UI_FAINT, false);
		}
	}

	// The bottom lines: how to drive the menu, and on the first page the keys of the game itself.
	const settings_t *cfg = &app->cfg;
	char keys[256];
	snprintf(keys, sizeof keys,
			 "Pad 1:  A %s   B %s   Start %s   Select %s        R reset   P pause   F5 / F9 save / load   [ ] slot",
			 key_name(cfg->key[0][0]), key_name(cfg->key[0][1]), key_name(cfg->key[0][3]), key_name(cfg->key[0][2]));
	char keys2[256];
	snprintf(keys2, sizeof keys2,
			 "Tab fast-forward   Backspace rewind   F3 speed   F11 fullscreen   F8 screenshot   O open");
	const int small = fs * 5 / 6;
	if (top(m)->page == PG_MAIN)
	{
		ui_text(keys, pad, h - 5 * fs, small, UI_DIM, false);
		ui_text(keys2, pad, h - 5 * fs + row, small, UI_DIM, false);
	}
	ui_text("Up / Down  move      Enter  select      Left / Right  change      Esc  back", pad, h - 2 * fs, small,
			UI_FAINT, false);
}
