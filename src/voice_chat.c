#include "voice_chat.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/sys_time.h>

#include "host_menu_ui.h"
#include "offsets.h"
#include "profiler.h"
#include "t5.h"

#define VOICE_DISABLED (*(volatile uint8_t*)T5_Voice_Disabled)

// Long enough that one fight or one quiet phase doesn't decide a segment alone.
#define VOICE_CHAT_AB_SEGMENT_US 30000000

static bool applied;
static uint8_t savedValue;

static void set_voice_disabled(bool disable) {
    if (disable) {
        if (!applied) {
            savedValue = VOICE_DISABLED;
            applied = true;
        }
        if (VOICE_DISABLED != 1) {
            VOICE_DISABLED = 1;
        }
        return;
    }
    if (applied) {
        VOICE_DISABLED = savedValue;
        applied = false;
    }
}

typedef struct AbTotal {
    int frames;
    system_time_t time;
} AbTotal;

// A/B state, main thread only. Frames come from the profiler's Com_Frame count:
// Menu_PaintAll can run more than once per frame.
static bool abActive;
static bool abDisabled;
static system_time_t segmentStart;
static int segmentStartFrame;
static AbTotal abTotals[2];  // indexed by abDisabled

// Tenths of frames per second, the module's printf has no floats.
static int fps_tenths(int frames, system_time_t time) {
    return time ? (int)((system_time_t)frames * 10000000 / time) : 0;
}

static void log_ab(const char* event) {
    int offFps = fps_tenths(abTotals[true].frames, abTotals[true].time);
    int onFps = fps_tenths(abTotals[false].frames, abTotals[false].time);
    printf(T5INFO
           "Voice Chat A/B: %s | total voice off %d.%d fps (%d s), voice on %d.%d fps "
           "(%d s).",
           event, offFps / 10, offFps % 10, (int)(abTotals[true].time / 1000000),
           onFps / 10, onFps % 10, (int)(abTotals[false].time / 1000000));
}

static void finish_segment(system_time_t now) {
    system_time_t time = now - segmentStart;
    int frame = profiler_frame_count();
    int segmentFrames = frame - segmentStartFrame;
    abTotals[abDisabled].frames += segmentFrames;
    abTotals[abDisabled].time += time;

    char event[48];
    int fps = fps_tenths(segmentFrames, time);
    snprintf(event, sizeof(event), "voice %s %d s, %d.%d fps", abDisabled ? "off" : "on",
             (int)(time / 1000000), fps / 10, fps % 10);
    log_ab(event);

    abDisabled = !abDisabled;
    segmentStart = now;
    segmentStartFrame = frame;
}

// Runs the A/B segments, true while they decide the state (A/B on and in a match).
static bool update_ab(bool inGame) {
    if (!hostMenu.voiceChatAb) {
        if (abActive) {
            abActive = false;
            log_ab("stopped");
        }
        return false;
    }
    if (!abActive) {
        abActive = true;
        abDisabled = true;
        segmentStart = 0;
        memset(abTotals, 0, sizeof(abTotals));
    }
    // Loading and lobby frames would skew the segment, a match starts a new one.
    if (!inGame) {
        segmentStart = 0;
        return false;
    }

    system_time_t now = sys_time_get_system_time();
    if (!segmentStart) {
        segmentStart = now;
        segmentStartFrame = profiler_frame_count();
    } else if (now - segmentStart >= VOICE_CHAT_AB_SEGMENT_US) {
        finish_segment(now);
    }
    return true;
}

void voice_chat_update(bool inGame) {
    bool disable = update_ab(inGame) ? abDisabled : hostMenu.disableVoiceChat;
    set_voice_disabled(disable);
}
