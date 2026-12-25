/* FellaPC simulator - 6551 ACIA */

#ifndef FELLASIM_ACIA_H_
#define FELLASIM_ACIA_H_

#include <stdbool.h>
#include <stdint.h>

#include "serial.h"

struct acia {
	struct serial *line;

	uint8_t command, control;
	uint8_t tdr, rdr;
	bool tdrFull, rdrFull, overrun;
	bool irq;

	uint8_t shift;
	unsigned txCycles; /* left to the end of the character, 0 = idle */
	unsigned rxCycles;
	uint8_t rxShift;
};

void acia_init(struct acia *acia, struct serial *line);

/* Hardware reset */
void acia_reset(struct acia *acia);

void acia_tick(struct acia *acia);

uint8_t acia_read(struct acia *acia, unsigned reg);

void acia_write(struct acia *acia, unsigned reg, uint8_t data);

#endif /* FELLASIM_ACIA_H_ */
