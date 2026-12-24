#include "performance.h"

#include <stdio.h>
#include <string.h>
#include <sys/ppu_thread.h>
#include <sys/timer.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "notify.h"
#include "offsets.h"

#define PERFORMANCE_WINDOW_US 500000
/** A window older than this belongs to a session that is gone, it isn't shown. */
#define PERFORMANCE_STALE_US 3000000

typedef struct PerformanceWindow {
    system_time_t duration;  ///< set when the window ends
    int frames;
    int frameMsTotal;
    int frameMsMax;
    bool server;  ///< a server ran when the window ended: the wait is shown, not the ping
    system_time_t waitTotal;
    system_time_t waitMax;
    int ping;            ///< local player's ping to the host, -1 if unknown
    int cpuTemperature;  ///< degrees in temperatureUnit, -1 if it couldn't be read
    int rsxTemperature;
    char temperatureUnit;
} PerformanceWindow;

// All on the main thread: Com_Frame, the waits and the drawing run there. Only the
// temperatures are read on their own thread, see temperature_thread.
static PerformanceWindow current;
static PerformanceWindow last;
static system_time_t windowStart;
static system_time_t lastEnd;

/**
 * The ping of the current snapshot, not the scoreboard's: that one only updates while
 * the scoreboard is open. As host it would be the loopback.
 */
static int read_own_ping() {
    if (!Dvar_GetBool("cl_ingame") || !CG_CLIENTINFO_BASE) {
        return -1;
    }
    int snap = CG_SNAP;
    return snap ? *(int*)(snap + t5o(SnapPingOffset)) : -1;
}

/**
 * sys_game_get_temperature (syscall 383) fails with ENOSYS in the game process, so the
 * temperatures come from webMAN, which reads them in the VSH.
 */
#define TEMPERATURE_INTERVAL_US 5000000
/** Also read while hidden, so the values are there as soon as the menu opens. */
#define TEMPERATURE_HIDDEN_INTERVAL_US 30000000
#define TEMPERATURE_PATH "/cpursx.ps3"
/**
 * How far after the digits the unit letter is looked for: past the degree sign, which
 * may be `"\xB0"`, `"\xC2\xB0"` or "&deg;".
 */
#define TEMPERATURE_UNIT_SEARCH 7
/** Long enough for "CPU: " or "RSX: ", the digits and the unit that follow. */
#define TEMPERATURE_CARRY 20

typedef struct TemperatureScan {
    char carry[TEMPERATURE_CARRY];
    int carryLength;
    int cpu;
    int rsx;
    char unit;
} TemperatureScan;

/**
 * The unit letter after the digits at text[start], 'C' if there is none within
 * TEMPERATURE_UNIT_SEARCH; 0 if the text ends before, so the next piece may hold it.
 */
static char find_unit(const char* text, int length, int start) {
    for (int i = start; i < start + TEMPERATURE_UNIT_SEARCH; i++) {
        if (i == length) {
            return 0;
        }
        if (text[i] == 'C' || text[i] == 'F') {
            return text[i];
        }
    }
    return 'C';
}

/**
 * The number right after the first label in text and its unit in *unit, -1 if there
 * is none; -2 if the digits or the unit run up to the end, so the next piece may
 * continue them.
 */
static int find_temperature(const char* text, int length, const char* label, char* unit) {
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
            *unit = find_unit(text, length, end);
            return *unit ? value : -2;
        }
    }
    return -1;
}

/**
 * webMAN's page reads "CPU: 62°C ... RSX: 55°C" (cpursx.h), with °F when webMAN is set
 * to Fahrenheit (that page is unverified on console). Only the digits and the unit
 * letter are read, so the encoding of the degree sign doesn't matter.
 */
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
        char unit;
        int cpu = find_temperature(window, windowLength, "CPU: ", &unit);
        scan->cpu = cpu >= 0 ? cpu : -1;
        if (cpu >= 0) {
            scan->unit = unit;
        }
    }
    if (scan->rsx < 0) {
        char unit;
        int rsx = find_temperature(window, windowLength, "RSX: ", &unit);
        scan->rsx = rsx >= 0 ? rsx : -1;
        if (rsx >= 0) {
            scan->unit = unit;
        }
    }

    scan->carryLength =
        windowLength < TEMPERATURE_CARRY ? windowLength : TEMPERATURE_CARRY;
    memcpy(scan->carry, window + windowLength - scan->carryLength, scan->carryLength);
    return scan->cpu < 0 || scan->rsx < 0;
}

