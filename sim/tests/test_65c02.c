/* FellaPC simulator - tests of the 65C02 instructions, for cores that have them */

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

static void test_cpu(void)
{
	/* What differs 65C02 from the NMOS 6502 */
	memset(rom, 0xea, sizeof(rom));
	CODE(0x8000,
		0xa2, 0xff, 0x9a,       /* LDX #$ff, TXS */
		0x64, 0x20,             /* STZ $20 */
		0x80, 0x01, 0xdb,       /* BRA +1, STP */
		0xda, 0x7a, 0x84, 0x22, /* PHX, PLY, STY $22 */
		0xdb);                  /* STP */
	start();
	m.ram[0x20] = 0xaa;
	machine_run(&m, 1000);

	CHECK_EQ(m.ram[0x20], 0);
	CHECK_EQ(m.ram[0x22], 0xff);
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

static void test_debugger(void)
{
	struct debugger d;

	memset(rom, 0xea, sizeof(rom));
	CODE(0x8000, 0xa0, 0x05, 0xdb); /* LDY #5, STP */
	start();
	debugger_init(&d);
	debugger_pause(&d, &m);
	debugger_command(&d, &m, debugger_step);
	CHECK_EQ(d.waiting, 0);
	debugger_command(&d, &m, debugger_step);
	CHECK_EQ(d.waiting, 1);
	machine_destroy(&m);
}

int main(void)
{
	test_cpu();
	test_wai();
	test_debugger();

	return test_failed;
}
