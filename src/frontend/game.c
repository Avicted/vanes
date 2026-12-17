// vanes frontend: the game in the window, its battery save and its save state.
#include "fe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

bool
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

void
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

void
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
