#ifndef PROFILER_H
#define PROFILER_H

/*
    Frame profiler (MP only): measures the host's main-thread frame, the time it waits for
    the server thread and the blocking sceNpBasic presence calls, shown on screen and
    logged once per second while a server runs. Toggled with hostMenu.profiler.
*/

#include <stdbool.h>
#include <sys/sys_time.h>

#include "defines.h"

t5nhd(int, SV_WakeServer, (int unknown, int msec));
t5nhd(void, SV_WaitServer, ());

// Installs the hooks. Returns the negative hook error.
int profiler_init();
// Counts a sceNpBasic call that went to the system (main thread).
void profiler_add_np_call(system_time_t duration);
// The last finished window as one line, false if there is none to show.
bool profiler_text(char* out, int size);

#endif /* PROFILER_H */
