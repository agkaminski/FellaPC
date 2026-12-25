/* FellaPC simulator - SDL3 windows: the monitor and the debugger */

#include <stdio.h>

#include <SDL3/SDL.h>

#include "debugger.h"
#include "font.h"
#include "gui.h"

#define TITLE "FellaPC"

/* Emulate in small steps to keep serial ports responsive */
#define SLICE (MACHINE_HZ / 1000)

/* The longest time to catch up, e.g. after the host was suspended */
#define MAX_LAG_NS (100 * SDL_NS_PER_MS)

#define DEBUGGER_WIDTH  (DEBUGGER_COLS * 8)
#define DEBUGGER_LINE   10 /* with a gap between lines */
#define DEBUGGER_HEIGHT (DEBUGGER_LINES * DEBUGGER_LINE)

struct screen {
	SDL_Window *window;
	SDL_Renderer *renderer;
	SDL_Texture *texture;
	int width, height;
};

struct gui {
	struct machine *m;
	struct screen monitor, debugger;
	struct debugger state;
	int scale;
	bool paused;
	bool quit;
};

static bool screen_open(struct screen *s, const char *title, int width, int height, int scale)
{
	s->width = width;
	s->height = height;

	if (!SDL_CreateWindowAndRenderer(title, scale * width, scale * height,
			SDL_WINDOW_RESIZABLE, &s->window, &s->renderer)) {
		return false;
	}
	SDL_SetWindowMinimumSize(s->window, width / 2, height / 2);

	s->texture = SDL_CreateTexture(s->renderer, SDL_PIXELFORMAT_XRGB8888,
		SDL_TEXTUREACCESS_STREAMING, width, height);

	return s->texture != NULL && SDL_SetRenderLogicalPresentation(s->renderer, width, height,
		SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

static void screen_close(struct screen *s)
{
	SDL_DestroyTexture(s->texture);
	SDL_DestroyRenderer(s->renderer);
	SDL_DestroyWindow(s->window);
}

/* Pixels: 0 - black, white otherwise */
static void screen_draw(struct screen *s, const uint8_t *in)
{
	void *pixels;
	int pitch, width, height;

	if (SDL_LockTexture(s->texture, NULL, &pixels, &pitch)) {
		for (int y = 0; y < s->height; ++y) {
			Uint32 *out = (Uint32 *)((Uint8 *)pixels + y * pitch);

			for (int x = 0; x < s->width; ++x) {
				out[x] = *in++ ? 0xffffffff : 0xff000000;
			}
		}
		SDL_UnlockTexture(s->texture);
	}

	/* Keep pixels sharp in sizes that allow it */
	if (SDL_GetCurrentRenderOutputSize(s->renderer, &width, &height)) {
		float scale = SDL_min((float)width / (float)s->width, (float)height / (float)s->height);

		SDL_SetTextureScaleMode(s->texture, (scale == SDL_floorf(scale)) ?
			SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
	}

	SDL_RenderClear(s->renderer);
	SDL_RenderTexture(s->renderer, s->texture, NULL, NULL);
	SDL_RenderPresent(s->renderer);
}

static void gui_drawDebugger(struct gui *gui)
{
	/* The bank 2 has reversed characters in the upper half */
	static const uint8_t *const font = font_rom + 2 * 2048;
	static uint8_t pixels[DEBUGGER_HEIGHT][DEBUGGER_WIDTH];
	uint8_t text[DEBUGGER_LINES][DEBUGGER_COLS];

	debugger_render(&gui->state, gui->m, text);
	for (unsigned y = 0; y < DEBUGGER_HEIGHT; ++y) {
		for (unsigned x = 0; x < DEBUGGER_WIDTH; ++x) {
			unsigned row = y % DEBUGGER_LINE;
			uint8_t bits = (row < 8) ? font[text[y / DEBUGGER_LINE][x / 8] * 8 + row] : 0xff;

			pixels[y][x] = !((bits >> (7 - x % 8)) & 1);
		}
	}
	screen_draw(&gui->debugger, pixels[0]);
}

static void gui_pause(struct gui *gui, bool pause)
{
	if (gui->paused == pause) {
		return;
	}

	/* From now on the keyboard is used by the debugger, or the other way round */
	keyboard_releaseAll(&gui->m->keyboard);

	if (pause) {
		if (gui->debugger.window != NULL) {
			SDL_ShowWindow(gui->debugger.window);
		}
		else if (!screen_open(&gui->debugger, TITLE " - debugger", DEBUGGER_WIDTH, DEBUGGER_HEIGHT, gui->scale)) {
			fprintf(stderr, "Can't open the debugger: %s\n", SDL_GetError());
			screen_close(&gui->debugger);
			gui->debugger = (struct screen){ 0 };
			return;
		}
		SDL_RaiseWindow(gui->debugger.window);
		debugger_pause(&gui->state, gui->m);
	}
	else {
		SDL_HideWindow(gui->debugger.window);
		SDL_RaiseWindow(gui->monitor.window);
	}

	gui->paused = pause;
	SDL_SetWindowTitle(gui->monitor.window, pause ? TITLE " (paused)" : TITLE);
}

static void gui_debuggerKey(struct gui *gui, const SDL_KeyboardEvent *key)
{
	static const struct {
		SDL_Keycode key;
		enum debugger_command command;
	} commands[] = {
		{ SDLK_UP, debugger_lineUp }, { SDLK_DOWN, debugger_lineDown },
		{ SDLK_PAGEUP, debugger_pageUp }, { SDLK_PAGEDOWN, debugger_pageDown },
		{ SDLK_HOME, debugger_home }, { SDLK_END, debugger_end },
		{ SDLK_TAB, debugger_nextSpace }, { SDLK_P, debugger_gotoPc },
		{ SDLK_K, debugger_gotoStack }, { SDLK_S, debugger_step },
		{ SDLK_RETURN, debugger_enter }, { SDLK_KP_ENTER, debugger_enter },
		{ SDLK_BACKSPACE, debugger_erase }
	};

	for (size_t i = 0; i < SDL_arraysize(commands); ++i) {
		if (commands[i].key == key->key) {
			debugger_command(&gui->state, gui->m, commands[i].command);
			return;
		}
	}
	if (key->key < 0x80) {
		debugger_digit(&gui->state, (char)key->key);
	}
}

static void gui_key(struct gui *gui, const SDL_KeyboardEvent *key)
{
	bool hotkey = (key->mod & SDL_KMOD_CTRL) && (key->mod & SDL_KMOD_ALT);

	if (key->down && (key->scancode == SDL_SCANCODE_PAUSE || (hotkey && key->scancode == SDL_SCANCODE_P))) {
		if (!key->repeat) {
			gui_pause(gui, !gui->paused);
		}
	}
	else if (key->down && hotkey && key->scancode == SDL_SCANCODE_R) {
		if (!key->repeat) {
			machine_reset(gui->m);
			if (gui->paused) {
				debugger_pause(&gui->state, gui->m);
			}
		}
	}
	else if (!gui->paused) {
		/* SDL scancodes are USB HID usages */
		keyboard_key(&gui->m->keyboard, key->scancode, key->down);
	}
	else if (key->down) {
		gui_debuggerKey(gui, key);
	}
}

static void gui_events(struct gui *gui)
{
	SDL_Event event;

	while (SDL_PollEvent(&event)) {
		switch (event.type) {
			case SDL_EVENT_QUIT:
				gui->quit = true;
				break;

			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
				if (event.window.windowID == SDL_GetWindowID(gui->monitor.window)) {
					gui->quit = true;
				}
				else {
					gui_pause(gui, false);
				}
				break;

			case SDL_EVENT_WINDOW_FOCUS_LOST:
				/* Releases go to another window */
				keyboard_releaseAll(&gui->m->keyboard);
				break;

			case SDL_EVENT_KEY_DOWN:
			case SDL_EVENT_KEY_UP:
				gui_key(gui, &event.key);
				break;

			case SDL_EVENT_MOUSE_WHEEL:
				if (gui->paused) {
					for (int i = 0; i < SDL_abs(event.wheel.integer_y) * 3; ++i) {
						debugger_command(&gui->state, gui->m,
							(event.wheel.integer_y > 0) ? debugger_lineUp : debugger_lineDown);
					}
				}
				break;

			default:
				break;
		}
	}
}

static void gui_loop(struct gui *gui, double speed, gui_poll_t poll)
{
	Uint64 last = SDL_GetTicksNS();
	double due = 0; /* cycles to be done */

	while (gui_events(gui), !gui->quit) {
		Uint64 now = SDL_GetTicksNS();
		Uint64 lag = SDL_min(now - last, MAX_LAG_NS);
		Uint64 deadline = now + 15 * SDL_NS_PER_MS;

		last = now;

		if (gui->paused) {
			due = 0;
			if (!poll(gui->m)) {
				return;
			}
			gui_drawDebugger(gui);
		}
		else {
			due += (double)lag * speed * MACHINE_HZ / SDL_NS_PER_SECOND;
		}

		while (!gui->paused && (speed == 0 || due >= SLICE)) {
			machine_run(gui->m, SLICE);
			due -= SLICE;
			if (!poll(gui->m)) {
				return;
			}
			if (SDL_GetTicksNS() >= deadline) {
				/* The host is too slow, don't let the window freeze */
				due = 0;
				break;
			}
		}

		screen_draw(&gui->monitor, gui->m->vga.pixels[0]);

		/* Presentation doesn't wait if e.g. the window is hidden */
		now = SDL_GetTicksNS() - now;
		if ((speed != 0 || gui->paused) && now < 5 * SDL_NS_PER_MS) {
			SDL_DelayNS(5 * SDL_NS_PER_MS - now);
		}
	}
}

static int gui_defaultScale(void)
{
	SDL_Rect area;

	if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &area) &&
			area.w >= 2 * VGA_WIDTH && area.h >= 2 * VGA_HEIGHT) {
		return 2;
	}

	return 1;
}

bool gui_run(struct machine *m, double speed, int scale, bool paused, gui_poll_t poll)
{
	struct gui gui = { .m = m };
	bool ok;

	debugger_init(&gui.state);
	SDL_SetAppMetadata("FellaPC simulator", NULL, NULL);

	ok = SDL_Init(SDL_INIT_VIDEO);
	if (ok) {
		gui.scale = (scale != 0) ? scale : gui_defaultScale();
		ok = screen_open(&gui.monitor, TITLE, VGA_WIDTH, VGA_HEIGHT, gui.scale);
	}
	if (ok) {
		SDL_SetRenderVSync(gui.monitor.renderer, 1);
		gui_pause(&gui, paused);
		gui_loop(&gui, speed, poll);
	}
	else {
		fprintf(stderr, "Can't open the window: %s\n", SDL_GetError());
	}

	screen_close(&gui.debugger);
	screen_close(&gui.monitor);
	SDL_Quit();

	return ok;
}
