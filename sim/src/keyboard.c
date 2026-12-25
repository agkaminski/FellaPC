/* FellaPC simulator - keyboard matrix
 *
 * Only positions of the switches are simulated, it's up to the ROM to give them
 * a meaning. Positions come from firmware/keyboard.c. PC keys that are missing on
 * the FellaPC keyboard are pressed as a combination with Fn, if there is one. The
 * firmware looks for changes once a frame and uses another key map with Fn, so all
 * changes around a combination are spread in time, as if a human did it: Shift,
 * Fn, the key and the same in reverse. Any other key ends the combination.
 */

#include <string.h>

#include "keyboard.h"

#define FN 0x80
#define NO_KEY 0xff

#define SPACING 36864 /* 20 ms, more than a frame: firmware scans the matrix once a frame */

#define POS(row, col) (((row) << 4) | (col))

#define POS_FN POS(4, 9)

struct mapping {
	uint8_t usage;
	uint8_t pos;
};

static const struct mapping map_common[] = {
	{ 0x29, POS(0, 0) },  /* Esc */
	{ 0x1e, POS(0, 1) },  /* 1 */
	{ 0x1f, POS(0, 2) },
	{ 0x20, POS(0, 3) },
	{ 0x21, POS(0, 4) },
	{ 0x22, POS(0, 5) },
	{ 0x23, POS(0, 6) },
	{ 0x24, POS(0, 7) },
	{ 0x25, POS(0, 8) },
	{ 0x26, POS(0, 9) },
	{ 0x27, POS(0, 10) }, /* 0 */
	{ 0x2d, POS(0, 11) }, /* - */
	{ 0x2e, POS(0, 12) }, /* = */
	{ 0x2a, POS(0, 13) }, /* Backspace */

	{ 0x2b, POS(1, 0) },  /* Tab */
	{ 0x14, POS(1, 1) },  /* Q */
	{ 0x1a, POS(1, 2) },  /* W */
	{ 0x08, POS(1, 3) },  /* E */
	{ 0x15, POS(1, 4) },  /* R */
	{ 0x17, POS(1, 5) },  /* T */
	{ 0x1c, POS(1, 6) },  /* Y */
	{ 0x18, POS(1, 7) },  /* U */
	{ 0x0c, POS(1, 8) },  /* I */
	{ 0x12, POS(1, 9) },  /* O */
	{ 0x13, POS(1, 10) }, /* P */
	{ 0x2f, POS(1, 11) }, /* [ */
	{ 0x30, POS(1, 12) }, /* ] */
	{ 0x31, POS(1, 13) }, /* \ */
	{ 0x64, POS(1, 13) }, /* \ next to the left shift (ISO) */

	{ 0x39, POS(2, 0) },  /* Caps Lock */
	{ 0x04, POS(2, 1) },  /* A */
	{ 0x16, POS(2, 2) },  /* S */
	{ 0x07, POS(2, 3) },  /* D */
	{ 0x09, POS(2, 4) },  /* F */
	{ 0x0a, POS(2, 5) },  /* G */
	{ 0x0b, POS(2, 6) },  /* H */
	{ 0x0d, POS(2, 7) },  /* J */
	{ 0x0e, POS(2, 8) },  /* K */
	{ 0x0f, POS(2, 9) },  /* L */
	{ 0x33, POS(2, 10) }, /* ; */
	{ 0x34, POS(2, 11) }, /* ' */
	{ 0x28, POS(2, 13) }, /* Enter */

	{ 0xe1, POS(3, 0) },  /* Left Shift */
	{ 0x1d, POS(3, 1) },  /* Z */
	{ 0x1b, POS(3, 2) },  /* X */
	{ 0x06, POS(3, 3) },  /* C */
	{ 0x19, POS(3, 4) },  /* V */
	{ 0x05, POS(3, 5) },  /* B */
	{ 0x11, POS(3, 6) },  /* N */
	{ 0x10, POS(3, 7) },  /* M */
	{ 0x36, POS(3, 8) },  /* , */
	{ 0x37, POS(3, 9) },  /* . */
	{ 0x38, POS(3, 10) }, /* / */
	{ 0xe5, POS(3, 12) }, /* Right Shift */
	{ 0x52, POS(3, 13) }, /* Up */

	{ 0xe0, POS(4, 0) },  /* Left Ctrl */
	{ 0xe3, POS(4, 1) },  /* Left Meta */
	{ 0xe2, POS(4, 2) },  /* Left Alt */
	{ 0x2c, POS(4, 5) },  /* Space */
	{ 0xe6, POS(4, 8) },  /* Right Alt */
	{ 0x65, POS_FN },     /* Menu, PC keyboards don't report Fn */
	{ 0xe7, POS_FN },     /* Right Meta */

	{ 0x35, FN | POS(0, 0) },  /* ` */
	{ 0x3a, FN | POS(0, 1) },  /* F1 */
	{ 0x3b, FN | POS(0, 2) },
	{ 0x3c, FN | POS(0, 3) },
	{ 0x3d, FN | POS(0, 4) },
	{ 0x3e, FN | POS(0, 5) },
	{ 0x3f, FN | POS(0, 6) },
	{ 0x40, FN | POS(0, 7) },
	{ 0x41, FN | POS(0, 8) },
	{ 0x42, FN | POS(0, 9) },
	{ 0x43, FN | POS(0, 10) },
	{ 0x44, FN | POS(0, 11) },
	{ 0x45, FN | POS(0, 12) }, /* F12 */

	/* Numeric keypad, only what doesn't need Shift */
	{ 0x59, POS(0, 1) },
	{ 0x5a, POS(0, 2) },
	{ 0x5b, POS(0, 3) },
	{ 0x5c, POS(0, 4) },
	{ 0x5d, POS(0, 5) },
	{ 0x5e, POS(0, 6) },
	{ 0x5f, POS(0, 7) },
	{ 0x60, POS(0, 8) },
	{ 0x61, POS(0, 9) },
	{ 0x62, POS(0, 10) },
	{ 0x63, POS(3, 9) },
	{ 0x54, POS(3, 10) },
	{ 0x56, POS(0, 11) },
	{ 0x58, POS(2, 13) },
	{ 0, 0 }
};

