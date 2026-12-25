/* FellaPC simulator - host side of a serial port */

#ifndef FELLASIM_SERIAL_H_
#define FELLASIM_SERIAL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SERIAL_FIFO 4096

struct serial_fifo {
	uint8_t data[SERIAL_FIFO];
	size_t head, count;
};

struct serial {
	enum { serial_none, serial_stdio, serial_tcp, serial_pty, serial_device } type;
	int fdIn, fdOut, fdListen, fdSlave;
	struct serial_fifo rx, tx;
};

/* Specification of the port:
 *   none      - not connected
 *   stdio     - standard input and output of the simulator
 *   tcp:PORT  - wait for a connection on localhost
 *   pty       - create a pseudoterminal
 *   /dev/...  - use a serial port of the host
 * Name is used in messages only. Returns false on error (after reporting it). */
bool serial_open(struct serial *s, const char *name, const char *spec);

void serial_close(struct serial *s);

/* Move data between the queues and the host, never blocks */
void serial_poll(struct serial *s);

bool serial_get(struct serial *s, uint8_t *byte);

/* Data is dropped if nobody receives it */
void serial_put(struct serial *s, uint8_t byte);

/* Line settings changed by the ROM, used only with a real serial port */
void serial_configure(struct serial *s, unsigned baud, unsigned bits, char parity, unsigned stop);

#endif /* FELLASIM_SERIAL_H_ */
