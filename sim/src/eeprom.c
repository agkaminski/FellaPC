/* FellaPC simulator - 24LC256 I2C EEPROM
 *
 * Address pins and WP are tied to GND, so it responds to 0xA0/0xA1.
 */

#include <string.h>

#include "eeprom.h"

#define WRITE_CYCLES 9216 /* 5 ms */

void eeprom_init(struct eeprom *e)
{
	memset(e, 0, sizeof(*e));
	memset(e->mem, 0xff, sizeof(e->mem));
	e->scl = true;
	e->sda = true;
	e->out = true;
}

void eeprom_tick(struct eeprom *e)
{
	if (e->busy != 0) {
		--e->busy;
	}
}

static void eeprom_start(struct eeprom *e)
{
	e->state = eeprom_recv;
	e->expected = eeprom_control;
	e->bits = 0;
	e->pageMask = 0;
	e->out = true;
}

static void eeprom_stop(struct eeprom *e)
{
	if (e->pageMask != 0) {
		uint16_t base = e->addr & ~(EEPROM_PAGE - 1);

		for (unsigned i = 0; i < EEPROM_PAGE; ++i) {
			if ((e->pageMask >> i) & 1) {
				e->mem[base + i] = e->page[i];
			}
		}
		e->pageMask = 0;
		e->dirty = true;
		e->busy = WRITE_CYCLES;
	}
	e->state = eeprom_idle;
	e->out = true;
}

/* Returns true if the byte is to be acknowledged */
static bool eeprom_byte(struct eeprom *e, uint8_t byte)
{
	switch (e->expected) {
		case eeprom_control:
			if ((byte & 0xfe) != 0xa0 || e->busy != 0) {
				return false;
			}
			e->reading = byte & 1;
			e->expected = eeprom_addrHi;
			break;

		case eeprom_addrHi:
			e->addr = (uint16_t)((byte & 0x7f) << 8);
			e->expected = eeprom_addrLo;
			break;

		case eeprom_addrLo:
			e->addr |= byte;
			e->expected = eeprom_data;
			break;

		case eeprom_data: {
			unsigned offs = e->addr & (EEPROM_PAGE - 1);

			/* Address wraps around within the page */
			e->page[offs] = byte;
			e->pageMask |= (uint64_t)1 << offs;
			e->addr = (uint16_t)((e->addr & ~(EEPROM_PAGE - 1)) | ((offs + 1) & (EEPROM_PAGE - 1)));
			break;
		}
	}

	return true;
}

static void eeprom_loadByte(struct eeprom *e)
{
	e->shift = e->mem[e->addr];
	e->addr = (e->addr + 1) & (EEPROM_SIZE - 1);
	e->state = eeprom_send;
	e->out = e->shift >> 7;
	e->bits = 1;
}

static void eeprom_sclRise(struct eeprom *e, bool sda)
{
	if (e->state == eeprom_recv) {
		e->shift = (uint8_t)((e->shift << 1) | sda);
		++e->bits;
	}
	else if (e->state == eeprom_ackIn) {
		e->nak = sda;
	}
}

static void eeprom_sclFall(struct eeprom *e)
{
	switch (e->state) {
		case eeprom_idle:
			break;

		case eeprom_recv:
			if (e->bits == 8) {
				if (eeprom_byte(e, e->shift)) {
					e->state = eeprom_ackOut;
					e->out = false;
				}
				else {
					e->state = eeprom_idle;
				}
			}
			break;

		case eeprom_ackOut:
			e->out = true;
			if (e->reading) {
				eeprom_loadByte(e);
			}
			else {
				e->state = eeprom_recv;
				e->bits = 0;
			}
			break;

		case eeprom_send:
			if (e->bits < 8) {
				e->out = (e->shift >> (7 - e->bits)) & 1;
				++e->bits;
			}
			else {
				e->out = true;
				e->state = eeprom_ackIn;
			}
			break;

		case eeprom_ackIn:
			if (e->nak) {
				e->state = eeprom_idle;
			}
			else {
				eeprom_loadByte(e);
			}
			break;
	}
}

bool eeprom_bus(struct eeprom *e, bool scl, bool sda)
{
	bool line = sda && e->out;

	if (scl && e->scl && line != e->sda) {
		if (line) {
			eeprom_stop(e);
		}
		else {
			eeprom_start(e);
		}
	}
	else if (scl && !e->scl) {
		eeprom_sclRise(e, line);
	}
	else if (!scl && e->scl) {
		eeprom_sclFall(e);
	}

	e->scl = scl;
	e->sda = sda && e->out;

	return e->sda;
}
