/* FellaPC simulator - command line */

#define _POSIX_C_SOURCE 200809L

#include <getopt.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "machine.h"

#ifdef FELLASIM_GUI
#include "gui.h"
#endif

#define KEY_CYCLES (MACHINE_HZ / 20) /* 50 ms pressed, 50 ms released */

static struct {
	const char *rom;
	const char *eeprom;
	const char *usb;
	const char *rs232;
	const char *type;
	const char *screenshot;
	enum keyboard_layout layout;
	double speed;
	double seconds;
	double typeAt;
	int scale;
	bool paused;
	bool headless;
	bool text;
} options = { .speed = 1, .typeAt = 2 };

static volatile sig_atomic_t interrupted;

static uint64_t nextSave, nextKey;
static bool keyDown;

static void usage(FILE *out)
{
	fputs(
		"Usage: fellasim [options] ROM\n"
		"\n"
		"ROM is a binary image of the 32 KiB ROM (0x8000-0xFFFF). A smaller one is\n"
		"placed at the end of the address space.\n"
		"\n"
		"  --eeprom FILE       keep the EEPROM contents in the file\n"
		"  --usb CONNECTION    connect the USB serial port (UART 1, 0x7400)\n"
		"  --rs232 CONNECTION  connect the RS-232 serial port (UART 2, 0x7800)\n"
		"                      none, stdio, tcp:PORT, pty or a path of a serial port\n"
		"  --keyboard 63|68    number of keys of the keyboard (default 63)\n"
		"  --speed N           speed multiplier, 0 - as fast as possible (default 1)\n"
		"  --scale N           initial window scale\n"
		"  --paused            start paused, with the debugger open\n"
		"  --type TEXT         type the text after the start, \\n is Enter\n"
		"  --type-at SECONDS   when to start typing (default 2)\n"
		"  --seconds N         stop after N seconds of the simulated time\n"
		"  --headless          don't open the window, requires --seconds\n"
		"  --text              print the text from the screen at the end\n"
		"  --screenshot FILE   save the screen at the end (BMP)\n"
		"  --help              show this help\n",
		out);
}

static bool parseNumber(const char *text, double min, double max, double *value)
{
	char *end;

	*value = strtod(text, &end);
	if (*text == '\0' || *end != '\0' || !(*value >= min && *value <= max)) {
		fprintf(stderr, "Invalid number '%s'\n", text);
		return false;
	}

	return true;
}

/* Returns -1 to continue, exit code otherwise */
static int parseOptions(int argc, char *argv[])
{
	enum { opt_eeprom = 1, opt_usb, opt_rs232, opt_keyboard, opt_speed, opt_scale, opt_paused, opt_type,
		opt_typeAt, opt_seconds, opt_headless, opt_text, opt_screenshot, opt_help };
	static const struct option list[] = {
		{ "eeprom", required_argument, NULL, opt_eeprom },
		{ "usb", required_argument, NULL, opt_usb },
		{ "rs232", required_argument, NULL, opt_rs232 },
		{ "keyboard", required_argument, NULL, opt_keyboard },
		{ "speed", required_argument, NULL, opt_speed },
		{ "scale", required_argument, NULL, opt_scale },
		{ "paused", no_argument, NULL, opt_paused },
		{ "type", required_argument, NULL, opt_type },
		{ "type-at", required_argument, NULL, opt_typeAt },
		{ "seconds", required_argument, NULL, opt_seconds },
		{ "headless", no_argument, NULL, opt_headless },
		{ "text", no_argument, NULL, opt_text },
		{ "screenshot", required_argument, NULL, opt_screenshot },
		{ "help", no_argument, NULL, opt_help },
		{ NULL, 0, NULL, 0 }
	};
	double value;
	int opt;

	while ((opt = getopt_long(argc, argv, "", list, NULL)) != -1) {
		switch (opt) {
			case opt_eeprom:
				options.eeprom = optarg;
				break;
			case opt_usb:
				options.usb = optarg;
				break;
			case opt_rs232:
				options.rs232 = optarg;
				break;
			case opt_keyboard:
				if (strcmp(optarg, "63") != 0 && strcmp(optarg, "68") != 0) {
					fprintf(stderr, "Unknown keyboard '%s'\n", optarg);
					return 2;
				}
				options.layout = (strcmp(optarg, "68") == 0) ? keyboard_68 : keyboard_63;
				break;
			case opt_speed:
				if (!parseNumber(optarg, 0, 1000, &options.speed)) {
					return 2;
				}
				break;
			case opt_scale:
				if (!parseNumber(optarg, 1, 16, &value)) {
					return 2;
				}
				options.scale = (int)value;
				break;
			case opt_paused:
				options.paused = true;
				break;
			case opt_type:
				options.type = optarg;
				break;
			case opt_typeAt:
				if (!parseNumber(optarg, 0, 1e6, &options.typeAt)) {
					return 2;
				}
				break;
			case opt_seconds:
				if (!parseNumber(optarg, 0, 1e9, &options.seconds)) {
					return 2;
				}
				break;
			case opt_headless:
				options.headless = true;
				break;
			case opt_text:
				options.text = true;
				break;
			case opt_screenshot:
				options.screenshot = optarg;
				break;
			case opt_help:
				usage(stdout);
				return 0;
			default:
				usage(stderr);
				return 2;
		}
	}

	if (optind != argc - 1) {
		usage(stderr);
		return 2;
	}
	options.rom = argv[optind];

#ifndef FELLASIM_GUI
	if (!options.headless) {
		fputs("Built without the window, only --headless is available\n", stderr);
		return 2;
	}
#endif
	if (options.headless && options.seconds == 0) {
		fputs("--headless requires --seconds\n", stderr);
		return 2;
	}
	if (options.headless && options.paused) {
		fputs("--paused requires the window\n", stderr);
		return 2;
	}
	if (options.usb != NULL && options.rs232 != NULL &&
			strcmp(options.usb, "stdio") == 0 && strcmp(options.rs232, "stdio") == 0) {
		fputs("Only one serial port can use stdio\n", stderr);
		return 2;
	}

	return -1;
}

