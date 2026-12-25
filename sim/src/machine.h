/* FellaPC simulator - the whole computer */

#ifndef FELLASIM_MACHINE_H_
#define FELLASIM_MACHINE_H_

#include <stdbool.h>
#include <stdint.h>

#include "acia.h"
#include "cpu.h"
#include "eeprom.h"
#include "keyboard.h"
#include "serial.h"
#include "vga.h"
#include "via.h"

#define MACHINE_HZ       1843200
#define MACHINE_RAM_SIZE 0x6000
#define MACHINE_ROM_SIZE 0x8000

struct machine {
	struct cpu *cpu;
	uint64_t cycles;

	uint8_t ram[MACHINE_RAM_SIZE];
	uint8_t rom[MACHINE_ROM_SIZE];

	struct vga vga;
	struct keyboard keyboard;
	struct via via;
	struct eeprom eeprom;
	struct acia usb, rs232;
	struct serial usbLine, rs232Line;
};

/* Serial lines are left not connected, use serial_open() on them */
bool machine_init(struct machine *m, const uint8_t rom[MACHINE_ROM_SIZE], enum keyboard_layout layout);

void machine_destroy(struct machine *m);

/* Reset button. RAM contents are preserved. */
void machine_reset(struct machine *m);

void machine_run(struct machine *m, uint64_t cycles);

/* Finish the current instruction, if it's in progress. Returns false if the CPU
 * is stopped by WAI or STP. */
bool machine_finishInstruction(struct machine *m);

/* Run exactly one instruction (or interrupt entry), result as above */
bool machine_stepInstruction(struct machine *m);

/* What the CPU would read, but without any side effects */
uint8_t machine_peek(const struct machine *m, uint16_t addr);

#endif /* FELLASIM_MACHINE_H_ */
