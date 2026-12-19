// vanes frontend: what the raylib program's files share. The core never includes this.
#ifndef FE_H
#define FE_H

#include "nes.h"

#include <raylib.h>

#define PATH_CAP   4096
#define MAX_RECENT 10
#define NUM_BTN	   8 // the NES buttons in bit order: A B Select Start Up Down Left Right
#define MAX_SLOT   9 // save state slots 0..9
#define FF_MIN	   2
#define FF_MAX	   8

// A request from the menu that the main loop carries out once the menu is closed (the save needs the picture).
typedef enum
{
	STATE_NONE,
	STATE_SAVE,
	STATE_LOAD
} state_req_t;

static inline int
clamp_int_to(int value, int lo, int hi)
{
	return value < lo ? lo : value > hi ? hi : value;
}

enum
{
	SCALE_INTEGER,
	SCALE_FIT,
	SCALE_STRETCH,
	SCALE_MODES
};

// Everything the user can change; config.c reads and writes it as vanes.ini.
typedef struct settings_s
{
	int scale_mode;
	bool par87;				// 8:7 pixel aspect ratio, like a TV
	bool crop_tb;			// hide the top and bottom 8 lines (overscan)
	bool crop_lr;			// hide the left and right 8 columns
	bool crt;				// CRT shader
	bool crt_curve;			// curved glass in the CRT shader
	bool smooth;			// bilinear instead of nearest-neighbour
	bool intro;				// the boot intro at start-up
	char palette[PATH_CAP]; // a .pal file; empty is the built-in palette
	int volume;				// 0..10
	bool mute;
	int ff_speed; // frames per displayed frame while fast-forwarding
	bool rewind;
	int key[2][NUM_BTN]; // raylib key codes per player and button
	int pad[2][NUM_BTN]; // raylib gamepad buttons
	char last_dir[PATH_CAP];
	char shots_dir[PATH_CAP];
	char recent[MAX_RECENT][PATH_CAP];
	int recent_count;
} settings_t;

// The game in the window: the console and the files that belong to it.
typedef struct game_s
{
	nes_t *nes;
	char rom[PATH_CAP];
	char sav[PATH_CAP + 16];
	char name[256];
	bool have_sav;
} game_t;

// A message drawn over the picture for a couple of seconds.
typedef struct toast_s
{
	char text[96];
	int frames;
} toast_t;

// Past states of the running game, taken every other frame, so Backspace can run time backwards.
typedef struct rewind_s
{
	uint8_t *buf; // `cap` states of `size` bytes, used as a ring
	size_t size;
	int cap;
	int head; // next slot to write
	int count;
	int tick;
} rewind_t;

// Everything the frontend's pieces share.
typedef struct app_s
{
	game_t game;
	toast_t toast;
	settings_t cfg;
	rewind_t rewind;
	bool cfg_dirty;
	bool paused;
	bool quit;
	bool show_fps;
	int slot;
	state_req_t pending_state;
} app_t;

// config.c
void
config_defaults(settings_t *cfg);

// Defaults, then whatever vanes.ini says. A missing or damaged file is not an error.
void
config_load(settings_t *cfg);

void
config_save(const settings_t *cfg);

// Puts `path` first in the recent list.
void
config_add_recent(settings_t *cfg, const char *path);

// ui.c: text, panels and the toast, set in Inter.
void
toast_show(toast_t *toast, const char *text);

void
draw_toast(toast_t *toast);

void
draw_centered(const char *text, int size, int y, Color color, bool bold);

#define UI_PANEL  ((Color){16, 18, 26, 224})
#define UI_ACCENT ((Color){92, 156, 255, 255})
#define UI_TEXT	  ((Color){236, 239, 246, 255})
#define UI_DIM	  ((Color){150, 158, 176, 255})
#define UI_FAINT  ((Color){104, 112, 130, 255})

// A text size that follows the window height.
int
ui_px(void);

void
ui_text(const char *text, int x, int y, int px, Color color, bool bold);

int
ui_measure(const char *text, int px, bool bold);

// A rounded translucent rectangle.
void
ui_panel(int x, int y, int w, int h, Color color);

