/* FellaPC simulator - host side of a serial port (POSIX) */

#define _GNU_SOURCE
#define _DARWIN_C_SOURCE

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>

#include "serial.h"

static struct termios serial_savedTty;
static bool serial_ttySaved;

static void fifo_push(struct serial_fifo *f, uint8_t byte)
{
	if (f->count < SERIAL_FIFO) {
		f->data[(f->head + f->count) % SERIAL_FIFO] = byte;
		++f->count;
	}
}

static uint8_t fifo_pop(struct serial_fifo *f)
{
	uint8_t byte = f->data[f->head];

	f->head = (f->head + 1) % SERIAL_FIFO;
	--f->count;

	return byte;
}

static void serial_restoreTty(void)
{
	if (serial_ttySaved) {
		tcsetattr(STDIN_FILENO, TCSANOW, &serial_savedTty);
		serial_ttySaved = false;
	}
}

static void serial_nonblock(int fd)
{
	int flags = fcntl(fd, F_GETFL);

	if (flags >= 0) {
		fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	}
}

static bool serial_raw(int fd)
{
	struct termios tty;

	if (tcgetattr(fd, &tty) < 0) {
		return false;
	}
	cfmakeraw(&tty);
	tty.c_cflag |= CLOCAL | CREAD;

	return tcsetattr(fd, TCSANOW, &tty) == 0;
}

static bool serial_openStdio(struct serial *s)
{
	struct termios tty;

	if (tcgetattr(STDIN_FILENO, &tty) == 0) {
		serial_savedTty = tty;
		serial_ttySaved = true;
		atexit(serial_restoreTty);

		/* Behave as a terminal, but let Ctrl+C stop the simulator */
		tty.c_iflag &= ~(tcflag_t)(ICRNL | INLCR | IXON);
		tty.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
		tcsetattr(STDIN_FILENO, TCSANOW, &tty);
	}

	s->fdIn = STDIN_FILENO;
	s->fdOut = STDOUT_FILENO;

	return true;
}