static bool loadRom(const char *path, uint8_t rom[MACHINE_ROM_SIZE])
{
	static uint8_t data[MACHINE_ROM_SIZE + 1];
	FILE *file = fopen(path, "rb");
	size_t size;

	if (file == NULL) {
		perror(path);
		return false;
	}
	size = fread(data, 1, sizeof(data), file);
	fclose(file);

	if (size == 0 || size > MACHINE_ROM_SIZE) {
		fprintf(stderr, "%s: expected an image of up to %d bytes\n", path, MACHINE_ROM_SIZE);
		return false;
	}

	memset(rom, 0xff, MACHINE_ROM_SIZE);
	memcpy(rom + MACHINE_ROM_SIZE - size, data, size);
	if (size != MACHINE_ROM_SIZE) {
		fprintf(stderr, "%s: only %zu bytes, placed at 0x%04zX\n", path, size, 0x10000 - size);
	}

	return true;
}

static bool loadEeprom(struct eeprom *e, const char *path)
{
	FILE *file = fopen(path, "rb");
	size_t size;

	if (file == NULL) {
		/* It will be created with the first save */
		return true;
	}
	size = fread(e->mem, 1, sizeof(e->mem), file);
	if (size != sizeof(e->mem) || fgetc(file) != EOF) {
		fclose(file);
		fprintf(stderr, "%s: expected exactly %d bytes\n", path, EEPROM_SIZE);
		return false;
	}
	fclose(file);

	return true;
}

static void saveEeprom(struct eeprom *e)
{
	char tmp[4096];
	FILE *file;
	bool ok;

	if (!e->dirty) {
		return;
	}
	e->dirty = false;
	if (options.eeprom == NULL) {
		fputs("EEPROM contents will be lost on exit, use --eeprom to keep them\n", stderr);
		options.eeprom = "";
	}
	if (options.eeprom[0] == '\0') {
		return;
	}

	/* Never leave a half written file */
	if (snprintf(tmp, sizeof(tmp), "%s.tmp", options.eeprom) >= (int)sizeof(tmp) ||
			(file = fopen(tmp, "wb")) == NULL) {
		fprintf(stderr, "%s: can't save the EEPROM\n", options.eeprom);
		return;
	}
	ok = fwrite(e->mem, 1, sizeof(e->mem), file) == sizeof(e->mem);
	ok = (fclose(file) == 0) && ok;
	if (!ok || rename(tmp, options.eeprom) != 0) {
		perror(options.eeprom);
	}
}

static void typeNext(struct machine *m)
{
	unsigned key;
	bool shift;
	const char *next = options.type;
	char c;

	if (next == NULL || *next == '\0' || m->cycles < nextKey) {
		return;
	}
	c = *next++;
	nextKey = m->cycles + KEY_CYCLES;

	if (c == '\\' && *next == 'n') {
		c = '\n';
		++next;
	}
	if (keyboard_fromAscii(c, &key, &shift)) {
		if (shift) {
			keyboard_key(&m->keyboard, 0xe1, !keyDown);
		}
		keyboard_key(&m->keyboard, key, !keyDown);
	}
	if (keyDown) {
		options.type = next;
	}
	keyDown = !keyDown;
}

