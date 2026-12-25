/* FellaPC simulator - tests of the CPU, the memory map and interrupts, by
 * running small programs */

#include <string.h>

#include "debugger.h"
#include "machine.h"
#include "test.h"

static struct machine m;
static uint8_t rom[MACHINE_ROM_SIZE];

#define CODE(addr, ...) do { \
		static const uint8_t code_[] = { __VA_ARGS__ }; \
		memcpy(rom + (addr) - 0x8000, code_, sizeof(code_)); \
	} while (0)

static void start(void)
{
	/* NMI: INC $f0, RTI. IRQ: INC $f1, LDA $7004 (clears T1), RTI. */
	CODE(0x9000, 0xe6, 0xf0, 0x40);
	CODE(0x9100, 0xe6, 0xf1, 0xad, 0x04, 0x70, 0x40);
	CODE(0xfffa, 0x00, 0x90, 0x00, 0x80, 0x00, 0x91);
	CHECK_EQ(machine_init(&m, rom, keyboard_63), 1);
}

static void test_memoryMap(void)
{
	memset(rom, 0xea, sizeof(rom));
	CODE(0x8000,
		0xa9, 0x42,             /* LDA #$42 */
		0x8d, 0xff, 0x5f,       /* STA $5fff - the end of RAM */
		0x8d, 0x00, 0xa0,       /* STA $a000 - ROM, no effect */
		0xa9, 0xc5,             /* LDA #$c5 */
		0x8d, 0xff, 0x67,       /* STA $67ff - VRA mirror, only 6 bits */
		0x8d, 0x82, 0x63,       /* STA $6382 - VDATA mirror, column 2 */
		0xad, 0x02, 0x60,       /* LDA $6002 */
		0x85, 0x10,             /* STA $10 */
		0xad, 0x00, 0x7c,       /* LDA $7c00 - nothing there */
		0x85, 0x11,             /* STA $11 */
		0xad, 0x00, 0x64,       /* LDA $6400 - latches the idle bus in VRA */
		0x85, 0x12,             /* STA $12 */
		0xa9, 0x33,             /* LDA #$33 */
		0x8d, 0x00, 0x60,       /* STA $6000 */
		0xa9, 0x87,             /* LDA #$87 */
		0x8d, 0x00, 0x68,       /* STA $6800 */
		0xad, 0x31, 0x6c,       /* LDA $6c31 - keyboard mirror, column 1 */
		0x85, 0x13,             /* STA $13 */
		0xad, 0x00, 0xa0,       /* LDA $a000 */
		0x85, 0x14,             /* STA $14 */
		0xdb);                  /* STP */
	start();
	keyboard_key(&m.keyboard, 0x14, true); /* Q */
	machine_run(&m, 1000);

	CHECK_EQ(m.ram[0x5fff], 0x42);
	CHECK_EQ(m.ram[0x10], 0xc5);
	CHECK_EQ(m.vga.ram[5][2], 0xc5);
	CHECK_EQ(m.ram[0x11], 0xff);
	CHECK_EQ(m.ram[0x12], 0xff);
	CHECK_EQ(m.vga.ram[63][0], 0x33);
	CHECK_EQ(m.vga.scroll, 7);
	CHECK_EQ(m.ram[0x13], 0xfd);
	CHECK_EQ(m.ram[0x14], 0xea);
	machine_destroy(&m);
}

static void test_cpu(void)
{
	/* What differs 65C02 from the NMOS 6502 and flags of PLA */
	memset(rom, 0xea, sizeof(rom));
	CODE(0x8000,
		0xa2, 0xff, 0x9a,       /* LDX #$ff, TXS */
		0xa9, 0x55, 0x85, 0x20, /* LDA #$55, STA $20 */
		0x64, 0x20,             /* STZ $20 */
		0xa9, 0x33, 0x48,       /* LDA #$33, PHA */
		0xa0, 0x00,             /* LDY #0 - sets Z */
		0x68,                   /* PLA - clears Z */
		0xd0, 0x01,             /* BNE +1 */
		0xdb,                   /* STP */
		0x85, 0x21,             /* STA $21 */
		0xa9, 0x34, 0x85, 0xff, /* LDA #$34, STA $ff */
		0xa9, 0x02, 0x85, 0x00, /* LDA #$02, STA $00 */
		0xa9, 0x77, 0x91, 0xff, /* LDA #$77, STA ($ff),Y - pointer wraps to $00 */
		0x80, 0x01, 0xdb,       /* BRA +1, STP */
		0xda, 0x7a, 0x84, 0x22, /* PHX, PLY, STY $22 */
		0xdb);
	start();
	m.ram[0x20] = 0xaa;
	machine_run(&m, 1000);

	CHECK_EQ(m.ram[0x20], 0);
	CHECK_EQ(m.ram[0x21], 0x33);
	CHECK_EQ(m.ram[0x0234], 0x77);
	CHECK_EQ(m.ram[0x22], 0xff);
	machine_destroy(&m);
}