static bool serial_openTcp(struct serial *s, const char *name, const char *port)
{
	struct sockaddr_in addr = { 0 };
	char *end;
	unsigned long number = strtoul(port, &end, 10);
	int one = 1;

	if (*port == '\0' || *end != '\0' || number == 0 || number > 65535) {
		fprintf(stderr, "%s: invalid TCP port '%s'\n", name, port);
		return false;
	}

	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	addr.sin_port = htons((uint16_t)number);

	s->fdListen = socket(AF_INET, SOCK_STREAM, 0);
	if (s->fdListen < 0) {
		perror(name);
		return false;
	}
	setsockopt(s->fdListen, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	if (bind(s->fdListen, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(s->fdListen, 1) < 0) {
		perror(name);
		return false;
	}
	serial_nonblock(s->fdListen);
	fprintf(stderr, "%s: waiting for a connection on localhost:%lu\n", name, number);

	return true;
}

static bool serial_openPty(struct serial *s, const char *name)
{
	const char *path;
	int fd = posix_openpt(O_RDWR | O_NOCTTY);

	s->fdIn = fd;
	s->fdOut = fd;
	if (fd < 0 || grantpt(fd) < 0 || unlockpt(fd) < 0 || (path = ptsname(fd)) == NULL) {
		perror(name);
		return false;
	}

	/* Keep the other side open, so users can connect and disconnect freely */
	s->fdSlave = open(path, O_RDWR | O_NOCTTY);
	if (s->fdSlave < 0 || !serial_raw(s->fdSlave)) {
		perror(name);
		return false;
	}
	serial_nonblock(fd);
	fprintf(stderr, "%s: connected to %s\n", name, path);

	return true;
}

static bool serial_openDevice(struct serial *s, const char *name, const char *path)
{
	int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);

	s->fdIn = fd;
	s->fdOut = fd;
	if (fd < 0 || !serial_raw(fd)) {
		fprintf(stderr, "%s: can't use %s: %s\n", name, path, strerror(errno));
		return false;
	}

	return true;
}

bool serial_open(struct serial *s, const char *name, const char *spec)
{
	bool ok;

	memset(s, 0, sizeof(*s));
	s->fdIn = -1;
	s->fdOut = -1;
	s->fdListen = -1;
	s->fdSlave = -1;

	if (spec == NULL || strcmp(spec, "none") == 0) {
		s->type = serial_none;
		return true;
	}

	if (strcmp(spec, "stdio") == 0) {
		s->type = serial_stdio;
		ok = serial_openStdio(s);
	}
	else if (strncmp(spec, "tcp:", 4) == 0) {
		s->type = serial_tcp;
		ok = serial_openTcp(s, name, spec + 4);
	}
	else if (strcmp(spec, "pty") == 0) {
		s->type = serial_pty;
		ok = serial_openPty(s, name);
	}
	else if (spec[0] == '/') {
		s->type = serial_device;
		ok = serial_openDevice(s, name, spec);
	}
	else {
		fprintf(stderr, "%s: unknown connection '%s'\n", name, spec);
		return false;
	}

	if (!ok) {
		serial_close(s);
	}

	return ok;
}

static void serial_disconnect(struct serial *s)
{
	if (s->type != serial_stdio && s->fdIn >= 0) {
		close(s->fdIn);
		s->fdOut = -1;
	}
	s->fdIn = -1;
}

void serial_close(struct serial *s)
{
	if (s->type == serial_none) {
		return;
	}

	serial_poll(s);
	serial_disconnect(s);
	if (s->fdListen >= 0) {
		close(s->fdListen);
	}
	if (s->fdSlave >= 0) {
		close(s->fdSlave);
	}
	if (s->type == serial_stdio) {
		serial_restoreTty();
	}
	s->fdOut = -1;
	s->fdListen = -1;
	s->fdSlave = -1;
	s->type = serial_none;
}

static void serial_accept(struct serial *s)
{
	int one = 1;
	int fd = accept(s->fdListen, NULL, NULL);

	if (fd >= 0) {
		serial_nonblock(fd);
		setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
		s->fdIn = fd;
		s->fdOut = fd;
	}
}

/* Standard input is shared with other processes, it can't be made nonblocking */
static bool serial_readable(const struct serial *s)
{
	fd_set set;
	struct timeval zero = { 0, 0 };

	if (s->type != serial_stdio) {
		return true;
	}
	FD_ZERO(&set);
	FD_SET(s->fdIn, &set);

	return select(s->fdIn + 1, &set, NULL, NULL, &zero) > 0;
}

void serial_poll(struct serial *s)
{
	uint8_t buff[512];
	ssize_t len;

	if (s->fdListen >= 0 && s->fdIn < 0) {
		serial_accept(s);
	}

	while (s->fdOut >= 0 && s->tx.count != 0) {
		size_t chunk = SERIAL_FIFO - s->tx.head;

		if (chunk > s->tx.count) {
			chunk = s->tx.count;
		}
		len = write(s->fdOut, s->tx.data + s->tx.head, chunk);
		if (len <= 0) {
			if (len < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
				serial_disconnect(s);
				s->fdOut = -1;
			}
			break;
		}
		s->tx.head = (s->tx.head + (size_t)len) % SERIAL_FIFO;
		s->tx.count -= (size_t)len;
	}

	while (s->fdIn >= 0 && SERIAL_FIFO - s->rx.count >= sizeof(buff) && serial_readable(s)) {
		len = read(s->fdIn, buff, sizeof(buff));
		if (len > 0) {
			for (ssize_t i = 0; i < len; ++i) {
				fifo_push(&s->rx, buff[i]);
			}
			continue;
		}
		/* A real port returns 0 if there is no data, for others it's the end */
		if ((len == 0 && s->type != serial_device) ||
				(len < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
			serial_disconnect(s);
		}
		break;
	}
}

bool serial_get(struct serial *s, uint8_t *byte)
{
	if (s->rx.count == 0) {
		return false;
	}
	*byte = fifo_pop(&s->rx);

	return true;
}

void serial_put(struct serial *s, uint8_t byte)
{
	if (s->fdOut >= 0) {
		fifo_push(&s->tx, byte);
	}
}

static speed_t serial_speed(unsigned baud)
{
	static const struct {
		unsigned baud;
		speed_t speed;
	} speeds[] = {
		{ 50, B50 }, { 75, B75 }, { 110, B110 }, { 134, B134 }, { 150, B150 },
		{ 300, B300 }, { 600, B600 }, { 1200, B1200 }, { 1800, B1800 },
		{ 2400, B2400 }, { 4800, B4800 }, { 9600, B9600 }, { 19200, B19200 },
		{ 115200, B115200 }
	};

	for (size_t i = 0; i < sizeof(speeds) / sizeof(speeds[0]); ++i) {
		if (speeds[i].baud == baud) {
			return speeds[i].speed;
		}
	}

	return B0;
}

void serial_configure(struct serial *s, unsigned baud, unsigned bits, char parity, unsigned stop)
{
	static const tcflag_t sizes[] = { CS5, CS6, CS7, CS8 };
	struct termios tty;
	speed_t speed = serial_speed(baud);

	if (s->type != serial_device || s->fdIn < 0) {
		return;
	}
	if (speed == B0 || parity == 'M' || parity == 'S') {
		fprintf(stderr, "serial: host doesn't support %u baud, parity %c\n", baud, parity);
		return;
	}
	if (tcgetattr(s->fdIn, &tty) < 0) {
		return;
	}
	tty.c_cflag &= ~(tcflag_t)(CSIZE | CSTOPB | PARENB | PARODD);
	tty.c_cflag |= sizes[bits - 5];
	if (stop == 2) {
		tty.c_cflag |= CSTOPB;
	}
	if (parity != 'N') {
		tty.c_cflag |= PARENB | ((parity == 'O') ? PARODD : 0);
	}
	cfsetispeed(&tty, speed);
	cfsetospeed(&tty, speed);
	tcsetattr(s->fdIn, TCSADRAIN, &tty);
}
