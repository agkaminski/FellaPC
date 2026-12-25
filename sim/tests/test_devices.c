/* FellaPC simulator - tests of single chips */

#include <string.h>

#include "acia.h"
#include "eeprom.h"
#include "font.h"
#include "keyboard.h"
#include "test.h"
#include "vga.h"
#include "via.h"

static void test_vga(void)
{
	static struct vga vga;
	unsigned long cycles = 0, blank = 0;
	char text[VGA_COLS + 1];

	vga_init(&vga, font_rom);
	vga.ram[2][0] = 'A';
	vga.ram[2][3] = 'x';
	vga.ram[2][79] = 'z';
	vga.scroll = 1;

	/* 60 frames of 420000 pixels at 25.175 MHz take 1845030 cycles */
	while (vga.frames < 61) {
		if (vga.frames >= 1) {
			++cycles;
			blank += vga.vblank;
		}
		vga_tick(&vga);
	}
	CHECK_EQ(cycles >= 1845029 && cycles <= 1845031, 1);
	CHECK_EQ(blank / 60 >= 2634 && blank / 60 <= 2637, 1);

	/* The first line of A in the font is 00111000 */
	CHECK_EQ(vga.pixels[8][1], 0);
	CHECK_EQ(vga.pixels[8][2], 1);
	CHECK_EQ(vga.pixels[8][4], 1);
	CHECK_EQ(vga.pixels[8][5], 0);
	CHECK_EQ(vga.pixels[7][2], 0);

	vga_getLine(&vga, 1, text);
	CHECK_EQ(strlen(text), 80);
	CHECK_EQ(memcmp(text, "A  x ", 5), 0);

	/* Bank 1 is black on white */
	vga.bank = 1;
	while (vga.frames < 63) {
		vga_tick(&vga);
	}
	CHECK_EQ(vga.pixels[8][1], 1);
	CHECK_EQ(vga.pixels[8][2], 0);

	/* Row counter is 6 bits wide */
	vga.scroll = 63;
	vga_getLine(&vga, 3, text);
	CHECK_EQ(text[0], 'A');
}

static void keyboard_ticks(struct keyboard *kbd, unsigned count)
{
	while (count-- != 0) {
		keyboard_tick(kbd);
	}
}

static void test_keyboard(void)
{
	static const char all[] = "abcxyzABCXYZ1234567890!@#$%^&*()-_=+[{]}\\|;:'\"`~,<.>/? \n\t\b\x1b";
	struct keyboard kbd;
	unsigned key;
	bool shift;

	keyboard_init(&kbd, keyboard_63);
	CHECK_EQ(keyboard_read(&kbd, 0), 0xff);

	/* Repeated events count as one */
	CHECK_EQ(keyboard_key(&kbd, 0x04, true), 1);
	CHECK_EQ(keyboard_key(&kbd, 0x04, true), 1);
	CHECK_EQ(keyboard_read(&kbd, 1), 0xfb);
	keyboard_key(&kbd, 0x04, false);
	CHECK_EQ(keyboard_read(&kbd, 1), 0xff);
	keyboard_key(&kbd, 0x04, false);
	CHECK_EQ(keyboard_read(&kbd, 1), 0xff);

	/* F1 is Fn + 1, with Fn first and released as the last one. Keys pressed
	 * in the meantime end the combination and wait for their turn. */
	keyboard_ticks(&kbd, 1000000);
	keyboard_key(&kbd, 0x3a, true);
	keyboard_key(&kbd, 0x04, true);
	keyboard_key(&kbd, 0x3a, false);
	keyboard_ticks(&kbd, 1);
	CHECK_EQ(keyboard_read(&kbd, 9), 0xef);
	CHECK_EQ(keyboard_read(&kbd, 1), 0xff);
	keyboard_ticks(&kbd, 36864);
	CHECK_EQ(keyboard_read(&kbd, 9), 0xef);
	CHECK_EQ(keyboard_read(&kbd, 1), 0xfe);
	keyboard_ticks(&kbd, 36864);
	CHECK_EQ(keyboard_read(&kbd, 9), 0xef);
	CHECK_EQ(keyboard_read(&kbd, 1), 0xff);
	keyboard_ticks(&kbd, 36864);
	CHECK_EQ(keyboard_read(&kbd, 9), 0xff);
	CHECK_EQ(keyboard_read(&kbd, 1), 0xff);
	keyboard_ticks(&kbd, 36864);
	CHECK_EQ(keyboard_read(&kbd, 1), 0xfb);

	/* Delete is only on the bigger one */
	CHECK_EQ(keyboard_key(&kbd, 0x4c, true), 0);
	keyboard_init(&kbd, keyboard_68);
	CHECK_EQ(keyboard_key(&kbd, 0x4c, true), 1);
	CHECK_EQ(keyboard_read(&kbd, 14), 0xfd);

	for (const char *c = all; *c != '\0'; ++c) {
		CHECK_EQ(keyboard_fromAscii(*c, &key, &shift) && keyboard_key(&kbd, key, true), 1);
	}
	CHECK_EQ(keyboard_fromAscii('\x01', &key, &shift), 0);
}