static void test_interrupts(void)
{
	memset(rom, 0xea, sizeof(rom));
	CODE(0x8000,
		0xa2, 0xff, 0x9a,       /* LDX #$ff, TXS */
		0xa9, 0x40,             /* LDA #$40 */
		0x8d, 0x0b, 0x70,       /* STA $700b - T1 free running */
		0xa9, 0xc0,             /* LDA #$c0 */
		0x8d, 0x0e, 0x70,       /* STA $700e - enable T1 interrupt */
		0xa9, 0xfe,             /* LDA #$fe */
		0x8d, 0x04, 0x70,       /* STA $7004 */
		0xa9, 0x47,             /* LDA #$47 */
		0x8d, 0x05, 0x70,       /* STA $7005 - $47fe + 2 = 18432 cycles, 10 ms */
		0x58,                   /* CLI */
		0xcb,                   /* WAI */
		0x80, 0xfd);            /* BRA -3 */
	start();
	machine_run(&m, MACHINE_HZ + 1000);

	CHECK_EQ(m.ram[0xf0], 60);
	CHECK_EQ(m.ram[0xf1], 100);

	/* Reset button keeps RAM, but stops the timer */
	machine_reset(&m);
	CHECK_EQ(m.via.ier, 0);
	machine_run(&m, 100);
	CHECK_EQ(m.ram[0xf1], 100);
	CHECK_EQ(m.via.ier, 0x40);
	machine_destroy(&m);
}

static void test_wai(void)
{
	/* Handlers count, and WAI has to wait for each of them */
	memset(rom, 0xea, sizeof(rom));
	CODE(0x8000,
		0xa2, 0xff, 0x9a,       /* LDX #$ff, TXS */
		0xcb,                   /* WAI - for NMI */
		0xa5, 0xf0, 0x85, 0x20, /* LDA $f0, STA $20 - handler was the first */
		0xcb,                   /* WAI - vertical blank still lasts, needs an edge */
		0xe6, 0x21,             /* INC $21 */
		0xa9, 0xc0,             /* LDA #$c0 */
		0x8d, 0x0e, 0x70,       /* STA $700e */
		0x9c, 0x04, 0x70,       /* STZ $7004 */
		0xa9, 0x01,             /* LDA #$01 */
		0x8d, 0x05, 0x70,       /* STA $7005 - T1 = 256 cycles */
		0x78,                   /* SEI */
		0xcb,                   /* WAI - masked IRQ, continues without the handler */
		0xe6, 0x22,             /* INC $22 */
		0xdb,                   /* STP */
		0xe6, 0x23);            /* INC $23 */
	start();
	machine_run(&m, 28000);
	CHECK_EQ(m.ram[0x20], 0);
	CHECK_EQ(m.ram[0xf0], 0);
	machine_run(&m, 1000);
	CHECK_EQ(m.ram[0xf0], 1);
	CHECK_EQ(m.ram[0x20], 1);
	CHECK_EQ(m.ram[0x21], 0);
	machine_run(&m, 29500);
	CHECK_EQ(m.ram[0x21], 0);
	machine_run(&m, 1200);
	CHECK_EQ(m.ram[0xf0], 2);
	CHECK_EQ(m.ram[0x21], 1);
	CHECK_EQ(m.ram[0xf1], 0);
	CHECK_EQ(m.ram[0x22], 1);

	/* Only reset ends STP */
	machine_run(&m, 100000);
	CHECK_EQ(m.ram[0xf0], 2);
	CHECK_EQ(m.ram[0x23], 0);
	machine_reset(&m);
	machine_run(&m, 32000);
	CHECK_EQ(m.ram[0xf0], 3);
	machine_destroy(&m);
}

