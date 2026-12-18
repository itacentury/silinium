#ifndef PERFORMANCE_H
#define PERFORMANCE_H

/*
    Performance overlay (MP only): measures every frame, as host and as client. As host
    also the time the main thread waits for the server thread, as client the local
    player's ping to the host, and the CPU and RSX temperatures. The host menu shows it
    while it is open, hostMenu.showPerformance only decides whether it is shown while the
    menu is closed. Ping and temperatures are only collected while the line is shown.
*/

#include <stdbool.h>
#include <sys/sys_time.h>

#include "defines.h"

t5nhd(int, SV_WakeServer, (int unknown, int msec));
t5nhd(void, SV_WaitServer, ());
t5nd(void*, CG_GetLocalClientScore, (int localClientNum));

// Installs the hooks. Returns the negative hook error.
int performance_init();
// The last finished window as one line, false if there is none to show.
bool performance_text(char* out, int size);
// Reads the temperatures about once per window while the line is shown. Host menu
// thread, so the syscall never delays the main thread.
void performance_update();

#endif /* PERFORMANCE_H */
