/* FellaPC simulator - CPU core interface
 *
 * This is the only thing the rest of the simulator knows about the CPU.
 * To use another core, add cpu_<name>.c that implements these functions and
 * configure with -DFELLASIM_CPU=<name>.
 */

#ifndef FELLASIM_CPU_H_
#define FELLASIM_CPU_H_

#include <stdbool.h>
#include <stdint.h>

/* Bus as seen by the CPU. Every call is one clock cycle: the machine advances
 * all other chips before it serves the access. */
struct cpu_bus {
	void *ctx;
	uint8_t (*read)(void *ctx, uint16_t addr);
	void (*write)(void *ctx, uint16_t addr, uint8_t data);
};

struct cpu_regs {
	uint16_t pc;
	uint8_t a, x, y, sp, flags;
};

struct cpu;

struct cpu *cpu_create(const struct cpu_bus *bus);

void cpu_destroy(struct cpu *cpu);

/* RESB pulse. The core fetches the reset vector on the following steps. */
void cpu_reset(struct cpu *cpu);

/* Run at least one cycle and at most one instruction (or interrupt entry).
 * Returns the number of cycles it took. This may be more than the number of bus
 * calls made, for cores that don't emit dummy accesses: the machine then
 * advances the other chips by the difference. */
unsigned cpu_step(struct cpu *cpu);

/* Interrupt inputs, true = asserted (pin low). IRQ is level triggered and the
 * core has to honour the I flag, NMI is taken once on each false -> true
 * change. Called from inside of the bus callbacks, once every cycle. */
void cpu_setIrq(struct cpu *cpu, bool asserted);

void cpu_setNmi(struct cpu *cpu, bool asserted);

/* True if the next step starts an instruction, so the simulation can be paused
 * with registers in a consistent state */
bool cpu_atInstruction(const struct cpu *cpu);

/* Debugger and tests only. Meaningful between instructions. */
void cpu_getRegs(const struct cpu *cpu, struct cpu_regs *regs);

/* Continue execution from the given address, with SP = 0xff. Tests only. */
void cpu_jump(struct cpu *cpu, uint16_t pc);

#endif /* FELLASIM_CPU_H_ */
