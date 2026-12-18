#ifndef PERFORMANCE_H
#define PERFORMANCE_H

/*
    Performance overlay (MP only): measures every frame, as host and as client. As host
    also the time the main thread waits for the server thread, as client the local
    player's ping to the host, and the CPU and RSX temperatures. The host menu shows it
    while it is open, hostMenu.showPerformance only decides whether it is shown while the
    menu is closed. The values cover windows of half a second and are drawn in the overlay
    bar at the top left (host_menu_ui.c). Ping and temperatures are only collected while
    they are shown; the temperatures come from webMAN (/cpursx.ps3), without it they are
    left out.
*/

#include <stdbool.h>
#include <sys/sys_time.h>

#include "defines.h"

// The last finished window. Times in ms; -1 marks a value that is unknown.
typedef struct PerformanceValues {
    int fps;
    int frameMs;  // average and longest frame
    int frameMsMax;
    bool server;  // hosting: the server waits are set, the ping is -1
    int waitMs;   // average and longest wait for the server frame
    int waitMsMax;
    int ping;            // own ping to the host
    int cpuTemperature;  // degrees Celsius
    int rsxTemperature;
} PerformanceValues;

t5nhd(int, SV_WakeServer, (int unknown, int msec));
t5nhd(void, SV_WaitServer, ());

// Installs the hooks. Returns the negative hook error.
int performance_init();
// The last finished window, false if there is none to show.
bool performance_values(PerformanceValues* out);
// Asks webMAN for the temperatures every 5 seconds while they are shown, every 30
// seconds otherwise. Host menu
// thread, so the request never delays the main thread.
void performance_update();

#endif /* PERFORMANCE_H */
