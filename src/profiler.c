#include "profiler.h"

#include <stdio.h>
#include <string.h>
#include <sys/process.h>

#include "cshook.h"
#include "host_menu.h"
#include "host_menu_ui.h"
#include "offsets.h"

#define PROFILER_WINDOW_US 1000000
// A window older than this belongs to a server that is gone, it isn't shown.
#define PROFILER_STALE_US 3000000

typedef struct ProfilerWindow {
    int frames;
    int frameMsTotal;
    int frameMsMax;
    system_time_t waitTotal;
    system_time_t waitMax;
    int pingClients;  // remote clients when the window ended
    int pingTotal;
    int pingMax;
    int cpuTemperature;  // degrees Celsius, -1 if it couldn't be read
    int rsxTemperature;
} ProfilerWindow;

// All on the main thread: the server tick, the waits and the drawing run there.
static ProfilerWindow current;
static ProfilerWindow last;
static system_time_t windowStart;
static system_time_t lastEnd;
static int frameCount;

// The pings the server calculated in its last frame, read once per window.
static void read_pings(ProfilerWindow* window) {
    if (!SV_CLIENTS) {
        return;
    }
    int count = host_menu_max_clients();
    for (int i = 0; i < count; i++) {
        if (!SV_CLIENT_REMOTE_ACTIVE(i)) {
            continue;
        }
        int ping = SV_CLIENT_PING(i);
        window->pingClients++;
        window->pingTotal += ping;
        if (ping > window->pingMax) {
            window->pingMax = ping;
        }
    }
}

// LV2 syscall 383, sys_game_get_temperature (sensor 0 = Cell, 1 = RSX), as webMAN uses
// it.
static int sys_game_get_temperature(int sensor, uint32_t* temperature) {
    system_call_2(383, sensor, (uintptr_t)temperature);
    return_to_user_prog(int);
}

// Degrees Celsius in the top byte, as webMAN reads it (unverified here), -1 on failure.
static int read_temperature(int sensor) {
    uint32_t value = 0;
    if (sys_game_get_temperature(sensor, &value) != 0) {
        return -1;
    }
    return value >> 24;
}

static void finish_window(system_time_t now) {
    read_pings(&current);
    current.cpuTemperature = read_temperature(0);
    current.rsxTemperature = read_temperature(1);
    last = current;
    lastEnd = now;
    memset(&current, 0, sizeof(current));
    windowStart = now;
}

int SV_WakeServer_Hook(int unknown, int msec) {
    // msec 0 comes from the client calls outside Com_Frame, not from a frame.
    if (msec > 0) {
        frameCount++;
    }
    if (!hostMenu.profiler || msec <= 0) {
        return SV_WakeServer_Trampoline(unknown, msec);
    }

    system_time_t now = sys_time_get_system_time();
    if (!windowStart) {
        windowStart = now;
    } else if (now - windowStart >= PROFILER_WINDOW_US) {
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
    if (!hostMenu.profiler || !Sys_IsMainThread()) {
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

int profiler_frame_count() { return frameCount; }

bool profiler_text(char* out, int size) {
    if (!hostMenu.profiler || !lastEnd ||
        sys_time_get_system_time() - lastEnd > PROFILER_STALE_US) {
        return false;
    }
    int fps = last.frames;
    int length = snprintf(out, size, "%d fps | frame %d/%d ms | sv wait %d/%d ms", fps,
                          fps ? last.frameMsTotal / fps : 0, last.frameMsMax,
                          fps ? (int)(last.waitTotal / fps / 1000) : 0,
                          (int)(last.waitMax / 1000));
    if (last.pingClients && length > 0 && length < size) {
        length += snprintf(out + length, size - length, " | ping %d/%d ms",
                           last.pingTotal / last.pingClients, last.pingMax);
    }
    if (last.cpuTemperature >= 0 && length > 0 && length < size) {
        length +=
            snprintf(out + length, size - length, " | cpu %d C", last.cpuTemperature);
    }
    if (last.rsxTemperature >= 0 && length > 0 && length < size) {
        snprintf(out + length, size - length, " | rsx %d C", last.rsxTemperature);
    }
    return true;
}

int profiler_init() {
    t5nmhi(SV_WakeServer);
    t5nmhi(SV_WaitServer);

    int res;
    if ((res = cs_hook_install(SV_WakeServer, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return cs_hook_install(SV_WaitServer, CS_HOOK_TYPE_CTR);
}