static bool poll(struct machine *m)
{
	serial_poll(&m->usbLine);
	serial_poll(&m->rs232Line);
	typeNext(m);

	if (m->cycles >= nextSave) {
		nextSave = m->cycles + MACHINE_HZ;
		saveEeprom(&m->eeprom);
	}

	return !interrupted &&
		(options.seconds == 0 || (double)m->cycles < options.seconds * MACHINE_HZ);
}

static bool saveScreenshot(const struct vga *vga, const char *path)
{
	/* 1 bit per pixel BMP, rows from the bottom to the top */
	const uint8_t header[62] = {
		'B', 'M', 0x3e, 0x96, 0, 0, 0, 0, 0, 0, 62, 0, 0, 0,
		40, 0, 0, 0, VGA_WIDTH & 0xff, VGA_WIDTH >> 8, 0, 0, VGA_HEIGHT & 0xff, VGA_HEIGHT >> 8, 0, 0,
		1, 0, 1, 0, 0, 0, 0, 0, 0, 0x96, 0, 0, 0x13, 0x0b, 0, 0, 0x13, 0x0b, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0xff, 0xff, 0xff, 0
	};
	FILE *file = fopen(path, "wb");
	bool ok;

	if (file == NULL) {
		perror(path);
		return false;
	}
	ok = fwrite(header, sizeof(header), 1, file) == 1;
	for (int y = VGA_HEIGHT - 1; y >= 0; --y) {
		uint8_t row[VGA_WIDTH / 8] = { 0 };

		for (unsigned x = 0; x < VGA_WIDTH; ++x) {
			row[x / 8] |= (uint8_t)(vga->pixels[y][x] << (7 - x % 8));
		}
		ok = fwrite(row, sizeof(row), 1, file) == 1 && ok;
	}
	ok = (fclose(file) == 0) && ok;
	if (!ok) {
		perror(path);
	}

	return ok;
}

static void printText(const struct vga *vga)
{
	char lines[VGA_ROWS][VGA_COLS + 1];
	unsigned count = 0;

	for (unsigned i = 0; i < VGA_ROWS; ++i) {
		vga_getLine(vga, i, lines[i]);
		if (lines[i][0] != '\0') {
			count = i + 1;
		}
	}
	for (unsigned i = 0; i < count; ++i) {
		puts(lines[i]);
	}
}

static void runHeadless(struct machine *m)
{
	struct timespec start, now;

	clock_gettime(CLOCK_MONOTONIC, &start);
	do {
		machine_run(m, MACHINE_HZ / 1000);
		if (options.speed != 0) {
			double ahead;

			clock_gettime(CLOCK_MONOTONIC, &now);
			ahead = (double)m->cycles / (MACHINE_HZ * options.speed) -
				(double)(now.tv_sec - start.tv_sec) - (double)(now.tv_nsec - start.tv_nsec) / 1e9;
			if (ahead > 0.001) {
				struct timespec delay = { (time_t)ahead, (long)((ahead - (double)(time_t)ahead) * 1e9) };
				nanosleep(&delay, NULL);
			}
		}
	} while (poll(m));
}

static void onSignal(int sig)
{
	(void)sig;
	interrupted = 1;
}

int main(int argc, char *argv[])
{
	static struct machine machine;
	static uint8_t rom[MACHINE_ROM_SIZE];
	bool ok = true;
	int ret = parseOptions(argc, argv);

	if (ret >= 0) {
		return ret;
	}

	if (!loadRom(options.rom, rom)) {
		return 1;
	}
	if (!machine_init(&machine, rom, options.layout)) {
		fputs("Out of memory\n", stderr);
		return 1;
	}
	if ((options.eeprom != NULL && !loadEeprom(&machine.eeprom, options.eeprom)) ||
			!serial_open(&machine.usbLine, "usb", options.usb) ||
			!serial_open(&machine.rs232Line, "rs232", options.rs232)) {
		machine_destroy(&machine);
		return 1;
	}

	signal(SIGPIPE, SIG_IGN);
	signal(SIGINT, onSignal);
	signal(SIGTERM, onSignal);

	nextKey = (uint64_t)(options.typeAt * MACHINE_HZ);

#ifdef FELLASIM_GUI
	if (!options.headless) {
		ok = gui_run(&machine, options.speed, options.scale, options.paused, poll);
	}
	else
#endif
	{
		runHeadless(&machine);
	}

	saveEeprom(&machine.eeprom);
	if (options.text) {
		printText(&machine.vga);
	}
	if (options.screenshot != NULL) {
		ok = saveScreenshot(&machine.vga, options.screenshot) && ok;
	}
	machine_destroy(&machine);

	return ok ? 0 : 1;
}
