/* FellaPC simulator - runs a self-checking 64 KiB image on the bare CPU core
 *
 * The program has to end with a jump to itself, at the given address if it
 * was successful. Usage: cpu_image FILE START SUCCESS
 */

#include <stdio.h>
#include <stdlib.h>

#include "../src/cpu.h"

#define MAX_CYCLES 500000000ull

static uint8_t mem[0x10000];

static uint8_t bus_read(void *ctx, uint16_t addr)
{
	(void)ctx;
	return mem[addr];
}

static void bus_write(void *ctx, uint16_t addr, uint8_t data)
{
	(void)ctx;
	mem[addr] = data;
}

int main(int argc, char *argv[])
{
	const struct cpu_bus bus = { NULL, bus_read, bus_write };
	unsigned long long cycles = 0, since = 0;
	uint16_t pc = 0, success;
	struct cpu_regs regs;
	struct cpu *cpu;
	FILE *file;

	if (argc != 4 || (file = fopen(argv[1], "rb")) == NULL) {
		fprintf(stderr, "Usage: %s FILE START SUCCESS\n", argv[0]);
		return 2;
	}
	if (fread(mem, 1, sizeof(mem), file) != sizeof(mem)) {
		fprintf(stderr, "%s: expected 65536 bytes\n", argv[1]);
		return 2;
	}
	fclose(file);
	success = (uint16_t)strtoul(argv[3], NULL, 0);

	cpu = cpu_create(&bus);
	cpu_jump(cpu, (uint16_t)strtoul(argv[2], NULL, 0));

	/* Finished if the same instruction is executed for a long time */
	while (cycles < MAX_CYCLES && since < 1000) {
		unsigned length = cpu_step(cpu);

		cycles += length;
		since += length;
		if (cpu_atInstruction(cpu)) {
			cpu_getRegs(cpu, &regs);
			if (regs.pc != pc) {
				pc = regs.pc;
				since = 0;
			}
		}
	}
	cpu_destroy(cpu);

	printf("Stopped at 0x%04x after %llu cycles, expected 0x%04x\n", pc, cycles, success);

	return (pc == success && since >= 1000) ? 0 : 1;
}
