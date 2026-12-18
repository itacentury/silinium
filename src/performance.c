#include "performance.h"

#include <stdio.h>
#include <string.h>

#include "cshook.h"
#include "host_menu.h"
#include "host_menu_ui.h"
#include "notify.h"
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

// The ping of the current snapshot, not the scoreboard's: that one only updates while
// the scoreboard is open. As host it would be the loopback.
static int read_own_ping() {
    if (!Dvar_GetBool("cl_ingame") || !CG_CLIENTINFO_BASE) {
        return -1;
    }
    int snap = CG_SNAP;
    return snap ? *(int*)(snap + T5_SnapPingOffset) : -1;
}

// sys_game_get_temperature (syscall 383) fails with ENOSYS in the game process, so the
// temperatures come from webMAN, which reads them in the VSH.
#define TEMPERATURE_INTERVAL_US 5000000
#define TEMPERATURE_PATH "/cpursx.ps3"
// Long enough for "CPU: " or "RSX: " and the digits that follow.
#define TEMPERATURE_CARRY 15

typedef struct TemperatureScan {
    char carry[TEMPERATURE_CARRY];
    int carryLength;
    int cpu;
    int rsx;
} TemperatureScan;

// The number right after the first label in text, -1 if there is none; -2 if the
// digits run up to the end, so the next piece may continue them.
static int find_temperature(const char* text, int length, const char* label) {
    int labelLength = strlen(label);
    for (int i = 0; i + labelLength <= length; i++) {
        if (strncmp(text + i, label, labelLength) != 0) {
            continue;
        }
        int digit = i + labelLength;
        int value = 0;
        int end = digit;
        while (end < length && end - digit < 3 && text[end] >= '0' && text[end] <= '9') {
            value = value * 10 + text[end] - '0';
            end++;
        }
        if (end == length) {
            return -2;
        }
        if (end > digit) {
            return value;
        }
    }
    return -1;
}

// webMAN's page reads "CPU: 62°C ... RSX: 55°C" (cpursx.h); only the digits are read,
// so the encoding of the degree sign doesn't matter.
static bool scan_temperatures(const char* data, int length, void* context) {
    TemperatureScan* scan = context;
    char window[TEMPERATURE_CARRY + NOTIFY_WEBMAN_CHUNK];
    if (length > NOTIFY_WEBMAN_CHUNK) {
        length = NOTIFY_WEBMAN_CHUNK;
    }
    memcpy(window, scan->carry, scan->carryLength);
    memcpy(window + scan->carryLength, data, length);
    int windowLength = scan->carryLength + length;

    if (scan->cpu < 0) {
        int cpu = find_temperature(window, windowLength, "CPU: ");
        scan->cpu = cpu >= 0 ? cpu : -1;
    }
    if (scan->rsx < 0) {
        int rsx = find_temperature(window, windowLength, "RSX: ");
        scan->rsx = rsx >= 0 ? rsx : -1;
    }

    scan->carryLength =
        windowLength < TEMPERATURE_CARRY ? windowLength : TEMPERATURE_CARRY;
    memcpy(scan->carry, window + windowLength - scan->carryLength, scan->carryLength);
    return scan->cpu < 0 || scan->rsx < 0;
}

// Whether the line is drawn: only then are ping and temperatures collected.
static bool performance_shown() { return hostMenu.showPerformance || hostMenu.open; }

// Written by the host menu thread, -1 while the line isn't shown or webMAN hasn't
// answered yet; a failed read keeps the last value.
static volatile int cpuTemperature = -1;
static volatile int rsxTemperature = -1;

void performance_update() {
    static system_time_t lastRead;
    static bool warned;
    if (!performance_shown() || !notify_available()) {
        cpuTemperature = -1;
        rsxTemperature = -1;
        lastRead = 0;
        return;
    }
    system_time_t now = sys_time_get_system_time();
    if (lastRead && now - lastRead < TEMPERATURE_INTERVAL_US) {
        return;
    }
    lastRead = now;
    TemperatureScan scan = {.cpu = -1, .rsx = -1};
    notify_webman_get(TEMPERATURE_PATH, scan_temperatures, &scan);
    if (scan.cpu >= 0) {
        cpuTemperature = scan.cpu;
    }
    if (scan.rsx >= 0) {
        rsxTemperature = scan.rsx;
    }
    if ((scan.cpu < 0 || scan.rsx < 0) && !warned) {
        warned = true;
        printf(T5WARNING "No temperatures from webMAN's " TEMPERATURE_PATH ".");
    }
}

static void finish_window(system_time_t now) {
    bool shown = performance_shown();
    // Not svs.clients: on the console it isn't 0 for a non-host in a match.
    current.server = Dvar_GetBool("sv_running");
    current.ping = shown && !current.server ? read_own_ping() : -1;
    // The webMAN request stays off this thread: the server is only woken after this hook.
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
    t5nmhi(SV_WakeServer);
    t5nmhi(SV_WaitServer);

    int res;
    if ((res = cs_hook_install(SV_WakeServer, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return cs_hook_install(SV_WaitServer, CS_HOOK_TYPE_CTR);
}
