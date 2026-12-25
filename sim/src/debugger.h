/* FellaPC simulator - view of the paused computer: CPU registers and memory */

#ifndef FELLASIM_DEBUGGER_H_
#define FELLASIM_DEBUGGER_H_

#include <stdbool.h>
#include <stdint.h>

#include "machine.h"

#define DEBUGGER_COLS  80
#define DEBUGGER_LINES 40 /* rows of text */
#define DEBUGGER_BYTES 16
#define DEBUGGER_ROWS  29 /* rows of the memory view */

enum debugger_space { debugger_cpu, debugger_video, debugger_eeprom, debugger_spaces };

enum debugger_command {
	debugger_lineUp, debugger_lineDown, debugger_pageUp, debugger_pageDown,
	debugger_home, debugger_end,
	debugger_nextSpace, /* CPU address space, video RAM, EEPROM */
	debugger_gotoPc, debugger_gotoStack,
	debugger_step,
	debugger_enter, debugger_erase /* of the typed address */
};

struct debugger {
	enum debugger_space space;
	uint32_t top[debugger_spaces]; /* address of the first visible row */
	char input[5];
	unsigned inputLen;
	bool waiting; /* CPU is stopped by WAI or STP */
};

void debugger_init(struct debugger *d);

/* Has to be called when the computer gets paused: finishes the instruction */
void debugger_pause(struct debugger *d, struct machine *m);

void debugger_command(struct debugger *d, struct machine *m, enum debugger_command command);

/* Hexadecimal digit of an address to go to, other characters are ignored */
void debugger_digit(struct debugger *d, char c);

/* Characters with the bit 7 set are highlighted. There is no terminator. */
void debugger_render(const struct debugger *d, const struct machine *m,
	uint8_t text[DEBUGGER_LINES][DEBUGGER_COLS]);

#endif /* FELLASIM_DEBUGGER_H_ */
