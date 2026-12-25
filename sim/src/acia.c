/* FellaPC simulator - 6551 ACIA
 *
 * Characters take as much time as on the real line. DCD, DSR and CTS are always
 * active, so there are no modem status interrupts. The host never causes parity
 * nor framing errors. Data from the host waits until the receiver is enabled.
 */

#include <string.h>

#include "acia.h"

enum { CMD_DTR = 0x01, CMD_RX_IRQ_OFF = 0x02, CMD_TIC = 0x0c, CMD_ECHO = 0x10, CMD_PARITY = 0x20 };

enum { TIC_OFF = 0x00, TIC_IRQ = 0x04, TIC_BREAK = 0x0c };

enum { CTRL_BAUD_RX = 0x10, CTRL_STOP = 0x80 };

enum { STATUS_OVERRUN = 0x04, STATUS_RDRF = 0x08, STATUS_TDRE = 0x10, STATUS_IRQ = 0x80 };

/* Clock is 1.8432 MHz for both the CPU and the baud rate generator, so the bit
 * time is always a whole number of CPU cycles. */
static const unsigned acia_bitCycles[16] = {
	16, 36864, 24576, 16768, 13696, 12288, 6144, 3072,
	1536, 1024, 768, 512, 384, 256, 192, 96
};

static const unsigned acia_baud[16] = {
	115200, 50, 75, 110, 134, 150, 300, 600,
	1200, 1800, 2400, 3600, 4800, 7200, 9600, 19200
};

static unsigned acia_bits(const struct acia *acia)
{
	return 8 - ((acia->control >> 5) & 3);
}

static uint8_t acia_mask(const struct acia *acia)
{
	return (uint8_t)(0xff >> (8 - acia_bits(acia)));
}

static unsigned acia_charCycles(const struct acia *acia)
{
	unsigned bits = acia_bits(acia);
	bool parity = acia->command & CMD_PARITY;
	unsigned halves = 2 * (1 + bits + (parity ? 1 : 0) + 1); /* in 1/2 of a bit */

	if (acia->control & CTRL_STOP) {
		if (bits == 5 && !parity) {
			halves += 1;
		}
		else if (!(bits == 8 && parity)) {
			halves += 2;
		}
	}

	return halves * acia_bitCycles[acia->control & 0xf] / 2;
}

static void acia_configure(struct acia *acia)
{
	static const char parity[] = "OEMS";
	bool enabled = acia->command & CMD_PARITY;

	serial_configure(acia->line, acia_baud[acia->control & 0xf], acia_bits(acia),
		enabled ? parity[acia->command >> 6] : 'N', (acia->control & CTRL_STOP) ? 2 : 1);
}

void acia_init(struct acia *acia, struct serial *line)
{
	memset(acia, 0, sizeof(*acia));
	acia->line = line;
	acia_reset(acia);
}

void acia_reset(struct acia *acia)
{
	acia->command = CMD_RX_IRQ_OFF;
	acia->control = 0;
	acia->tdrFull = false;
	acia->rdrFull = false;
	acia->overrun = false;
	acia->irq = false;
	acia->txCycles = 0;
	acia->rxCycles = 0;
}

static bool acia_txIrq(const struct acia *acia)
{
	return (acia->command & CMD_DTR) && (acia->command & CMD_TIC) == TIC_IRQ;
}

static void acia_tickTx(struct acia *acia)
{
	unsigned tic = acia->command & CMD_TIC;

	if (acia->txCycles != 0 && --acia->txCycles == 0) {
		serial_put(acia->line, acia->shift);
	}

	if (acia->txCycles == 0 && acia->tdrFull && tic != TIC_OFF && tic != TIC_BREAK) {
		acia->shift = acia->tdr & acia_mask(acia);
		acia->txCycles = acia_charCycles(acia);
		acia->tdrFull = false;
		if (acia_txIrq(acia)) {
			acia->irq = true;
		}
	}
}

static void acia_tickRx(struct acia *acia)
{
	if (acia->rxCycles != 0) {
		if (--acia->rxCycles != 0) {
			return;
		}
		if (acia->command & CMD_ECHO) {
			serial_put(acia->line, acia->rxShift);
		}
		if (acia->rdrFull) {
			/* The new character is lost */
			acia->overrun = true;
		}
		else {
			acia->rdr = acia->rxShift;
			acia->rdrFull = true;
		}
		if (!(acia->command & CMD_RX_IRQ_OFF) && (acia->command & CMD_DTR)) {
			acia->irq = true;
		}
	}

	/* RxC is not connected on the board: there is no reception with the external
	 * receiver clock selected */
	if ((acia->command & CMD_DTR) && (acia->control & CTRL_BAUD_RX) &&
			serial_get(acia->line, &acia->rxShift)) {
		acia->rxShift &= acia_mask(acia);
		acia->rxCycles = acia_charCycles(acia);
	}
}

void acia_tick(struct acia *acia)
{
	acia_tickTx(acia);
	acia_tickRx(acia);
}

uint8_t acia_read(struct acia *acia, unsigned reg)
{
	uint8_t data;

	switch (reg & 3) {
		case 0:
			acia->rdrFull = false;
			acia->overrun = false;
			return acia->rdr;
		case 1:
			data = (acia->irq ? STATUS_IRQ : 0) | (acia->tdrFull ? 0 : STATUS_TDRE) |
				(acia->rdrFull ? STATUS_RDRF : 0) | (acia->overrun ? STATUS_OVERRUN : 0);
			acia->irq = false;
			return data;
		case 2:
			return acia->command;
		default:
			return acia->control;
	}
}

void acia_write(struct acia *acia, unsigned reg, uint8_t data)
{
	bool txIrq = acia_txIrq(acia);

	switch (reg & 3) {
		case 0:
			acia->tdr = data;
			acia->tdrFull = true;
			break;
		case 1:
			/* Programmed reset */
			acia->command = (acia->command & 0xe0) | CMD_RX_IRQ_OFF;
			acia->overrun = false;
			acia->irq = false;
			break;
		case 2:
			acia->command = data;
			if (!(data & CMD_DTR)) {
				acia->irq = false;
			}
			else if (!txIrq && acia_txIrq(acia) && !acia->tdrFull) {
				/* Transmitter is already empty */
				acia->irq = true;
			}
			acia_configure(acia);
			break;
		default:
			acia->control = data;
			acia_configure(acia);
			break;
	}
}
