// vanes frontend: keyboard and gamepad to NES buttons.
#include "fe.h"

#define MAX_PADS 4 // raylib's gamepad slots

static const struct
{
	int key;
	uint8_t button;
} keymap[] = {{KEY_X, NES_BTN_A},		  {KEY_Z, NES_BTN_B},		 {KEY_RIGHT_SHIFT, NES_BTN_SELECT},
			  {KEY_ENTER, NES_BTN_START}, {KEY_UP, NES_BTN_UP},		 {KEY_DOWN, NES_BTN_DOWN},
			  {KEY_LEFT, NES_BTN_LEFT},	  {KEY_RIGHT, NES_BTN_RIGHT}};

// The first connected gamepad. Plugging one in mid-game just works, since this is asked every frame.
static int
first_gamepad(void)
{
	for (int i = 0; i < MAX_PADS; i++)
	{
		if (IsGamepadAvailable(i))
		{
			return i;
		}
	}
	return -1;
}

// The buttons of a gamepad plus its left stick as a d-pad. East is A and South is B, like the NES's own
// right-to-left layout on a Nintendo pad; West works as B too for pads that label them the other way.
static uint8_t
gamepad_buttons(int pad)
{
	if (pad < 0)
	{
		return 0;
	}
	uint8_t out = 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) ? NES_BTN_A : 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) ? NES_BTN_B : 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) ? NES_BTN_B : 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_MIDDLE_LEFT) ? NES_BTN_SELECT : 0;
	out |= IsGamepadButtonDown(pad, GAMEPAD_BUTTON_MIDDLE_RIGHT) ? NES_BTN_START : 0;
	const float ax = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X);
	const float ay = GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y);
	out |= (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_UP) || ay < -0.5f) ? NES_BTN_UP : 0;
	out |= (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_DOWN) || ay > 0.5f) ? NES_BTN_DOWN : 0;
	out |= (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_LEFT) || ax < -0.5f) ? NES_BTN_LEFT : 0;
	out |= (IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT) || ax > 0.5f) ? NES_BTN_RIGHT : 0;
	return out;
}

static uint8_t
keyboard_buttons(void)
{
	uint8_t out = 0;
	for (size_t i = 0; i < sizeof keymap / sizeof keymap[0]; i++)
	{
		if (IsKeyDown(keymap[i].key))
		{
			out |= keymap[i].button;
		}
	}
	return out;
}

uint8_t
input_buttons(void)
{
	return keyboard_buttons() | gamepad_buttons(first_gamepad());
}
