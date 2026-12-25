/* FellaPC simulator - the whole computer: memory map and glue logic */

#include <string.h>

#include "font.h"
#include "machine.h"

/* The data bus has pull-up resistors, so this is what is read (and latched by
 * write only registers) if nothing drives it */
#define BUS_IDLE 0xff

static void machine_updateVia(struct machine *m)
{
	uint8_t out = via_portB(&m->via);
	bool scl = (out >> 6) & 1;
	bool sda = eeprom_bus(&m->eeprom, scl, (out >> 7) & 1);

	m->via.pinsB = (uint8_t)((out & 0x7f) | (sda << 7));
	m->vga.bank = (out >> 4) & 3;
}

static void machine_updateInterrupts(struct machine *m)
{
	cpu_setIrq(m->cpu, via_irq(&m->via) || m->usb.irq || m->rs232.irq);
	cpu_setNmi(m->cpu, m->vga.vblank);
}

static void machine_tick(struct machine *m)
{
	++m->cycles;
	vga_tick(&m->vga);
	via_tick(&m->via);
	eeprom_tick(&m->eeprom);
	keyboard_tick(&m->keyboard);
	acia_tick(&m->usb);
	acia_tick(&m->rs232);
	if (m->via.acr & 0x80) {
		/* PB7 may be changed by the timer */
		machine_updateVia(m);
	}
}

static uint8_t machine_readIo(struct machine *m, uint16_t addr)
{
	uint8_t data = BUS_IDLE;

	switch ((addr >> 10) & 7) {
		case 0:
			data = m->vga.ram[m->vga.row][addr & 0x7f];
			break;
		case 1:
			/* These latches ignore R/W, reading stores what is on the bus */
			m->vga.row = BUS_IDLE & 0x3f;
			break;
		case 2:
			m->vga.scroll = BUS_IDLE & 0x3f;
			break;
		case 3:
			data = keyboard_read(&m->keyboard, addr & 0xf);
			break;
		case 4:
			data = via_read(&m->via, addr & 0xf);
			break;
		case 5:
			data = acia_read(&m->usb, addr & 3);
			break;
		case 6:
			data = acia_read(&m->rs232, addr & 3);
			break;
	}

	return data;
}

static void machine_writeIo(struct machine *m, uint16_t addr, uint8_t data)
{
	switch ((addr >> 10) & 7) {
		case 0:
			m->vga.ram[m->vga.row][addr & 0x7f] = data;
			break;
		case 1:
			m->vga.row = data & 0x3f;
			break;
		case 2:
			m->vga.scroll = data & 0x3f;
			break;
		case 4:
			via_write(&m->via, addr & 0xf, data);
			machine_updateVia(m);
			break;
		case 5:
			acia_write(&m->usb, addr & 3, data);
			break;
		case 6:
			acia_write(&m->rs232, addr & 3, data);
			break;
	}
}

static uint8_t machine_read(void *ctx, uint16_t addr)
{
	struct machine *m = ctx;
	uint8_t data;

	machine_tick(m);

	if (addr < MACHINE_RAM_SIZE) {
		data = m->ram[addr];
	}
	else if (addr >= 0x8000) {
		data = m->rom[addr - 0x8000];
	}
	else {
		data = machine_readIo(m, addr);
	}
	machine_updateInterrupts(m);

	return data;
}

static void machine_write(void *ctx, uint16_t addr, uint8_t data)
{
	struct machine *m = ctx;

	machine_tick(m);

	if (addr < MACHINE_RAM_SIZE) {
		m->ram[addr] = data;
	}
	else if (addr < 0x8000) {
		machine_writeIo(m, addr, data);
	}
	machine_updateInterrupts(m);
}

bool machine_init(struct machine *m, const uint8_t rom[MACHINE_ROM_SIZE], enum keyboard_layout layout)
{
	const struct cpu_bus bus = { m, machine_read, machine_write };

	memset(m, 0, sizeof(*m));
	memcpy(m->rom, rom, MACHINE_ROM_SIZE);
	vga_init(&m->vga, font_rom);
	keyboard_init(&m->keyboard, layout);
	eeprom_init(&m->eeprom);
	serial_open(&m->usbLine, "usb", "none");
	serial_open(&m->rs232Line, "rs232", "none");
	acia_init(&m->usb, &m->usbLine);
	acia_init(&m->rs232, &m->rs232Line);

	m->cpu = cpu_create(&bus);
	if (m->cpu == NULL) {
		return false;
	}
	machine_reset(m);

	return true;
}

void machine_destroy(struct machine *m)
{
	serial_close(&m->usbLine);
	serial_close(&m->rs232Line);
	cpu_destroy(m->cpu);
	m->cpu = NULL;
}

void machine_reset(struct machine *m)
{
	vga_reset(&m->vga);
	via_reset(&m->via);
	acia_reset(&m->usb);
	acia_reset(&m->rs232);
	machine_updateVia(m);
	cpu_setIrq(m->cpu, false);
	cpu_setNmi(m->cpu, false);
	cpu_reset(m->cpu);
}

static void machine_step(struct machine *m)
{
	uint64_t start = m->cycles;
	unsigned length = cpu_step(m->cpu);

	/* Make up for cycles without a bus access */
	while (m->cycles - start < length) {
		machine_tick(m);
		machine_updateInterrupts(m);
	}
}

void machine_run(struct machine *m, uint64_t cycles)
{
	uint64_t end = m->cycles + cycles;

	while (m->cycles < end) {
		machine_step(m);
	}
}

bool machine_finishInstruction(struct machine *m)
{
	/* Longer than any instruction, interrupt entry or reset sequence */
	uint64_t end = m->cycles + 32;

	while (!cpu_atInstruction(m->cpu)) {
		if (m->cycles >= end) {
			return false;
		}
		machine_step(m);
	}

	return true;
}

bool machine_stepInstruction(struct machine *m)
{
	machine_step(m);

	return machine_finishInstruction(m);
}

uint8_t machine_peek(const struct machine *m, uint16_t addr)
{
	if (addr < MACHINE_RAM_SIZE) {
		return m->ram[addr];
	}
	if (addr >= 0x8000) {
		return m->rom[addr - 0x8000];
	}

	switch ((addr >> 10) & 7) {
		case 0:
			return m->vga.ram[m->vga.row][addr & 0x7f];
		case 3:
			return keyboard_read(&m->keyboard, addr & 0xf);
		case 4: {
			struct via via = m->via;
			return via_read(&via, addr & 0xf);
		}
		case 5: {
			struct acia usb = m->usb;
			return acia_read(&usb, addr & 3);
		}
		case 6: {
			struct acia rs232 = m->rs232;
			return acia_read(&rs232, addr & 3);
		}
		default:
			return BUS_IDLE;
	}
}
