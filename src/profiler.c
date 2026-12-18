#include "profiler.h"

#include <stdio.h>
#include <string.h>
#include <sys/process.h>

#include "cshook.h"
#include "host_menu.h"
#include "offsets.h"

#define PROFILER_WINDOW_US 1000000
// A window older than this belongs to a session that is gone, it isn't shown.
#define PROFILER_STALE_US 3000000

typedef struct ProfilerWindow {
    int frames;
    int frameMsTotal;
    int frameMsMax;
    bool server;  // a server ran when the window ended: the wait is shown, not the ping
    system_time_t waitTotal;
    system_time_t waitMax;
    int ping;            // local player's ping to the host, -1 if unknown
    int cpuTemperature;  // degrees Celsius, -1 if it couldn't be read
    int rsxTemperature;
} ProfilerWindow;

// All on the main thread: Com_Frame, the waits and the drawing run there.
static ProfilerWindow current;
static ProfilerWindow last;
static system_time_t windowStart;
static system_time_t lastEnd;
static int frameCount;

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

// Degrees Celsius in the top byte, as webMAN reads it (unverified here), -1 on failure.
static int read_temperature(int sensor) {
    uint32_t value = 0;
    if (sys_game_get_temperature(sensor, &value) != 0) {
        return -1;
    }
    return value >> 24;
}

static void finish_window(system_time_t now) {
    current.server = SV_CLIENTS != 0;
    current.ping = current.server ? -1 : read_own_ping();
    current.cpuTemperature = read_temperature(0);
    current.rsxTemperature = read_temperature(1);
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
    frameCount++;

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

int profiler_frame_count() { return frameCount; }

// Appends to out at length, returns the new length (unchanged once out is full).
static int append(char* out, int size, int length, const char* format, int value) {
    if (length < 0 || length >= size) {
        return length;
    }
    return length + snprintf(out + length, size - length, format, value);
}

bool profiler_text(char* out, int size) {
    if (!lastEnd || sys_time_get_system_time() - lastEnd > PROFILER_STALE_US) {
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

int profiler_init() {
    t5nmi(CG_GetLocalClientScore);
    t5nmhi(SV_WakeServer);
    t5nmhi(SV_WaitServer);

    int res;
    if ((res = cs_hook_install(SV_WakeServer, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return cs_hook_install(SV_WaitServer, CS_HOOK_TYPE_CTR);
}