static void test_serial(void)
{
	/* Echo on both ports, with bit 5 inverted */
	memset(rom, 0xea, sizeof(rom));
	CODE(0x8000,
		0xa9, 0x1f,             /* LDA #$1f - 19200 8N1 */
		0x8d, 0x03, 0x74,       /* STA $7403 */
		0x8d, 0x03, 0x78,       /* STA $7803 */
		0xa9, 0x0b,             /* LDA #$0b */
		0x8d, 0x02, 0x74,       /* STA $7402 */
		0x8d, 0x02, 0x78,       /* STA $7802 */
		0xa9, 0x08,             /* loop: LDA #$08 */
		0x2c, 0x01, 0x74,       /* BIT $7401 */
		0xf0, 0x08,             /* BEQ +8 */
		0xad, 0x00, 0x74,       /* LDA $7400 */
		0x49, 0x20,             /* EOR #$20 */
		0x8d, 0x00, 0x74,       /* STA $7400 */
		0xa9, 0x08,             /* LDA #$08 */
		0x2c, 0x01, 0x78,       /* BIT $7801 */
		0xf0, 0xea,             /* BEQ loop */
		0xad, 0x00, 0x78,       /* LDA $7800 */
		0x49, 0x20,             /* EOR #$20 */
		0x8d, 0x00, 0x78,       /* STA $7800 */
		0x80, 0xe0);            /* BRA loop */
	start();
	m.usbLine.fdOut = 1;
	m.rs232Line.fdOut = 1;
	memcpy(m.usbLine.rx.data, "Usb", 3);
	m.usbLine.rx.count = 3;
	memcpy(m.rs232Line.rx.data, "Serial", 6);
	m.rs232Line.rx.count = 6;
	machine_run(&m, 20000);

	CHECK_EQ(m.usbLine.tx.count, 3);
	CHECK_EQ(memcmp(m.usbLine.tx.data, "uSB", 3), 0);
	CHECK_EQ(m.rs232Line.tx.count, 6);
	CHECK_EQ(memcmp(m.rs232Line.tx.data, "sERIAL", 6), 0);
	machine_destroy(&m);
}

static void test_debugger(void)
{
	static struct machine before;
	uint8_t text[DEBUGGER_LINES][DEBUGGER_COLS];
	struct debugger d;
	struct cpu_regs regs;

	memset(rom, 0xea, sizeof(rom));
	CODE(0x8000,
		0xa2, 0xfe, 0x9a,       /* LDX #$fe, TXS */
		0xa9, 0x80,             /* LDA #$80 */
		0x8d, 0x34, 0x12,       /* STA $1234 */
		0xa0, 0x05,             /* LDY #5 */
		0xdb);                  /* STP */
	start();
	debugger_init(&d);
	debugger_pause(&d, &m);
	cpu_getRegs(m.cpu, &regs);
	CHECK_EQ(regs.pc, 0x8000);

	debugger_command(&d, &m, debugger_step);
	debugger_command(&d, &m, debugger_step);
	debugger_command(&d, &m, debugger_step);
	cpu_getRegs(m.cpu, &regs);
	CHECK_EQ(regs.pc, 0x8005);
	CHECK_EQ(regs.a, 0x80);
	CHECK_EQ(regs.x, 0xfe);
	CHECK_EQ(regs.sp, 0xfe);
	CHECK_EQ(regs.flags & 0x82, 0x80);
	CHECK_EQ(m.ram[0x1234], 0);

	/* Pause in the middle of STA finishes it */
	machine_run(&m, 1);
	CHECK_EQ(cpu_atInstruction(m.cpu), 0);
	debugger_pause(&d, &m);
	cpu_getRegs(m.cpu, &regs);
	CHECK_EQ(regs.pc, 0x8008);
	CHECK_EQ(m.ram[0x1234], 0x80);

	/* Go to $1234 and look around, nothing may change */
	m.usb.irq = true;
	m.via.ifr = 0x40;
	before = m;
	debugger_digit(&d, '1');
	debugger_digit(&d, '2');
	debugger_digit(&d, '3');
	debugger_digit(&d, 'x');
	debugger_digit(&d, '4');
	debugger_command(&d, &m, debugger_enter);
	debugger_render(&d, &m, text);
	CHECK_EQ(memcmp(text[2], " 8008  80  FE  00  FE ", 22), 0);
	CHECK_EQ(memcmp(text[8], " 1230  00 00 00 00 80 00", 24), 0);
	for (uint32_t addr = 0; addr < 0x10000; ++addr) {
		machine_peek(&m, (uint16_t)addr);
	}
	CHECK_EQ(machine_peek(&m, 0x7401), 0x90);
	CHECK_EQ(machine_peek(&m, 0x700d), 0x40);
	for (int i = 0; i < 3; ++i) {
		debugger_command(&d, &m, debugger_nextSpace);
		debugger_command(&d, &m, debugger_end);
		debugger_render(&d, &m, text);
	}
	CHECK_EQ(memcmp(text[8 + DEBUGGER_ROWS - 1], " FFF0  ", 7), 0);
	debugger_command(&d, &m, debugger_gotoPc);
	debugger_render(&d, &m, text);
	CHECK_EQ(memcmp(&m, &before, sizeof(m)), 0);

	/* STP */
	debugger_command(&d, &m, debugger_step);
	CHECK_EQ(d.waiting, 0);
	debugger_command(&d, &m, debugger_step);
	CHECK_EQ(d.waiting, 1);
	machine_destroy(&m);
}

int main(void)
{
	test_memoryMap();
	test_cpu();
	test_interrupts();
	test_wai();
	test_serial();
	test_debugger();

	return test_failed;
}
