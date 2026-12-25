/* FellaPC simulator - CPU core: qe6502 (WDC 65C02 model), cycle by cycle
 *
 * WAI and STP are not implemented in qe6502, it executes them as NOPs. They are
 * added here, by not letting the core past the opcode.
 */

#include <stdlib.h>

#include <qe6502/qe6502.h>

#include "cpu.h"

struct cpu {
	struct cpu_bus bus;
	qe6502_t core;
	qe6502_tick_t tick; /* bus request to be served in the next cycle */
	enum { cpu_running, cpu_waiting, cpu_stopped } state;
	bool irq, nmi;
	bool nmiPending; /* NMI was asserted, but not served yet */
};

#define OPCODE_WAI 0xcb
#define OPCODE_STP 0xdb
#define NMI_VECTOR 0xfffa

struct cpu *cpu_create(const struct cpu_bus *bus)
{
	struct cpu *cpu = calloc(1, sizeof(*cpu));

	if (cpu != NULL) {
		cpu->bus = *bus;
		cpu->core = qe6502_setup(qe6502_model_wdc);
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
	cpu->tick = qe6502_restart(&cpu->core);
	cpu->state = cpu_running;
	cpu->nmiPending = false;

	/* Restart clears the inputs */
	qe6502_irq_assert(&cpu->core, cpu->irq);
	qe6502_nmi_assert(&cpu->core, cpu->nmi);
}

/* Fetched WAI or STP. Called again in each cycle of waiting. */
static void cpu_halt(struct cpu *cpu, uint8_t opcode)
{
	qe6502_t next = cpu->core;
	qe6502_tick_t tick = qe6502_tick(&next, opcode);

	/* PC doesn't move if an interrupt is taken instead of the instruction */
	bool interrupted = cpu->state == cpu_running && tick.address == cpu->tick.address;

	if (!interrupted && opcode == OPCODE_STP) {
		cpu->state = cpu_stopped;
	}
	else if (interrupted || cpu->irq || cpu->nmiPending) {
		/* IRQ ends waiting also when it's masked */
		cpu->core = next;
		cpu->tick = tick;
		cpu->state = cpu_running;
	}
	else {
		/* Stay before the instruction, but keep watching for an edge of NMI */
		cpu->core.interrupts = next.interrupts;
		cpu->core.service_mode = next.service_mode;
		cpu->state = cpu_waiting;
	}
}

unsigned cpu_step(struct cpu *cpu)
{
	uint8_t data;

	if (cpu->state != cpu_running) {
		cpu->bus.read(cpu->bus.ctx, (uint16_t)(cpu->tick.address + 1));
		if (cpu->state == cpu_waiting) {
			cpu_halt(cpu, OPCODE_WAI);
		}
		return 1;
	}

	if (qe6502_is_write(cpu->tick)) {
		data = cpu->tick.bus;
		cpu->bus.write(cpu->bus.ctx, cpu->tick.address, data);
	}
	else {
		data = cpu->bus.read(cpu->bus.ctx, cpu->tick.address);
		if (cpu->tick.address == NMI_VECTOR) {
			cpu->nmiPending = false;
		}
		if ((data == OPCODE_WAI || data == OPCODE_STP) && cpu_atInstruction(cpu)) {
			cpu_halt(cpu, data);
			return 1;
		}
	}

	cpu->tick = qe6502_tick(&cpu->core, data);

	return 1;
}

void cpu_setIrq(struct cpu *cpu, bool asserted)
{
	cpu->irq = asserted;
	qe6502_irq_assert(&cpu->core, asserted);
}

void cpu_setNmi(struct cpu *cpu, bool asserted)
{
	if (asserted && !cpu->nmi) {
		cpu->nmiPending = true;
	}
	cpu->nmi = asserted;
	qe6502_nmi_assert(&cpu->core, asserted);
}

bool cpu_atInstruction(const struct cpu *cpu)
{
	/* The reset sequence starts with a fake fetch */
	return cpu->state == cpu_running && qe6502_is_fetch(cpu->tick) && !qe6502_is_reset(cpu->tick);
}

void cpu_getRegs(const struct cpu *cpu, struct cpu_regs *regs)
{
	/* On opcode fetch the address on the bus is the current instruction */
	regs->pc = qe6502_is_fetch(cpu->tick) ? cpu->tick.address : qe6502_get_pc(&cpu->core);
	regs->a = qe6502_get_a(&cpu->core);
	regs->x = qe6502_get_x(&cpu->core);
	regs->y = qe6502_get_y(&cpu->core);
	regs->sp = qe6502_get_s(&cpu->core);
	regs->flags = qe6502_get_p(&cpu->core);
}

void cpu_jump(struct cpu *cpu, uint16_t pc)
{
	qe6502_restart(&cpu->core);
	cpu->tick = qe6502_goto(&cpu->core, pc);
	qe6502_set_s(&cpu->core, 0xff);
}
