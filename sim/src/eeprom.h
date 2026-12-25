/* FellaPC simulator - 24LC256 I2C EEPROM */

#ifndef FELLASIM_EEPROM_H_
#define FELLASIM_EEPROM_H_

#include <stdbool.h>
#include <stdint.h>

#define EEPROM_SIZE 32768
#define EEPROM_PAGE 64

struct eeprom {
	uint8_t mem[EEPROM_SIZE];
	bool dirty; /* set on each change of mem, cleared by the user */

	uint8_t page[EEPROM_PAGE];
	uint64_t pageMask;
	uint16_t addr;
	unsigned busy; /* CPU cycles left to the end of the internal write */

	enum { eeprom_idle, eeprom_recv, eeprom_ackOut, eeprom_send, eeprom_ackIn } state;
	enum { eeprom_control, eeprom_addrHi, eeprom_addrLo, eeprom_data } expected;
	bool reading;
	bool nak;
	uint8_t shift;
	unsigned bits;

	bool scl, sda; /* previous state of the bus */
	bool out;      /* SDA driver, false = pulls the line low */
};

void eeprom_init(struct eeprom *e);

void eeprom_tick(struct eeprom *e);

/* Update the bus with levels driven by the master. Returns the SDA line state. */
bool eeprom_bus(struct eeprom *e, bool scl, bool sda);

#endif /* FELLASIM_EEPROM_H_ */
