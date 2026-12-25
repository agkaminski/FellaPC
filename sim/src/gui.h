/* FellaPC simulator - SDL3 window */

#ifndef FELLASIM_GUI_H_
#define FELLASIM_GUI_H_

#include <stdbool.h>

#include "machine.h"

/* Called regularly with the emulation in progress. Returns false to quit. */
typedef bool (*gui_poll_t)(struct machine *m);

/* Run until the window is closed. Speed 0 means as fast as possible, scale 0 is
 * chosen automatically. */
bool gui_run(struct machine *m, double speed, int scale, bool paused, gui_poll_t poll);

#endif /* FELLASIM_GUI_H_ */
