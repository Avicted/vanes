// vanes frontend: the settings file, $XDG_CONFIG_HOME/vanes/vanes.ini (or ~/.config/vanes/vanes.ini).
// Plain `key = value` lines; unknown keys and damaged lines are skipped.
#include "fe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const int default_keys[2][NUM_BTN] = {
	{KEY_X, KEY_Z, KEY_RIGHT_SHIFT, KEY_ENTER, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT},
	{KEY_H, KEY_G, KEY_T, KEY_Y, KEY_W, KEY_S, KEY_A, KEY_D},
};

static const int default_pads[NUM_BTN] = {
	GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, GAMEPAD_BUTTON_RIGHT_FACE_DOWN, GAMEPAD_BUTTON_MIDDLE_LEFT,
	GAMEPAD_BUTTON_MIDDLE_RIGHT,	 GAMEPAD_BUTTON_LEFT_FACE_UP,	 GAMEPAD_BUTTON_LEFT_FACE_DOWN,
	GAMEPAD_BUTTON_LEFT_FACE_LEFT,	 GAMEPAD_BUTTON_LEFT_FACE_RIGHT,
};

void
config_defaults(settings_t *cfg)
{
	memset(cfg, 0, sizeof *cfg);
	cfg->scale_mode = SCALE_INTEGER;
	cfg->crop_tb = true;
	cfg->crt_curve = true;
	cfg->intro = true;
	cfg->volume = 10;
	cfg->ff_speed = 4;
	cfg->rewind = true;
	memcpy(cfg->key, default_keys, sizeof cfg->key);
	for (int p = 0; p < 2; p++)
	{
		memcpy(cfg->pad[p], default_pads, sizeof cfg->pad[p]);
	}
}

static void
mkdir_one(const char *path)
{
#ifdef _WIN32
	(void)mkdir(path);
#else
	(void)mkdir(path, 0755);
#endif
}

static bool
config_path(char *out, size_t cap, bool make_dir)
{
	const char *xdg = getenv("XDG_CONFIG_HOME");
	const char *home = getenv("HOME");
	char dir[PATH_CAP];
	const char *appdata = NULL;
#ifdef _WIN32
	appdata = getenv("APPDATA");
#endif
	if (appdata != NULL && appdata[0] != '\0')
	{
		snprintf(dir, sizeof dir, "%s", appdata);
	}
	else if (xdg != NULL && xdg[0] == '/')
	{
		snprintf(dir, sizeof dir, "%s", xdg);
	}
	else if (home != NULL && home[0] != '\0')
	{
		snprintf(dir, sizeof dir, "%s/.config", home);
	}
	else
	{
		return false;
	}
	char sub[PATH_CAP + 8];
	snprintf(sub, sizeof sub, "%s/vanes", dir);
	if (make_dir)
	{
		mkdir_one(dir);
		mkdir_one(sub);
	}
	const int n = snprintf(out, cap, "%s/vanes.ini", sub);
	return n > 0 && (size_t)n < cap;
}

static char *
trim(char *s)
{
	while (*s == ' ' || *s == '\t')
	{
		s++;
	}
	char *end = s + strlen(s);
	while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\n' || end[-1] == '\r'))
	{
		end--;
	}
	*end = '\0';
	return s;
}

static int
clamp_int(const char *text, int lo, int hi, int fallback)
{
	char *end = NULL;
	const long v = strtol(text, &end, 10);
	if (end == text || *end != '\0')
	{
		return fallback;
	}
	return v < lo ? lo : v > hi ? hi : (int)v;
}

static bool
as_bool(const char *text)
{
	return strcmp(text, "1") == 0 || strcmp(text, "true") == 0 || strcmp(text, "yes") == 0;
}

static void
set_string(char *dst, size_t cap, const char *src)
{
	snprintf(dst, cap, "%s", src);
}

// "key.1.3" -> player 0, button 3 (the player number is 1-based in the file).
static bool
parse_binding(const char *key, const char *prefix, int *player, int *button)
{
	const size_t n = strlen(prefix);
	if (strncmp(key, prefix, n) != 0 || key[n] < '1' || key[n] > '2' || key[n + 1] != '.')
	{
		return false;
	}
	*player = key[n] - '1';
	const char *b = key + n + 2;
	if (b[0] < '0' || b[0] > '7' || b[1] != '\0')
	{
		return false;
	}
	*button = b[0] - '0';
	return true;
}

