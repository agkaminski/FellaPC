/* FellaPC simulator - 6522 VIA */

#ifndef FELLASIM_VIA_H_
#define FELLASIM_VIA_H_

#include <stdbool.h>
#include <stdint.h>

struct via {
	uint8_t ora, orb, ddra, ddrb;
	uint8_t acr, pcr, ifr, ier;

	uint16_t t1, t1Latch;
	bool t1Reload, t1Active, t1Pb7;

	uint16_t t2;
	uint8_t t2Latch;
	bool t2Reload, t2Active, pb6;

	uint8_t sr;
	unsigned srEdges; /* clock edges left to the end of the transfer */
	unsigned srDelay;

	/* Levels on the pins, set by the user */
	uint8_t pinsA, pinsB;
};

void via_reset(struct via *via);

void via_tick(struct via *via);

uint8_t via_read(struct via *via, unsigned reg);

void via_write(struct via *via, unsigned reg, uint8_t data);

/* Levels driven on the port B, undriven pins are high */
uint8_t via_portB(const struct via *via);

bool via_irq(const struct via *via);

#endif /* FELLASIM_VIA_H_ */