static const struct mapping map_63[] = {
	{ 0x50, POS(4, 10) },      /* Left */
	{ 0x4f, POS(4, 12) },      /* Right */
	{ 0x51, POS(4, 13) },      /* Down */
	{ 0xe4, POS(4, 0) },       /* Right Ctrl, there is only the left one */
	{ 0x4a, FN | POS(4, 10) }, /* Home */
	{ 0x4d, FN | POS(4, 12) }, /* End */
	{ 0x4b, FN | POS(3, 13) }, /* Page Up */
	{ 0x4e, FN | POS(4, 13) }, /* Page Down */
	{ 0, 0 }
};

static const struct mapping map_68[] = {
	{ 0x50, POS(4, 12) },      /* Left */
	{ 0x51, POS(4, 13) },      /* Down */
	{ 0x4f, POS(4, 14) },      /* Right */
	{ 0xe4, POS(4, 10) },      /* Right Ctrl */
	{ 0x4a, POS(0, 14) },      /* Home */
	{ 0x4c, POS(1, 14) },      /* Delete */
	{ 0x4b, POS(2, 14) },      /* Page Up */
	{ 0x4e, POS(3, 14) },      /* Page Down */
	{ 0x4d, FN | POS(0, 14) }, /* End */
	{ 0, 0 }
};

void keyboard_init(struct keyboard *kbd, enum keyboard_layout layout)
{
	memset(kbd, 0, sizeof(*kbd));
	kbd->layout = layout;
	kbd->combo = NO_KEY;
}

static uint8_t keyboard_find(const struct mapping *map, unsigned usage)
{
	for (; map->usage != 0; ++map) {
		if (map->usage == usage) {
			return map->pos;
		}
	}

	return NO_KEY;
}

static void keyboard_switch(struct keyboard *kbd, uint8_t pos, bool pressed)
{
	uint8_t *count = &kbd->matrix[pos & 0xf][(pos >> 4) & 0x7];

	*count = pressed ? *count + 1 : *count - 1;
	if (kbd->count == 0) {
		kbd->last = kbd->now;
	}
}

