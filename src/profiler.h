#ifndef PROFILER_H
#define PROFILER_H

/*
    Frame profiler (MP only): measures every frame, as host and as client. As host
    also the time the main thread waits for the server thread, as client the local
    player's ping to the host, and the CPU and RSX temperatures. The host menu shows it
    while it is open, hostMenu.profiler only decides whether it is shown while the
    menu is closed.
*/

#include <stdbool.h>
#include <sys/sys_time.h>

#include "defines.h"

t5nhd(int, SV_WakeServer, (int unknown, int msec));
t5nhd(void, SV_WaitServer, ());
t5nd(void*, CG_GetLocalClientScore, (int localClientNum));

// Installs the hooks. Returns the negative hook error.
int profiler_init();
// Frames since start, counted once per Com_Frame (main thread).
int profiler_frame_count();
// The last finished window as one line, false if there is none to show.
bool profiler_text(char* out, int size);

#endif /* PROFILER_H */