static unsigned ticksToIrq(struct via *via, uint8_t flag, unsigned max)
{
	unsigned ticks = 0;

	while (!(via->ifr & flag) && ticks < max) {
		via_tick(via);
		++ticks;
	}

	return ticks;
}

static void test_via(void)
{
	struct via via = { 0 };

	via_reset(&via);

	/* One-shot: N + 2 cycles, no interrupt until enabled, only one timeout */
	via_write(&via, 4, 100);
	via_write(&via, 5, 0);
	CHECK_EQ(ticksToIrq(&via, 0x40, 1000), 102);
	CHECK_EQ(via_irq(&via), 0);
	CHECK_EQ(via_read(&via, 13), 0x40);
	via_write(&via, 14, 0xc0);
	CHECK_EQ(via_irq(&via), 1);
	CHECK_EQ(via_read(&via, 13), 0xc0);
	CHECK_EQ(via_read(&via, 14), 0xc0);
	via_read(&via, 4);
	CHECK_EQ(via_irq(&via), 0);
	CHECK_EQ(ticksToIrq(&via, 0x40, 1000), 1000);

	/* Free running with PB7 output */
	via_write(&via, 11, 0xc0);
	via_write(&via, 5, 0);
	CHECK_EQ(via_portB(&via) >> 7, 0);
	CHECK_EQ(ticksToIrq(&via, 0x40, 1000), 102);
	CHECK_EQ(via_portB(&via) >> 7, 1);
	via_write(&via, 13, 0x40);
	CHECK_EQ(ticksToIrq(&via, 0x40, 1000), 102);
	CHECK_EQ(via_portB(&via) >> 7, 0);

	/* Timer 2 */
	via_write(&via, 8, 0x34);
	via_write(&via, 9, 0x12);
	CHECK_EQ(ticksToIrq(&via, 0x20, 10000), 0x1234 + 2);

	/* Pulse counting on PB6 */
	via_write(&via, 11, 0x20);
	via_write(&via, 8, 2);
	via_write(&via, 9, 0);
	via_tick(&via);
	for (int i = 0; i < 3; ++i) {
		CHECK_EQ(via.ifr & 0x20, 0);
		via.pinsB = 0xbf;
		via_tick(&via);
		via_tick(&via);
		via.pinsB = 0xff;
		via_tick(&via);
	}
	CHECK_EQ(via.ifr & 0x20, 0x20);

	/* Shift in with PHI2, nothing connected to CB2 */
	via_write(&via, 11, 0x08);
	via_write(&via, 10, 0);
	CHECK_EQ(ticksToIrq(&via, 0x04, 100), 16);
	CHECK_EQ(via.sr, 0xff);

	/* Ports */
	via.pinsB = 0x55;
	via_write(&via, 11, 0);
	via_write(&via, 2, 0xf0);
	via_write(&via, 0, 0xaa);
	CHECK_EQ(via_read(&via, 0), 0xa5);
	CHECK_EQ(via_portB(&via), 0xaf);
	via_write(&via, 3, 0x0f);
	via_write(&via, 1, 0x05);
	CHECK_EQ(via_read(&via, 1), 0xf5);

	via_reset(&via);
	CHECK_EQ(via_portB(&via), 0xff);
}

static void i2c_start(struct eeprom *e)
{
	eeprom_bus(e, e->scl, true);
	eeprom_bus(e, true, true);
	eeprom_bus(e, true, false);
	eeprom_bus(e, false, false);
}

static void i2c_stop(struct eeprom *e)
{
	eeprom_bus(e, false, false);
	eeprom_bus(e, true, false);
	eeprom_bus(e, true, true);
}

static bool i2c_bit(struct eeprom *e, bool bit)
{
	bool line;

	eeprom_bus(e, false, bit);
	line = eeprom_bus(e, true, bit);
	eeprom_bus(e, false, bit);

	return line;
}

static bool i2c_send(struct eeprom *e, uint8_t byte)
{
	for (int i = 7; i >= 0; --i) {
		i2c_bit(e, (byte >> i) & 1);
	}

	return !i2c_bit(e, true);
}

static uint8_t i2c_receive(struct eeprom *e, bool ack)
{
	uint8_t byte = 0;

	for (int i = 0; i < 8; ++i) {
		byte = (uint8_t)((byte << 1) | i2c_bit(e, true));
	}
	i2c_bit(e, !ack);

	return byte;
}

