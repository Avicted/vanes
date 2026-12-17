// vanes frontend: keyboard and gamepads to NES buttons, and names for the binding screens.
#include "fe.h"

#include <stdio.h>

#define MAX_PADS 4 // raylib's gamepad slots

// The raylib gamepad slot of the Nth connected pad (0 = first), or -1. Plugging one in mid-game just works,
// since this is asked every frame.
static int
nth_gamepad(int n)
{
	for (int i = 0; i < MAX_PADS; i++)
	{
		if (IsGamepadAvailable(i) && n-- == 0)
		{
			return i;
		}
	}
	return -1;
}

bool
input_pad_down(int button)
{
	for (int i = 0; i < MAX_PADS; i++)
	{
		if (IsGamepadAvailable(i) && IsGamepadButtonDown(i, button))
		{
			return true;
		}
	}
	return false;
}

bool
input_pad_pressed(int button)
{
	for (int i = 0; i < MAX_PADS; i++)
	{
		if (IsGamepadAvailable(i) && IsGamepadButtonPressed(i, button))
		{
			return true;
		}
	}
	return false;
}

// The bound buttons of a gamepad plus its left stick as a d-pad. West counts as B too, for pads that label
// the face buttons the other way round.
static uint8_t
gamepad_buttons(const settings_t *cfg, int player, int pad)
{
	if (pad < 0 || player < 0 || player > 1)
	{
		return 0;
	}
	uint8_t out = 0;
	for (int b = 0; b < NUM_BTN; b++)
	{
		if (IsGamepadButtonDown(pad, cfg->pad[player][b]))
		{
			out |= (uint8_t)(1u << b);
		}
	}
	if (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_LEFT))
	{
		out |= NES_BTN_B;
	}
	const float ax = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X);
	const float ay = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y);
	out |= ay < -0.5f ? NES_BTN_UP : 0;
	out |= ay > 0.5f ? NES_BTN_DOWN : 0;
	out |= ax < -0.5f ? NES_BTN_LEFT : 0;
	out |= ax > 0.5f ? NES_BTN_RIGHT : 0;
	return out;
}

static uint8_t
keyboard_buttons(const settings_t *cfg, int player)
{
	// Alt+Enter is the fullscreen shortcut, not Start.
	if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT))
	{
		return 0;
	}
	uint8_t out = 0;
	for (int b = 0; b < NUM_BTN; b++)
	{
		if (IsKeyDown(cfg->key[player][b]))
		{
			out |= (uint8_t)(1u << b);
		}
	}
	return out;
}

uint8_t
input_buttons(const settings_t *cfg, int player)
{
	return keyboard_buttons(cfg, player) | gamepad_buttons(cfg, player, nth_gamepad(player));
}

const char *
key_name(int key)
{
	static char buf[16];
	if ((key >= KEY_A && key <= KEY_Z) || (key >= KEY_ZERO && key <= KEY_NINE))
	{
		snprintf(buf, sizeof buf, "%c", key);
		return buf;
	}
	if (key >= KEY_F1 && key <= KEY_F12)
	{
		snprintf(buf, sizeof buf, "F%d", key - KEY_F1 + 1);
		return buf;
	}
	switch (key)
	{
	case KEY_SPACE:
		return "Space";
	case KEY_ENTER:
		return "Enter";
	case KEY_TAB:
		return "Tab";
	case KEY_BACKSPACE:
		return "Backspace";
	case KEY_UP:
		return "Up";
	case KEY_DOWN:
		return "Down";
	case KEY_LEFT:
		return "Left";
	case KEY_RIGHT:
		return "Right";
	case KEY_LEFT_SHIFT:
		return "L-Shift";
	case KEY_RIGHT_SHIFT:
		return "R-Shift";
	case KEY_LEFT_CONTROL:
		return "L-Ctrl";
	case KEY_RIGHT_CONTROL:
		return "R-Ctrl";
	case KEY_COMMA:
		return ",";
	case KEY_PERIOD:
		return ".";
	case KEY_SLASH:
		return "/";
	case KEY_SEMICOLON:
		return ";";
	case KEY_APOSTROPHE:
		return "'";
	case KEY_MINUS:
		return "-";
	case KEY_EQUAL:
		return "=";
	case KEY_KP_0:
		return "Pad 0";
	default:
		break;
	}
	snprintf(buf, sizeof buf, "key %d", key);
	return buf;
}

const char *
pad_button_name(int button)
{
	static const char *const names[] = {"?",	"D-Up",	  "D-Right", "D-Down", "D-Left",  "North",
										"East", "South",  "West",	 "L1",	   "L2",	  "R1",
										"R2",	"Select", "Guide",	 "Start",  "L-Stick", "R-Stick"};
	return button >= 0 && button < (int)(sizeof names / sizeof names[0]) ? names[button] : "?";
}
