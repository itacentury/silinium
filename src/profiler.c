#include "profiler.h"

#include <stdio.h>
#include <string.h>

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
    int npCalls;
    system_time_t npTotal;
    system_time_t npMax;
} ProfilerWindow;

// All on the main thread: the server tick, the waits and the drawing run there.
static ProfilerWindow current;
static ProfilerWindow last;
static system_time_t windowStart;
static system_time_t lastEnd;

static void finish_window(system_time_t now) {
    last = current;
    lastEnd = now;
    memset(&current, 0, sizeof(current));
    windowStart = now;

    int fps = last.frames;
    printf(T5INFO
           "Profiler: %d fps, frame avg %d max %d ms, server wait avg %d max %d ms, "
           "np %d calls %d max %d ms",
           fps, fps ? last.frameMsTotal / fps : 0, last.frameMsMax,
           fps ? (int)(last.waitTotal / fps / 1000) : 0, (int)(last.waitMax / 1000),
           last.npCalls, (int)(last.npTotal / 1000), (int)(last.npMax / 1000));
}

int SV_WakeServer_Hook(int unknown, int msec) {
    // msec 0 comes from the client calls outside Com_Frame, not from a frame.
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

void profiler_add_np_call(system_time_t duration) {
    if (!hostMenu.profiler) {
        return;
    }
    current.npCalls++;
    current.npTotal += duration;
    if (duration > current.npMax) {
        current.npMax = duration;
    }
}

bool profiler_text(char* out, int size) {
    if (!hostMenu.profiler || !lastEnd ||
        sys_time_get_system_time() - lastEnd > PROFILER_STALE_US) {
        return false;
    }
    int fps = last.frames;
    snprintf(out, size, "%d fps | frame %d/%d ms | sv wait %d/%d ms | np %d (%d ms)", fps,
             fps ? last.frameMsTotal / fps : 0, last.frameMsMax,
             fps ? (int)(last.waitTotal / fps / 1000) : 0, (int)(last.waitMax / 1000),
             last.npCalls, (int)(last.npTotal / 1000));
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
