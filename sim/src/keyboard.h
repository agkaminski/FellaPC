/* FellaPC simulator - keyboard matrix */

#ifndef FELLASIM_KEYBOARD_H_
#define FELLASIM_KEYBOARD_H_

#include <stdbool.h>
#include <stdint.h>

#define KEYBOARD_COLS 16
#define KEYBOARD_ROWS 5
#define KEYBOARD_EVENTS 64

enum keyboard_layout { keyboard_63, keyboard_68 };

struct keyboard_event {
	uint64_t time;
	uint8_t pos;
	bool pressed;
};

struct keyboard {
	enum keyboard_layout layout;
	bool held[256];                              /* host keys, by HID usage */
	uint8_t matrix[KEYBOARD_COLS][KEYBOARD_ROWS]; /* number of host keys holding it */
	uint64_t now;
	uint64_t last;                                 /* time of the newest change */
	uint8_t combo;                                 /* key pressed together with Fn */
	struct keyboard_event events[KEYBOARD_EVENTS]; /* postponed changes, a queue */
	unsigned head, count;
};

void keyboard_init(struct keyboard *kbd, enum keyboard_layout layout);

/* Advance by one CPU clock cycle */
void keyboard_tick(struct keyboard *kbd);

/* Press or release a key of a PC keyboard. Keys are identified by USB HID usage
 * codes (the same as SDL scancodes). Returns false if there is no such key. */
bool keyboard_key(struct keyboard *kbd, unsigned usage, bool pressed);

void keyboard_releaseAll(struct keyboard *kbd);

/* Value read by the CPU, active low */
uint8_t keyboard_read(const struct keyboard *kbd, unsigned col);

/* Find how to type an ASCII character on the US layout */
bool keyboard_fromAscii(char c, unsigned *usage, bool *shift);

#endif /* FELLASIM_KEYBOARD_H_ */
