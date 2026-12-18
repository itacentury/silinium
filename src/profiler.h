#ifndef PROFILER_H
#define PROFILER_H

/*
    Frame profiler (MP only): measures the host's main-thread frame and the time it waits
    for the server thread, and reads the clients' pings and the CPU and RSX temperatures.
    Always measures; the host menu shows it while it is open and a server runs,
    hostMenu.profiler only decides whether it is shown while the menu is closed.
*/

#include <stdbool.h>
#include <sys/sys_time.h>

#include "defines.h"

t5nhd(int, SV_WakeServer, (int unknown, int msec));
t5nhd(void, SV_WaitServer, ());

// Installs the hooks. Returns the negative hook error.
int profiler_init();
// Frames since start, counted once per Com_Frame (main thread).
int profiler_frame_count();
// The last finished window as one line, false if there is none to show.
bool profiler_text(char* out, int size);

#endif /* PROFILER_H */
