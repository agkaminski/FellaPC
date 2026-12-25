/* FellaPC simulator - view of the paused computer: CPU registers and memory */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "debugger.h"

#define VIEW (DEBUGGER_ROWS * DEBUGGER_BYTES)

#define LINE_MEMORY 8

static const uint32_t debugger_size[debugger_spaces] = {
	0x10000, sizeof(((struct vga *)0)->ram), EEPROM_SIZE
};

static const char *const debugger_name[debugger_spaces] = {
	"CPU address space", "Video RAM (row * 80h + column)", "EEPROM"
};

void debugger_init(struct debugger *d)
{
	memset(d, 0, sizeof(*d));
}

static void debugger_scroll(struct debugger *d, int64_t top)
{
	int64_t last = (int64_t)debugger_size[d->space] - VIEW;

	if (top < 0) {
		top = 0;
	}
	if (top > last) {
		top = last;
	}
	d->top[d->space] = (uint32_t)top & ~(uint32_t)(DEBUGGER_BYTES - 1);
}

/* Show the address in the CPU space, move the view only if needed */
static void debugger_show(struct debugger *d, uint16_t addr)
{
	uint32_t top = d->top[debugger_cpu];

	d->space = debugger_cpu;
	if (addr < top || addr >= top + VIEW) {
		debugger_scroll(d, (int64_t)addr - VIEW / 4);
	}
}

void debugger_pause(struct debugger *d, struct machine *m)
{
	d->waiting = !machine_finishInstruction(m);
	d->inputLen = 0;
}

