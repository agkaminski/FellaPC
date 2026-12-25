/* FellaPC simulator - VGA adapter (vga/cpld/vga.v and the logic around it) */

#ifndef FELLASIM_VGA_H_
#define FELLASIM_VGA_H_

#include <stdbool.h>
#include <stdint.h>

#define VGA_WIDTH     640
#define VGA_HEIGHT    480
#define VGA_COLS      80
#define VGA_ROWS      60
#define VGA_FONT_SIZE 8192

struct vga {
	const uint8_t *font;
	uint8_t ram[64][128];
	uint8_t row;    /* VRA latch, 6 bits */
	uint8_t scroll; /* VSCRL latch, 6 bits */
	uint8_t bank;   /* font bank, driven by the VIA (PB4, PB5) */

	uint32_t phase;
	unsigned line;
	bool vblank;
	unsigned long frames;

	uint8_t pixels[VGA_HEIGHT][VGA_WIDTH]; /* 0 - black, 1 - white */
};

void vga_init(struct vga *vga, const uint8_t *font);

void vga_reset(struct vga *vga);

/* Advance by one CPU clock cycle */
void vga_tick(struct vga *vga);

/* Visible contents of the screen as text: VGA_ROWS lines, no trailing spaces */
void vga_getLine(const struct vga *vga, unsigned line, char text[VGA_COLS + 1]);

#endif /* FELLASIM_VGA_H_ */