static void
apply_line(settings_t *cfg, const char *key, const char *value)
{
	int player = 0;
	int button = 0;
	if (strcmp(key, "scale_mode") == 0)
	{
		cfg->scale_mode = clamp_int(value, 0, SCALE_MODES - 1, cfg->scale_mode);
	}
	else if (strcmp(key, "par87") == 0)
	{
		cfg->par87 = as_bool(value);
	}
	else if (strcmp(key, "crop_tb") == 0)
	{
		cfg->crop_tb = as_bool(value);
	}
	else if (strcmp(key, "crop_lr") == 0)
	{
		cfg->crop_lr = as_bool(value);
	}
	else if (strcmp(key, "crt") == 0)
	{
		cfg->crt = as_bool(value);
	}
	else if (strcmp(key, "crt_curve") == 0)
	{
		cfg->crt_curve = as_bool(value);
	}
	else if (strcmp(key, "intro") == 0)
	{
		cfg->intro = as_bool(value);
	}
	else if (strcmp(key, "smooth") == 0)
	{
		cfg->smooth = as_bool(value);
	}
	else if (strcmp(key, "palette") == 0)
	{
		set_string(cfg->palette, sizeof cfg->palette, value);
	}
	else if (strcmp(key, "volume") == 0)
	{
		cfg->volume = clamp_int(value, 0, 10, cfg->volume);
	}
	else if (strcmp(key, "mute") == 0)
	{
		cfg->mute = as_bool(value);
	}
	else if (strcmp(key, "ff_speed") == 0)
	{
		cfg->ff_speed = clamp_int(value, FF_MIN, FF_MAX, cfg->ff_speed);
	}
	else if (strcmp(key, "rewind") == 0)
	{
		cfg->rewind = as_bool(value);
	}
	else if (strcmp(key, "last_dir") == 0)
	{
		set_string(cfg->last_dir, sizeof cfg->last_dir, value);
	}
	else if (strcmp(key, "shots_dir") == 0)
	{
		set_string(cfg->shots_dir, sizeof cfg->shots_dir, value);
	}
	else if (strcmp(key, "recent") == 0)
	{
		if (cfg->recent_count < MAX_RECENT && value[0] != '\0')
		{
			set_string(cfg->recent[cfg->recent_count++], PATH_CAP, value);
		}
	}
	else if (parse_binding(key, "key.", &player, &button))
	{
		cfg->key[player][button] = clamp_int(value, 1, 1000, cfg->key[player][button]);
	}
	else if (parse_binding(key, "pad.", &player, &button))
	{
		cfg->pad[player][button] = clamp_int(value, 1, 17, cfg->pad[player][button]);
	}
}

void
config_load(settings_t *cfg)
{
	config_defaults(cfg);
	char path[PATH_CAP];
	if (!config_path(path, sizeof path, false))
	{
		return;
	}
	FILE *f = fopen(path, "r");
	if (f == NULL)
	{
		return;
	}
	char line[PATH_CAP + 64];
	while (fgets(line, sizeof line, f) != NULL)
	{
		char *eq = strchr(line, '=');
		if (eq == NULL || line[0] == '#')
		{
			continue;
		}
		*eq = '\0';
		apply_line(cfg, trim(line), trim(eq + 1));
	}
	(void)fclose(f);
}

void
config_save(const settings_t *cfg)
{
	char path[PATH_CAP];
	if (!config_path(path, sizeof path, true))
	{
		return;
	}
	FILE *f = fopen(path, "w");
	if (f == NULL)
	{
		fprintf(stderr, "cannot write %s\n", path);
		return;
	}
	fprintf(f, "# vanes settings\n");
	fprintf(f, "scale_mode = %d\npar87 = %d\ncrop_tb = %d\ncrop_lr = %d\ncrt = %d\ncrt_curve = %d\nsmooth = %d\n",
			cfg->scale_mode, cfg->par87, cfg->crop_tb, cfg->crop_lr, cfg->crt, cfg->crt_curve, cfg->smooth);
	fprintf(f, "intro = %d\n", cfg->intro);
	fprintf(f, "palette = %s\nvolume = %d\nmute = %d\nff_speed = %d\nrewind = %d\n", cfg->palette, cfg->volume,
			cfg->mute, cfg->ff_speed, cfg->rewind);
	fprintf(f, "last_dir = %s\nshots_dir = %s\n", cfg->last_dir, cfg->shots_dir);
	for (int p = 0; p < 2; p++)
	{
		for (int b = 0; b < NUM_BTN; b++)
		{
			fprintf(f, "key.%d.%d = %d\npad.%d.%d = %d\n", p + 1, b, cfg->key[p][b], p + 1, b, cfg->pad[p][b]);
		}
	}
	for (int i = 0; i < cfg->recent_count; i++)
	{
		fprintf(f, "recent = %s\n", cfg->recent[i]);
	}
	(void)fclose(f);
}

void
config_add_recent(settings_t *cfg, const char *path)
{
	int at = cfg->recent_count;
	for (int i = 0; i < cfg->recent_count; i++)
	{
		if (strcmp(cfg->recent[i], path) == 0)
		{
			at = i;
			break;
		}
	}
	if (at == MAX_RECENT)
	{
		at = MAX_RECENT - 1;
	}
	else if (at == cfg->recent_count)
	{
		cfg->recent_count++;
	}
	memmove(cfg->recent[1], cfg->recent[0], (size_t)at * sizeof cfg->recent[0]);
	set_string(cfg->recent[0], PATH_CAP, path);
}