void debugger_digit(struct debugger *d, char c)
{
	if (c >= 'a' && c <= 'f') {
		c = (char)(c - 'a' + 'A');
	}
	if (((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F')) && d->inputLen < 4) {
		d->input[d->inputLen++] = c;
	}
}

void debugger_command(struct debugger *d, struct machine *m, enum debugger_command command)
{
	int64_t top = d->top[d->space];
	struct cpu_regs regs;

	switch (command) {
		case debugger_lineUp:
			debugger_scroll(d, top - DEBUGGER_BYTES);
			break;
		case debugger_lineDown:
			debugger_scroll(d, top + DEBUGGER_BYTES);
			break;
		case debugger_pageUp:
			debugger_scroll(d, top - 0x100);
			break;
		case debugger_pageDown:
			debugger_scroll(d, top + 0x100);
			break;
		case debugger_home:
			debugger_scroll(d, 0);
			break;
		case debugger_end:
			debugger_scroll(d, debugger_size[d->space]);
			break;
		case debugger_nextSpace:
			d->space = (d->space + 1) % debugger_spaces;
			break;
		case debugger_gotoPc:
			cpu_getRegs(m->cpu, &regs);
			debugger_show(d, regs.pc);
			break;
		case debugger_gotoStack:
			cpu_getRegs(m->cpu, &regs);
			debugger_show(d, 0x100 | regs.sp);
			break;
		case debugger_step:
			d->waiting = !machine_stepInstruction(m);
			break;
		case debugger_enter:
			if (d->inputLen != 0) {
				d->input[d->inputLen] = '\0';
				debugger_scroll(d, strtol(d->input, NULL, 16));
				d->inputLen = 0;
			}
			break;
		case debugger_erase:
			if (d->inputLen != 0) {
				--d->inputLen;
			}
			break;
	}
}

static uint8_t debugger_peek(const struct debugger *d, const struct machine *m, uint32_t addr)
{
	switch (d->space) {
		case debugger_video:
			return m->vga.ram[addr >> 7][addr & 0x7f];
		case debugger_eeprom:
			return m->eeprom.mem[addr];
		default:
			return machine_peek(m, (uint16_t)addr);
	}
}

static void print(uint8_t line[DEBUGGER_COLS], unsigned col, const char *format, ...)
{
	char buff[DEBUGGER_COLS + 1];
	va_list args;

	va_start(args, format);
	vsnprintf(buff, sizeof(buff), format, args);
	va_end(args);

	for (unsigned i = 0; buff[i] != '\0' && col < DEBUGGER_COLS; ++i, ++col) {
		line[col] = (uint8_t)buff[i];
	}
}

static void highlight(uint8_t line[DEBUGGER_COLS], unsigned col, unsigned count)
{
	while (count-- != 0) {
		line[col++] |= 0x80;
	}
}

static void debugger_renderCpu(const struct debugger *d, const struct machine *m,
	const struct cpu_regs *regs, uint8_t text[DEBUGGER_LINES][DEBUGGER_COLS])
{
	static const char names[] = "NV-BDIZC";
	char flags[9] = "";

	for (int i = 0; i < 8; ++i) {
		flags[i] = ((regs->flags >> (7 - i)) & 1) ? names[i] : '.';
	}

	print(text[1], 1, "PC    A   X   Y   SP   P   Flags      IRQ  NMI  Cycles");
	print(text[2], 1, "%04X  %02X  %02X  %02X  %02X   %02X  %s   %-3s  %-3s  %llu", regs->pc, regs->a,
		regs->x, regs->y, regs->sp, regs->flags, flags,
		(via_irq(&m->via) || m->usb.irq || m->rs232.irq) ? "on" : "off",
		m->vga.vblank ? "on" : "off", (unsigned long long)m->cycles);

	print(text[4], 1, "At PC: %02X %02X %02X   Stack:", machine_peek(m, regs->pc),
		machine_peek(m, (uint16_t)(regs->pc + 1)), machine_peek(m, (uint16_t)(regs->pc + 2)));
	for (unsigned i = 1; i <= 8 && regs->sp + i <= 0xff; ++i) {
		print(text[4], 23 + 3 * i, "%02X", m->ram[0x100 + regs->sp + i]);
	}
	print(text[4], 53, "VRA %02X  VSCRL %02X  Font %u", m->vga.row, m->vga.scroll, m->vga.bank);

	if (d->waiting) {
		print(text[5], 1, "CPU is stopped by WAI or STP");
	}
}

static void debugger_renderMemory(const struct debugger *d, const struct machine *m,
	const struct cpu_regs *regs, uint8_t text[DEBUGGER_LINES][DEBUGGER_COLS])
{
	print(text[LINE_MEMORY - 1], 1, "%s", debugger_name[d->space]);

	for (unsigned row = 0; row < DEBUGGER_ROWS; ++row) {
		uint32_t base = d->top[d->space] + row * DEBUGGER_BYTES;
		uint8_t *line = text[LINE_MEMORY + row];

		print(line, 1, "%04X", base);
		for (unsigned i = 0; i < DEBUGGER_BYTES; ++i) {
			uint32_t addr = base + i;
			uint8_t data = debugger_peek(d, m, addr);
			unsigned col = 7 + 3 * i + (i >= 8);

			print(line, col, "%02X", data);
			line[58 + i] = (data >= 0x20 && data < 0x7f) ? data : '.';
			if (d->space == debugger_cpu && (addr == regs->pc || addr == (0x100u | regs->sp))) {
				highlight(line, col, 2);
			}
		}
	}
}

void debugger_render(const struct debugger *d, const struct machine *m,
	uint8_t text[DEBUGGER_LINES][DEBUGGER_COLS])
{
	struct cpu_regs regs;

	memset(text, ' ', DEBUGGER_LINES * DEBUGGER_COLS);
	cpu_getRegs(m->cpu, &regs);

	debugger_renderCpu(d, m, &regs, text);
	debugger_renderMemory(d, m, &regs, text);

	if (d->inputLen != 0) {
		print(text[DEBUGGER_LINES - 2], 1, "Go to address: %.*s_   (Enter)", (int)d->inputLen, d->input);
	}
	else {
		print(text[DEBUGGER_LINES - 2], 1,
			"0-F address  Arrows/PgUp/PgDn/Home/End move  Tab memory  P to PC  K to stack");
		print(text[DEBUGGER_LINES - 1], 1, "S step  Pause or Ctrl+Alt+P resume");
	}
}
