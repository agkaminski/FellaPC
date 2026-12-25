/* FellaPC simulator - 6522 VIA
 *
 * CA1, CA2, CB1 and CB2 go only to the user port. Nothing is connected there, so
 * these inputs never change: their interrupts, input latching and the shift
 * register modes with an external clock never trigger.
 */

#include "via.h"

enum {
	IFR_CA2 = 0x01, IFR_CA1 = 0x02, IFR_SR = 0x04, IFR_CB2 = 0x08,
	IFR_CB1 = 0x10, IFR_T2 = 0x20, IFR_T1 = 0x40
};

enum { ACR_T2_PULSE = 0x20, ACR_T1_FREE = 0x40, ACR_T1_PB7 = 0x80 };

void via_reset(struct via *via)
{
	/* Timers, their latches and the shift register are not affected */
	via->ora = 0;
	via->orb = 0;
	via->ddra = 0;
	via->ddrb = 0;
	via->acr = 0;
	via->pcr = 0;
	via->ifr = 0;
	via->ier = 0;
	via->t1Active = false;
	via->t2Active = false;
	via->t1Pb7 = true;
	via->srEdges = 0;
	via->pinsA = 0xff;
	via->pinsB = 0xff;
	via->pb6 = true;
}

static void via_tickT1(struct via *via)
{
	if (via->t1Reload) {
		via->t1 = via->t1Latch;
		via->t1Reload = false;
		return;
	}

	if (--via->t1 != 0xffff) {
		return;
	}

	via->t1Reload = true;
	if (via->t1Active) {
		via->ifr |= IFR_T1;
		if (via->acr & ACR_T1_FREE) {
			via->t1Pb7 = !via->t1Pb7;
		}
		else {
			via->t1Pb7 = true;
			via->t1Active = false;
		}
	}
}

static void via_tickT2(struct via *via)
{
	bool pb6 = (via->pinsB >> 6) & 1;
	bool count = !(via->acr & ACR_T2_PULSE) || (via->pb6 && !pb6);

	via->pb6 = pb6;

	if (via->t2Reload) {
		via->t2Reload = false;
		return;
	}

	if (count && --via->t2 == 0xffff && via->t2Active) {
		via->ifr |= IFR_T2;
		via->t2Active = false;
	}
}

static unsigned via_srMode(const struct via *via)
{
	return (via->acr >> 2) & 7;
}

static unsigned via_srPeriod(const struct via *via)
{
	/* Modes 2 and 6 are clocked with PHI2, 1, 4 and 5 with T2 */
	return ((via_srMode(via) & 3) == 2) ? 1 : via->t2Latch + 2u;
}

static void via_srStart(struct via *via)
{
	via->ifr &= ~IFR_SR;
	via->srEdges = 16;
	via->srDelay = via_srPeriod(via);
}

static void via_tickSr(struct via *via)
{
	unsigned mode = via_srMode(via);

	if (mode == 0 || (mode & 3) == 3) {
		return;
	}
	if (mode == 4 && via->srEdges == 0) {
		via->srEdges = 16; /* free running, never ends */
	}
	if (via->srEdges == 0 || --via->srDelay != 0) {
		return;
	}
	via->srDelay = via_srPeriod(via);

	if (--via->srEdges & 1) {
		return;
	}
	/* CB2 input is not connected, thus high */
	via->sr = (uint8_t)((via->sr << 1) | ((mode & 4) ? (via->sr >> 7) : 1));
	if (via->srEdges == 0 && mode != 4) {
		via->ifr |= IFR_SR;
	}
}

void via_tick(struct via *via)
{
	via_tickT1(via);
	via_tickT2(via);
	via_tickSr(via);
}

uint8_t via_portB(const struct via *via)
{
	uint8_t out = via->orb | (uint8_t)~via->ddrb;

	if (via->acr & ACR_T1_PB7) {
		out = (uint8_t)((out & 0x7f) | (via->t1Pb7 << 7));
	}

	return out;
}

bool via_irq(const struct via *via)
{
	return (via->ifr & via->ier & 0x7f) != 0;
}

uint8_t via_read(struct via *via, unsigned reg)
{
	switch (reg & 0xf) {
		case 0x0: {
			uint8_t out = via->ddrb;
			uint8_t data = (uint8_t)((via->orb & out) | (via->pinsB & ~out));

			via->ifr &= ~(IFR_CB1 | IFR_CB2);
			if (via->acr & ACR_T1_PB7) {
				data = (uint8_t)((data & 0x7f) | (via->t1Pb7 << 7));
			}
			return data;
		}
		case 0x1:
			via->ifr &= ~(IFR_CA1 | IFR_CA2);
			/* fall-through */
		case 0xf:
			/* Port A reads the pins, also for outputs */
			return via->pinsA & (via->ora | (uint8_t)~via->ddra);
		case 0x2:
			return via->ddrb;
		case 0x3:
			return via->ddra;
		case 0x4:
			via->ifr &= ~IFR_T1;
			return via->t1 & 0xff;
		case 0x5:
			return via->t1 >> 8;
		case 0x6:
			return via->t1Latch & 0xff;
		case 0x7:
			return via->t1Latch >> 8;
		case 0x8:
			via->ifr &= ~IFR_T2;
			return via->t2 & 0xff;
		case 0x9:
			return via->t2 >> 8;
		case 0xa:
			via_srStart(via);
			return via->sr;
		case 0xb:
			return via->acr;
		case 0xc:
			return via->pcr;
		case 0xd:
			return via->ifr | (via_irq(via) ? 0x80 : 0);
		default:
			return via->ier | 0x80;
	}
}

void via_write(struct via *via, unsigned reg, uint8_t data)
{
	switch (reg & 0xf) {
		case 0x0:
			via->ifr &= ~(IFR_CB1 | IFR_CB2);
			via->orb = data;
			break;
		case 0x1:
			via->ifr &= ~(IFR_CA1 | IFR_CA2);
			/* fall-through */
		case 0xf:
			via->ora = data;
			break;
		case 0x2:
			via->ddrb = data;
			break;
		case 0x3:
			via->ddra = data;
			break;
		case 0x4:
		case 0x6:
			via->t1Latch = (uint16_t)((via->t1Latch & 0xff00) | data);
			break;
		case 0x5:
			via->t1Latch = (uint16_t)((via->t1Latch & 0x00ff) | (data << 8));
			via->ifr &= ~IFR_T1;
			via->t1Reload = true;
			via->t1Active = true;
			via->t1Pb7 = false;
			break;
		case 0x7:
			via->t1Latch = (uint16_t)((via->t1Latch & 0x00ff) | (data << 8));
			via->ifr &= ~IFR_T1;
			break;
		case 0x8:
			via->t2Latch = data;
			break;
		case 0x9:
			via->t2 = (uint16_t)((data << 8) | via->t2Latch);
			via->ifr &= ~IFR_T2;
			via->t2Reload = true;
			via->t2Active = true;
			break;
		case 0xa:
			via->sr = data;
			via_srStart(via);
			break;
		case 0xb:
			via->acr = data;
			break;
		case 0xc:
			via->pcr = data;
			break;
		case 0xd:
			via->ifr &= ~data;
			break;
		case 0xe:
			if (data & 0x80) {
				via->ier |= data & 0x7f;
			}
			else {
				via->ier &= ~data;
			}
			break;
	}
}
