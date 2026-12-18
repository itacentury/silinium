#include "performance.h"

#include <stdio.h>
#include <string.h>
#include <sys/process.h>

#include "cshook.h"
#include "host_menu.h"
#include "host_menu_ui.h"
#include "offsets.h"

#define PERFORMANCE_WINDOW_US 1000000
// A window older than this belongs to a session that is gone, it isn't shown.
#define PERFORMANCE_STALE_US 3000000

typedef struct PerformanceWindow {
    int frames;
    int frameMsTotal;
    int frameMsMax;
    bool server;  // a server ran when the window ended: the wait is shown, not the ping
    system_time_t waitTotal;
    system_time_t waitMax;
    int ping;            // local player's ping to the host, -1 if unknown
    int cpuTemperature;  // degrees Celsius, -1 if it couldn't be read
    int rsxTemperature;
} PerformanceWindow;

// All on the main thread: Com_Frame, the waits and the drawing run there. Only the
// temperatures are read on the host menu thread, see performance_update.
static PerformanceWindow current;
static PerformanceWindow last;
static system_time_t windowStart;
static system_time_t lastEnd;

// The ping the scoreboard shows for the local player. As host it would be the loopback.
static int read_own_ping() {
    if (!Dvar_GetBool("cl_ingame") || !CG_CLIENTINFO_BASE) {
        return -1;
    }
    int clientNum = CG_CLIENTNUM;
    if (clientNum < 0 || clientNum >= HOST_MENU_MAX_CLIENTS) {
        return -1;
    }
    void* score = CG_GetLocalClientScore(0);
    return score ? *(int*)((char*)score + T5_ScorePingOffset) : -1;
}

// LV2 syscall 383, sys_game_get_temperature (sensor 0 = Cell, 1 = RSX), as webMAN uses
// it.
static int sys_game_get_temperature(int sensor, uint32_t* temperature) {
    system_call_2(383, sensor, (uintptr_t)temperature);
    return_to_user_prog(int);
}

// Set after the first failure: never read on the console from the game process so far,
// the error is logged once instead of retried every window.
static bool temperatureUnavailable;

// Degrees Celsius in the top byte, as webMAN reads it (unverified here), -1 on failure.
static int read_temperature(int sensor) {
    if (temperatureUnavailable) {
        return -1;
    }
    uint32_t value = 0;
    int res = sys_game_get_temperature(sensor, &value);
    if (res != 0) {
        temperatureUnavailable = true;
        printf(T5WARNING "sys_game_get_temperature(%d) failed: 0x%08X.", sensor, res);
        return -1;
    }
    return value >> 24;
}

// Whether the line is drawn: only then are ping and temperatures collected.
static bool performance_shown() { return hostMenu.showPerformance || hostMenu.open; }

// Written by the host menu thread, -1 while the line isn't shown.
static volatile int cpuTemperature = -1;
static volatile int rsxTemperature = -1;

void performance_update() {
    static system_time_t lastRead;
    if (!performance_shown()) {
        cpuTemperature = -1;
        rsxTemperature = -1;
        lastRead = 0;
        return;
    }
    system_time_t now = sys_time_get_system_time();
    if (lastRead && now - lastRead < PERFORMANCE_WINDOW_US) {
        return;
    }
    lastRead = now;
    cpuTemperature = read_temperature(0);
    rsxTemperature = read_temperature(1);
}

static void finish_window(system_time_t now) {
    bool shown = performance_shown();
    // Not svs.clients: on the console it isn't 0 for a non-host in a match.
    current.server = Dvar_GetBool("sv_running");
    current.ping = shown && !current.server ? read_own_ping() : -1;
    // The syscall stays off this thread: the server is only woken after this hook.
    current.cpuTemperature = shown ? cpuTemperature : -1;
    current.rsxTemperature = shown ? rsxTemperature : -1;
    last = current;
    lastEnd = now;
    memset(&current, 0, sizeof(current));
    windowStart = now;
}

// Com_Frame calls it every frame, also while no server runs (see offsets.h).
int SV_WakeServer_Hook(int unknown, int msec) {
    // msec 0 comes from the client calls outside Com_Frame, not from a frame.
    if (msec <= 0) {
        return SV_WakeServer_Trampoline(unknown, msec);
    }

    system_time_t now = sys_time_get_system_time();
    if (!windowStart) {
        windowStart = now;
    } else if (now - windowStart >= PERFORMANCE_WINDOW_US) {
        finish_window(now);
    }
    current.frames++;
    current.frameMsTotal += msec;
    if (msec > current.frameMsMax) {
        current.frameMsMax = msec;
    }
    return SV_WakeServer_Trampoline(unknown, msec);
}

void SV_WaitServer_Hook() {
    if (!Sys_IsMainThread()) {
        SV_WaitServer_Trampoline();
        return;
    }

    system_time_t start = sys_time_get_system_time();
    SV_WaitServer_Trampoline();
    system_time_t duration = sys_time_get_system_time() - start;
    current.waitTotal += duration;
    if (duration > current.waitMax) {
        current.waitMax = duration;
    }
}

// Appends to out at length, returns the new length (unchanged once out is full).
static int append(char* out, int size, int length, const char* format, int value) {
    if (length < 0 || length >= size) {
        return length;
    }
    return length + snprintf(out + length, size - length, format, value);
}

bool performance_text(char* out, int size) {
    if (!lastEnd || sys_time_get_system_time() - lastEnd > PERFORMANCE_STALE_US) {
        return false;
    }
    int fps = last.frames;
    int length = snprintf(out, size, "%d fps | frame %d/%d ms", fps,
                          fps ? last.frameMsTotal / fps : 0, last.frameMsMax);
    if (last.server && length >= 0 && length < size) {
        length += snprintf(out + length, size - length, " | sv wait %d/%d ms",
                           fps ? (int)(last.waitTotal / fps / 1000) : 0,
                           (int)(last.waitMax / 1000));
    }
    if (last.ping >= 0) {
        length = append(out, size, length, " | ping %d ms", last.ping);
    }
    if (last.cpuTemperature >= 0) {
        length = append(out, size, length, " | cpu %d C", last.cpuTemperature);
    }
    if (last.rsxTemperature >= 0) {
        append(out, size, length, " | rsx %d C", last.rsxTemperature);
    }
    return true;
}

int performance_init() {
    t5nmi(CG_GetLocalClientScore);
    t5nmhi(SV_WakeServer);
    t5nmhi(SV_WaitServer);

    int res;
    if ((res = cs_hook_install(SV_WakeServer, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return cs_hook_install(SV_WaitServer, CS_HOOK_TYPE_CTR);
}
