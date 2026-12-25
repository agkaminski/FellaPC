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
	/* Both sequences access the bus, so they're done in the next step */
	enum { cpu_running, cpu_resetting, cpu_poweringUp } state;
};

struct cpu *cpu_create(const struct cpu_bus *bus)
{
	struct cpu *cpu = calloc(1, sizeof(*cpu));

	if (cpu != NULL) {
		cpu->core.bus.ctx = bus->ctx;
		cpu->core.bus.read = bus->read;
		cpu->core.bus.write = bus->write;
		cpu->state = cpu_poweringUp;
	}

	return cpu;
}

void cpu_destroy(struct cpu *cpu)
{
	free(cpu);
}

void cpu_reset(struct cpu *cpu)
{
	/* Powering up includes a reset */
	if (cpu->state == cpu_running) {
		cpu->state = cpu_resetting;
	}
}

unsigned cpu_step(struct cpu *cpu)
{
	unsigned long start = cpu->core.cycles;

	switch (cpu->state) {
		case cpu_poweringUp:
			/* Clears the cycle counter */
			start = 0;
			simak65_init(&cpu->core);
			break;
		case cpu_resetting:
			simak65_rst(&cpu->core);
			break;
		case cpu_running:
			simak65_step(&cpu->core);
			break;
	}
	cpu->state = cpu_running;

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
	return cpu->state == cpu_running;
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
	if (cpu->state != cpu_running) {
		cpu_step(cpu);
	}
	cpu->core.reg.pc = pc;
	cpu->core.reg.sp = 0xff;
}