void
ui_close(void);

// video.c: the picture.
void
video_init(void);

void
video_close(void);

// (Re)builds the colour table from the built-in palette or the .pal file in the settings; false if the file is bad.
bool
video_set_palette(const char *path);

// Uploads an RGBA picture to the texture (the intro draws its own).
void
video_upload(const uint8_t *rgba, Texture2D tex);

// Converts the PPU's palette indices to the RGBA buffer and uploads it.
void
update_picture(const nes_t *nes, uint8_t *rgba, Texture2D tex);

// Draws the texture into the window by the scale, aspect, crop, filter and shader settings.
void
draw_picture(Texture2D tex, const settings_t *cfg);

// audio.c: the sound card. The picture sets the pace; the sound follows it.
bool
audio_init(const settings_t *cfg);

void
audio_set_volume(const settings_t *cfg);

void
audio_close(void);

// Moves the frame the console just ran into the sound card's buffer.
void
audio_feed(nes_t *nes);

// Samples waiting in the buffer, and how many were missing when the sound card asked (the F3 overlay).
void
audio_stats(unsigned *fill, unsigned *underruns);

// Queues raw samples (the intro chime) for playback.
void
audio_play(const int16_t *samples, size_t n);

// Throws the console's pending samples away (fast-forward, rewind).
void
audio_discard(nes_t *nes);

// input.c: the keyboard and gamepads as NES buttons for a player (0 or 1).
// Whether any connected gamepad has `button` down, or went down this frame.
bool
input_pad_down(int button);

bool
input_pad_pressed(int button);

uint8_t
input_buttons(const settings_t *cfg, int player);

const char *
key_name(int key);

const char *
pad_button_name(int button);

// game.c: opening and closing ROMs, battery saves and save states.
// The file name of `path`, and (copied into `out`) its folder: "." with no slash, "/" for the root.
const char *
path_base(const char *path);

void
path_dir(const char *path, char *out, size_t cap);

bool
path_resolve(const char *path, char *out, size_t cap);

// The Hollowdeep ROM that ships with the program, or where `make game` builds it.
const char *
game_rom_path(void);

void
game_close(game_t *game);

// Loads a ROM into `app->game`, replacing what was there. On failure the old game stays.
bool
game_open(app_t *app, const char *path);

// Slot paths; false when there is no game or the path does not fit.
bool
game_state_path(const game_t *game, int slot, char *out, size_t cap);

// The picture saved next to a state.
bool
game_thumb_path(const game_t *game, int slot, char *out, size_t cap);

void
state_save(app_t *app, const Image *picture);

void
state_load(app_t *app);

void
rewind_reset(rewind_t *rw);

void
rewind_free(rewind_t *rw);

// Sizes the ring for a console (no ring, and no memory used, when `enabled` is false).
void
rewind_init(rewind_t *rw, const nes_t *nes, bool enabled);

// Records the machine every other frame.
void
rewind_push(rewind_t *rw, const nes_t *nes);

// Goes back one step; false when there is nothing older.
bool
rewind_pop(rewind_t *rw, nes_t *nes);

// intro.c: the boot logo, drawn at NES resolution and shown through the same picture path as a game.
typedef struct intro_s
{
	int frame;
} intro_t;

#define INTRO_FRAMES 200

// Draws frame `intro->frame` into the RGBA picture and queues that frame's share of the chime; false once over.
bool
intro_step(intro_t *intro, uint8_t *rgba);

// menu.c: the overlay.
typedef struct menu_s menu_t;

menu_t *
menu_create(void);

void
menu_destroy(menu_t *menu);

bool
menu_is_open(const menu_t *menu);

void
menu_open(menu_t *menu, app_t *app);

// The file browser straight away (the O key).
void
menu_open_browser(menu_t *menu, app_t *app);

void
menu_close(menu_t *menu, app_t *app);

// Reads input and runs what the user picked. Call once per frame while the menu is open.
void
menu_update(menu_t *menu, app_t *app);

void
menu_draw(menu_t *menu, const app_t *app);

#endif
