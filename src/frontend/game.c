// vanes frontend: the game in the window, its battery save, its save states and the rewind ring.
#include "fe.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REWIND_STATES 300 // every other frame: about 10 seconds

const char *
path_base(const char *path)
{
	const char *slash = strrchr(path, '/');
	return slash != NULL ? slash + 1 : path;
}

void
path_dir(const char *path, char *out, size_t cap)
{
	const char *slash = strrchr(path, '/');
	if (slash == NULL)
	{
		snprintf(out, cap, ".");
	}
	else if (slash == path)
	{
		snprintf(out, cap, "/");
	}
	else
	{
		snprintf(out, cap, "%.*s", (int)(slash - path), path);
	}
}

// "dir/Game (USA).nes" -> "Game (USA)"
static void
rom_title(const char *path, char *out, size_t cap)
{
	snprintf(out, cap, "%.255s", path_base(path));
	char *dot = strrchr(out, '.');
	if (dot && dot != out)
	{
		*dot = '\0';
	}
}

// Writes the battery save, then frees the console.
void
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

void
rewind_reset(rewind_t *rw)
{
	rw->head = 0;
	rw->count = 0;
	rw->tick = 0;
}

void
rewind_free(rewind_t *rw)
{
	free(rw->buf);
	rw->buf = NULL;
	rw->cap = 0;
}

// Sizes the ring for the game that was just opened (no ring when rewind is off or memory is short).
void
rewind_init(rewind_t *rw, const nes_t *nes, bool enabled)
{
	rewind_free(rw);
	rw->size = nes_state_size(nes);
	if (enabled)
	{
		rw->buf = (uint8_t *)malloc(rw->size * REWIND_STATES);
		rw->cap = rw->buf != NULL ? REWIND_STATES : 0;
	}
	rewind_reset(rw);
}

void
rewind_push(rewind_t *rw, const nes_t *nes)
{
	if (rw->cap == 0 || (++rw->tick & 1) != 0)
	{
		return;
	}
	size_t len = 0;
	if (nes_save_state_into(nes, rw->buf + (size_t)rw->head * rw->size, rw->size, &len) != NES_OK)
	{
		return;
	}
	rw->head = (rw->head + 1) % rw->cap;
	rw->count = rw->count < rw->cap ? rw->count + 1 : rw->cap;
}

bool
rewind_pop(rewind_t *rw, nes_t *nes)
{
	if (rw->count == 0)
	{
		return false;
	}
	const int at = (rw->head + rw->cap - 1) % rw->cap;
	if (nes_load_state(nes, rw->buf + (size_t)at * rw->size, rw->size) != NES_OK)
	{
		return false;
	}
	rw->head = at;
	rw->count--;
	return true;
}

bool
game_open(app_t *app, const char *path)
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
		toast_show(&app->toast, text);
		return false;
	}
	game_t *game = &app->game;
	game_close(game);
	game->nes = nes;
	// An absolute path keeps the recent list and the save files right when the working directory changes.
	char full[PATH_MAX];
	snprintf(game->rom, sizeof game->rom, "%s", realpath(path, full) != NULL ? full : path);
	rom_title(game->rom, game->name, sizeof game->name);
	game->have_sav = nes_save_path(game->rom, game->sav, sizeof game->sav);
	if (game->have_sav && nes_load_save(nes, game->sav) != NES_OK)
	{
		fprintf(stderr, "%s: ignoring a save file of the wrong size\n", game->sav);
	}
	rewind_init(&app->rewind, nes, app->cfg.rewind);

	config_add_recent(&app->cfg, game->rom);
	path_dir(game->rom, app->cfg.last_dir, sizeof app->cfg.last_dir);
	app->cfg_dirty = true;
	return true;
}

bool
game_state_path(const game_t *game, int slot, char *out, size_t cap)
{
	return game->nes != NULL && nes_state_path(game->rom, slot, out, cap);
}

bool
game_thumb_path(const game_t *game, int slot, char *out, size_t cap)
{
	char state[PATH_CAP + 32];
	if (!game_state_path(game, slot, state, sizeof state))
	{
		return false;
	}
	const int n = snprintf(out, cap, "%s.png", state);
	return n > 0 && (size_t)n < cap;
}

void
state_save(app_t *app, const Image *picture)
{
	char path[PATH_CAP + 32];
	uint8_t *blob = NULL;
	size_t len = 0;
	if (!game_state_path(&app->game, app->slot, path, sizeof path) ||
		nes_save_state(app->game.nes, &blob, &len) != NES_OK)
	{
		toast_show(&app->toast, "cannot save state");
		return;
	}
	char text[64];
	if (nes_write_file(path, blob, len) == NES_OK)
	{
		snprintf(text, sizeof text, "state saved (slot %d)", app->slot);
		char thumb[PATH_CAP + 40];
		if (game_thumb_path(&app->game, app->slot, thumb, sizeof thumb)) // the picture the menu shows
		{
			(void)ExportImage(*picture, thumb);
		}
	}
	else
	{
		snprintf(text, sizeof text, "cannot write state file");
	}
	toast_show(&app->toast, text);
	free(blob);
}

void
state_load(app_t *app)
{
	char path[PATH_CAP + 32];
	nes_bytes_t file = VA_VEC_INIT;
	nes_err_t err = game_state_path(&app->game, app->slot, path, sizeof path) ? nes_read_file(path, &file) : NES_ERR_IO;
	if (err == NES_OK)
	{
		err = nes_load_state(app->game.nes, file.data, file.len);
	}
	VA_VEC_DESTROY(&file);
	char text[64];
	if (err == NES_OK)
	{
		rewind_reset(&app->rewind);
		snprintf(text, sizeof text, "state loaded (slot %d)", app->slot);
	}
	else
	{
		snprintf(text, sizeof text, "%s", err == NES_ERR_IO ? "no saved state in this slot" : "state does not match");
	}
	toast_show(&app->toast, text);
}
