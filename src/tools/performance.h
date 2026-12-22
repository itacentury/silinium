#ifndef PERFORMANCE_H
#define PERFORMANCE_H

/**
 * @file performance.h
 * @brief Performance overlay (MP only): measures every frame, as host and as client.
 *
 * As host also the time the main thread waits for the server thread, as client the local
 * player's ping to the host, and the CPU and RSX temperatures. The host menu shows it
 * while it is open, hostMenu.showPerformance only decides whether it is shown while the
 * menu is closed. The values cover windows of half a second and are drawn in the overlay
 * bar at the top left (host_menu_overlay.c). Ping and temperatures are also collected
 * while hidden. The temperatures come from webMAN (/cpursx.ps3), read on their own
 * thread every 5 seconds while shown and every 30 seconds otherwise; without webMAN they
 * are left out.
 */

#include <stdbool.h>
#include <sys/sys_time.h>

#include "defines.h"

/** The last finished window. Times in ms; -1 marks a value that is unknown. */
typedef struct PerformanceValues {
    int fps;
    int frameMs;  ///< average and longest frame
    int frameMsMax;
    bool server;  ///< hosting: the server waits are set, the ping is -1
    int waitMs;   ///< average and longest wait for the server frame
    int waitMsMax;
    int ping;            ///< own ping to the host
    int cpuTemperature;  ///< degrees in temperatureUnit
    int rsxTemperature;
    char temperatureUnit;  ///< 'C' or 'F', as webMAN shows them
} PerformanceValues;

t5nhd(int, SV_WakeServer, (int unknown, int msec));
t5nhd(void, SV_WaitServer, ());

/**
 * Installs the hooks and starts the temperature thread.
 *
 * @return the negative hook error, else 0
 */
int performance_init();
/** The last finished window, false if there is none to show. */
bool performance_values(PerformanceValues* out);

#endif /* PERFORMANCE_H */
