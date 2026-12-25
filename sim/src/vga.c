/* FellaPC simulator - VGA adapter
 *
 * 640x480@60 Hz timing is derived from the 25.175 MHz pixel clock. Each scanline
 * is drawn at the moment it starts, so scroll, font and text changes done in the
 * middle of a frame are visible from the right line on. Glitches caused by the
 * CPU taking the video RAM bus over during the visible part aren't simulated.
 */

#include <string.h>

#include "vga.h"

#define CPU_HZ       1843200u
#define PIXEL_HZ     25175000u
#define LINE_PIXELS  800u
#define FRAME_LINES  525u

void vga_init(struct vga *vga, const uint8_t *font)
{
	memset(vga, 0, sizeof(*vga));
	vga->font = font;
}

void vga_reset(struct vga *vga)
{
	/* Only the CPLD is connected to the reset line. The latches are not. */
	vga->phase = 0;
	vga->line = 0;
	vga->vblank = false;
}

static void vga_drawLine(struct vga *vga)
{
	const uint8_t *text = vga->ram[((vga->line >> 3) + vga->scroll) & 0x3f];
	const uint8_t *font = vga->font + vga->bank * 2048u + (vga->line & 7);
	uint8_t *out = vga->pixels[vga->line];

	for (unsigned col = 0; col < VGA_COLS; ++col) {
		uint8_t bits = font[text[col] * 8u];

		/* The font is inverted: 0 is a lit pixel */
		for (int bit = 7; bit >= 0; --bit) {
			*out++ = !((bits >> bit) & 1);
		}
	}
}

void vga_tick(struct vga *vga)
{
	/* Phase is counted in 1/CPU_HZ parts of a pixel to avoid any drift */
	vga->phase += PIXEL_HZ;
	if (vga->phase < LINE_PIXELS * CPU_HZ) {
		return;
	}
	vga->phase -= LINE_PIXELS * CPU_HZ;

	if (++vga->line == FRAME_LINES) {
		vga->line = 0;
		vga->vblank = false;
	}

	if (vga->line < VGA_HEIGHT) {
		vga_drawLine(vga);
	}
	else if (vga->line == VGA_HEIGHT) {
		vga->vblank = true;
		++vga->frames;
	}
}

void vga_getLine(const struct vga *vga, unsigned line, char text[VGA_COLS + 1])
{
	const uint8_t *src = vga->ram[(line + vga->scroll) & 0x3f];
	unsigned len = 0;

	for (unsigned col = 0; col < VGA_COLS; ++col) {
		/* Upper half of the banks 2 and 3 is the reversed lower half */
		uint8_t c = (vga->bank & 2) ? (src[col] & 0x7f) : src[col];

		if (c == 0) {
			c = ' ';
		}
		text[col] = (c >= 0x20 && c < 0x7f) ? (char)c : '#';
		if (c != ' ') {
			len = col + 1;
		}
	}
	text[len] = '\0';
}
