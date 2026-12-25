/* FellaPC simulator - CPU core: simak65 (NMOS 6502), whole instructions
 *
 * simak65 makes a bus access in every cycle, so the other chips still advance
 * cycle by cycle, but a step can't end in the middle of an instruction.
 */

#include <stdlib.h>

#include <simak65.h>

#include "cpu.h"

#define FLAG_UNUSED 0x20

struct cpu {
	struct simak65_cpu core;
	bool reset; /* do the reset sequence in the next step */
};

static uint8_t cpu_noRead(void *ctx, uint16_t addr)
{
	(void)ctx;
	(void)addr;
	return 0xff;
}

static void cpu_noWrite(void *ctx, uint16_t addr, uint8_t data)
{
	(void)ctx;
	(void)addr;
	(void)data;
}

struct cpu *cpu_create(const struct cpu_bus *bus)
{
	struct cpu *cpu = calloc(1, sizeof(*cpu));

	if (cpu != NULL) {
		/* simak65_init() does the reset sequence at once. The machine isn't ready
		 * for bus accesses yet, so keep them away from it. */
		cpu->core.bus.read = cpu_noRead;
		cpu->core.bus.write = cpu_noWrite;
		simak65_init(&cpu->core);

		cpu->core.bus.ctx = bus->ctx;
		cpu->core.bus.read = bus->read;
		cpu->core.bus.write = bus->write;
		cpu_reset(cpu);
	}

	return cpu;
}

void cpu_destroy(struct cpu *cpu)
{
	free(cpu);
}

void cpu_reset(struct cpu *cpu)
{
	cpu->reset = true;
}

unsigned cpu_step(struct cpu *cpu)
{
	unsigned long start = cpu->core.cycles;

	if (cpu->reset) {
		cpu->reset = false;
		simak65_rst(&cpu->core);
	}
	else {
		simak65_step(&cpu->core);
	}

	return (unsigned)(cpu->core.cycles - start);
}

void cpu_setIrq(struct cpu *cpu, bool asserted)
{
	simak65_irq(&cpu->core, asserted);
}

void cpu_setNmi(struct cpu *cpu, bool asserted)
{
	simak65_nmi(&cpu->core, asserted);
}

bool cpu_atInstruction(const struct cpu *cpu)
{
	return !cpu->reset;
}

void cpu_getRegs(const struct cpu *cpu, struct cpu_regs *regs)
{
	regs->pc = cpu->core.reg.pc;
	regs->a = cpu->core.reg.a;
	regs->x = cpu->core.reg.x;
	regs->y = cpu->core.reg.y;
	regs->sp = cpu->core.reg.sp;
	/* This bit always reads as 1, but simak65 drops it in PLP and RTI */
	regs->flags = cpu->core.reg.flags | FLAG_UNUSED;
}

void cpu_jump(struct cpu *cpu, uint16_t pc)
{
	cpu->reset = false;
	cpu->core.reg.pc = pc;
	cpu->core.reg.sp = 0xff;
}