static void test_eeprom(void)
{
	static struct eeprom e;

	eeprom_init(&e);

	i2c_start(&e);
	CHECK_EQ(i2c_send(&e, 0xa2), 0);
	i2c_stop(&e);

	/* Page write wraps around */
	i2c_start(&e);
	CHECK_EQ(i2c_send(&e, 0xa0), 1);
	CHECK_EQ(i2c_send(&e, 0x12), 1);
	CHECK_EQ(i2c_send(&e, 0x7f), 1);
	CHECK_EQ(i2c_send(&e, 0x5a), 1);
	CHECK_EQ(i2c_send(&e, 0xa5), 1);
	CHECK_EQ(e.dirty, 0);
	i2c_stop(&e);
	CHECK_EQ(e.dirty, 1);
	CHECK_EQ(e.mem[0x127f], 0x5a);
	CHECK_EQ(e.mem[0x1240], 0xa5);
	CHECK_EQ(e.mem[0x1280], 0xff);

	/* No response during the internal write, 5 ms */
	i2c_start(&e);
	CHECK_EQ(i2c_send(&e, 0xa0), 0);
	i2c_stop(&e);
	for (int i = 0; i < 9216; ++i) {
		eeprom_tick(&e);
	}

	/* Sequential read crosses pages */
	i2c_start(&e);
	CHECK_EQ(i2c_send(&e, 0xa0), 1);
	i2c_send(&e, 0x12);
	i2c_send(&e, 0x7f);
	i2c_start(&e);
	CHECK_EQ(i2c_send(&e, 0xa1), 1);
	CHECK_EQ(i2c_receive(&e, true), 0x5a);
	CHECK_EQ(i2c_receive(&e, false), 0xff);
	i2c_stop(&e);

	/* Current address read */
	i2c_start(&e);
	CHECK_EQ(i2c_send(&e, 0xa1), 1);
	CHECK_EQ(e.addr, 0x1282);
	i2c_receive(&e, false);
	i2c_stop(&e);
}

static void host_send(struct serial *s, uint8_t byte)
{
	s->rx.data[(s->rx.head + s->rx.count++) % SERIAL_FIFO] = byte;
}

static void acia_ticks(struct acia *acia, unsigned count)
{
	while (count-- != 0) {
		acia_tick(acia);
	}
}

static void test_acia(void)
{
	static struct serial line;
	struct acia acia;

	/* Collect output in the queue, without moving it anywhere */
	serial_open(&line, "test", "none");
	line.fdOut = 1;
	acia_init(&acia, &line);
	CHECK_EQ(acia_read(&acia, 1), 0x10);

	/* 9600 8N1, a character takes 10 * 192 cycles */
	acia_write(&acia, 3, 0x1e);
	acia_write(&acia, 2, 0x09);
	acia_write(&acia, 0, 'a');
	CHECK_EQ(acia_read(&acia, 1), 0x00);
	acia_tick(&acia);
	CHECK_EQ(acia_read(&acia, 1), 0x10);
	acia_write(&acia, 0, 'b');
	acia_ticks(&acia, 1919);
	CHECK_EQ(line.tx.count, 0);
	CHECK_EQ(acia_read(&acia, 1), 0x00);
	acia_tick(&acia);
	CHECK_EQ(line.tx.count, 1);
	CHECK_EQ(acia_read(&acia, 1), 0x10);
	acia_ticks(&acia, 1920);
	CHECK_EQ(line.tx.count, 2);
	CHECK_EQ(line.tx.data[1], 'b');

	/* Reception with an interrupt */
	host_send(&line, 'x');
	acia_ticks(&acia, 1920);
	CHECK_EQ(acia.irq, 0);
	acia_tick(&acia);
	CHECK_EQ(acia.irq, 1);
	CHECK_EQ(acia_read(&acia, 1), 0x98);
	CHECK_EQ(acia.irq, 0);
	CHECK_EQ(acia_read(&acia, 0), 'x');
	CHECK_EQ(acia_read(&acia, 1), 0x10);

	/* Overrun keeps the old character */
	host_send(&line, '1');
	host_send(&line, '2');
	acia_ticks(&acia, 2 * 1920 + 1);
	CHECK_EQ(acia_read(&acia, 1), 0x9c);
	CHECK_EQ(acia_read(&acia, 0), '1');
	CHECK_EQ(acia_read(&acia, 1), 0x10);

	/* Transmitter interrupt */
	acia_write(&acia, 2, 0x07);
	CHECK_EQ(acia.irq, 1);
	acia_read(&acia, 1);
	acia_write(&acia, 0, 'c');
	CHECK_EQ(acia.irq, 0);
	acia_tick(&acia);
	CHECK_EQ(acia.irq, 1);

	/* Disabled receiver leaves data in the queue */
	acia_reset(&acia);
	host_send(&line, 'y');
	acia_ticks(&acia, 100000);
	CHECK_EQ(line.rx.count, 1);
}

int main(void)
{
	test_vga();
	test_keyboard();
	test_via();
	test_eeprom();
	test_acia();

	return test_failed;
}