/* Switch at least SPACING after the previous change */
static void keyboard_postpone(struct keyboard *kbd, uint8_t pos, bool pressed)
{
	uint64_t time = kbd->last + SPACING;

	if (kbd->count == KEYBOARD_EVENTS) {
		/* Not possible at human speed. Forget everything, so no key gets stuck. */
		keyboard_releaseAll(kbd);
		return;
	}
	if (time < kbd->now) {
		time = kbd->now;
	}
	kbd->events[(kbd->head + kbd->count) % KEYBOARD_EVENTS] = (struct keyboard_event){ time, pos, pressed };
	kbd->last = time;
	++kbd->count;
}

void keyboard_tick(struct keyboard *kbd)
{
	++kbd->now;
	while (kbd->count != 0 && kbd->events[kbd->head].time <= kbd->now) {
		keyboard_switch(kbd, kbd->events[kbd->head].pos, kbd->events[kbd->head].pressed);
		kbd->head = (kbd->head + 1) % KEYBOARD_EVENTS;
		--kbd->count;
	}
}

static void keyboard_endCombo(struct keyboard *kbd)
{
	if (kbd->combo != NO_KEY) {
		keyboard_postpone(kbd, kbd->combo, false);
		keyboard_postpone(kbd, POS_FN, false);
		kbd->combo = NO_KEY;
	}
}

bool keyboard_key(struct keyboard *kbd, unsigned usage, bool pressed)
{
	uint8_t pos;

	if (usage == 0 || usage > 0xff) {
		return false;
	}

	pos = keyboard_find(map_common, usage);
	if (pos == NO_KEY) {
		pos = keyboard_find((kbd->layout == keyboard_68) ? map_68 : map_63, usage);
	}
	if (pos == NO_KEY) {
		return false;
	}

	/* Ignore autorepeat and releases of keys pressed outside of the window */
	if (kbd->held[usage] == pressed) {
		return true;
	}
	kbd->held[usage] = pressed;

	if (!(pos & FN)) {
		keyboard_endCombo(kbd);
		if (kbd->count != 0) {
			keyboard_postpone(kbd, pos, pressed);
		}
		else {
			keyboard_switch(kbd, pos, pressed);
		}
	}
	else if (pressed) {
		keyboard_endCombo(kbd);
		keyboard_postpone(kbd, POS_FN, true);
		keyboard_postpone(kbd, pos & 0x7f, true);
		kbd->combo = pos & 0x7f;
	}
	else if (kbd->combo == (pos & 0x7f)) {
		keyboard_endCombo(kbd);
	}

	return true;
}

void keyboard_releaseAll(struct keyboard *kbd)
{
	keyboard_init(kbd, kbd->layout);
}

uint8_t keyboard_read(const struct keyboard *kbd, unsigned col)
{
	uint8_t data = 0xff; /* D5-D7 aren't driven, they're pulled up */

	for (unsigned row = 0; row < KEYBOARD_ROWS; ++row) {
		if (kbd->matrix[col & 0xf][row] != 0) {
			data &= ~(1u << row);
		}
	}

	return data;
}

bool keyboard_fromAscii(char c, unsigned *usage, bool *shift)
{
	/* Usages 0x1e - 0x38 in order; 0x32 is a non-US key */
	static const char plain[] = "1234567890\n\x1b\b\t -=[]\\\x01;'`,./";
	static const char shifted[] = "!@#$%^&*()\x01\x01\x01\x01\x01_+{}|\x01:\"~<>?";
	const char *p;

	*shift = false;

	if (c >= 'a' && c <= 'z') {
		*usage = 0x04 + (unsigned)(c - 'a');
		return true;
	}
	if (c >= 'A' && c <= 'Z') {
		*usage = 0x04 + (unsigned)(c - 'A');
		*shift = true;
		return true;
	}
	if (c == '\0' || c == '\x01') {
		return false;
	}
	if ((p = strchr(plain, c)) != NULL) {
		*usage = 0x1e + (unsigned)(p - plain);
		return true;
	}
	if ((p = strchr(shifted, c)) != NULL) {
		*usage = 0x1e + (unsigned)(p - shifted);
		*shift = true;
		return true;
	}

	return false;
}