/** Whether the values are drawn: then the temperatures are read more often. */
static bool performance_shown() { return hostMenu.showPerformance || hostMenu.open; }

// Written by the temperature thread, -1 while webMAN isn't there or hasn't answered yet;
// a failed read keeps the last value.
static volatile int cpuTemperature = -1;
static volatile int rsxTemperature = -1;
/** webMAN uses one unit for the whole page. */
static volatile char temperatureUnit = 'C';

static void read_temperatures() {
    static system_time_t lastRead;
    static bool warned;
    if (!notify_available()) {
        cpuTemperature = -1;
        rsxTemperature = -1;
        lastRead = 0;
        return;
    }
    system_time_t now = sys_time_get_system_time();
    system_time_t interval =
        performance_shown() ? TEMPERATURE_INTERVAL_US : TEMPERATURE_HIDDEN_INTERVAL_US;
    if (lastRead && now - lastRead < interval) {
        return;
    }
    lastRead = now;
    TemperatureScan scan = {.cpu = -1, .rsx = -1};
    notify_webman_get(TEMPERATURE_PATH, scan_temperatures, &scan);
    if (scan.cpu >= 0 || scan.rsx >= 0) {
        temperatureUnit = scan.unit;
    }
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

/**
 * Below the host menu thread (1000): a busy webMAN can block a read for a long time,
 * which must not hold up the pad input.
 */
#define TEMPERATURE_THREAD_PRIORITY 2000
/**
 * Taken from the game's memory budget (see the memory note in CLAUDE.md), so kept
 * small: the deepest frame holds the 512 byte chunk, the request and the scan window.
 */
#define TEMPERATURE_THREAD_STACK 0x2000
#define TEMPERATURE_THREAD_SLEEP_US 100000

static void temperature_thread(uint64_t arg) {
    (void)arg;
    for (;;) {
        read_temperatures();
        sys_timer_usleep(TEMPERATURE_THREAD_SLEEP_US);
    }
}

static void finish_window(system_time_t now) {
    // Not svs.clients: on the console it isn't 0 for a non-host in a match.
    current.server = Dvar_GetBool("sv_running");
    // Also while hidden, so the first window after opening the menu has every value.
    current.ping = !current.server ? read_own_ping() : -1;
    // The webMAN request stays off this thread: the server is only woken after this hook.
    current.cpuTemperature = cpuTemperature;
    current.rsxTemperature = rsxTemperature;
    current.temperatureUnit = temperatureUnit;
    current.duration = now - windowStart;
    last = current;
    lastEnd = now;
    memset(&current, 0, sizeof(current));
    windowStart = now;
}

/** Com_Frame calls it every frame, also while no server runs (see offsets.h). */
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

bool performance_values(PerformanceValues* out) {
    if (!lastEnd || sys_time_get_system_time() - lastEnd > PERFORMANCE_STALE_US) {
        return false;
    }
    int frames = last.frames;
    // Frames per second, also from a window shorter than a second.
    out->fps = last.duration
                   ? (int)((frames * 1000000LL + last.duration / 2) / last.duration)
                   : 0;
    out->frameMs = frames ? last.frameMsTotal / frames : 0;
    out->frameMsMax = last.frameMsMax;
    out->server = last.server;
    out->waitMs = frames ? (int)(last.waitTotal / frames / 1000) : 0;
    out->waitMsMax = (int)(last.waitMax / 1000);
    out->ping = last.ping;
    out->cpuTemperature = last.cpuTemperature;
    out->rsxTemperature = last.rsxTemperature;
    out->temperatureUnit = last.temperatureUnit;
    return true;
}

int performance_init() {
    t5nhi(SV_WakeServer);
    t5nhi(SV_WaitServer);

    int res;
    if ((res = cs_hook_install(SV_WakeServer, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(SV_WaitServer, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }

    // Optional, the overlay leaves the temperatures out without it.
    sys_ppu_thread_t id;
    if ((res = sys_ppu_thread_create(
             &id, temperature_thread, 0, TEMPERATURE_THREAD_PRIORITY,
             TEMPERATURE_THREAD_STACK, 0, "[Silinium] temperatures")) != CELL_OK) {
        printf(T5WARNING "Temperature thread not started (0x%08X), no temperatures.",
               res);
    }
    return 0;
}
