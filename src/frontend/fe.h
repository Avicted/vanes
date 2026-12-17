// vanes frontend: what the raylib program's files share. The core never includes this.
#ifndef FE_H
#define FE_H

#include "nes.h"

#include <raylib.h>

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

// video.c: the picture, the toast and centred text.
void
toast_show(toast_t *toast, const char *text);

void
draw_toast(toast_t *toast);

void
draw_centered(const char *text, int size, int y, Color color);

// Converts the PPU's palette indices to the RGBA buffer and uploads it.
void
update_picture(const nes_t *nes, uint8_t *rgba, Texture2D tex);

// Draws the texture at the largest whole multiple that fits the window, centred.
void
draw_picture(Texture2D tex);

// input.c: the keyboard and the first connected gamepad as NES buttons.
uint8_t
input_buttons(void);

// game.c: opening and closing ROMs, battery saves and save states.
void
game_close(game_t *game);

// Loads a ROM into `game`, replacing what was there. On failure the old game stays.
bool
game_open(game_t *game, const char *path, toast_t *toast);

void
state_save(game_t *game, toast_t *toast);

void
state_load(game_t *game, toast_t *toast);

#endif
