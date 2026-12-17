#include "theater_recording.h"

#include <stdio.h>

#include "host_menu_ui.h"
#include "t5.h"

static bool applied;
static bool savedEnabled;

void theater_recording_update(bool inGame) {
    bool disable = hostMenu.disableTheaterRecording;
    if (inGame || disable == applied) {
        return;
    }
    applied = disable;

    dvar_s* dvar = Dvar_FindVar("demo_enabled");
    if (!dvar || dvar->type != DVAR_TYPE_BOOL) {
        printf(T5WARNING "Disable Theater Recording: demo_enabled not found, skipped.");
        return;
    }
    // Only current, like Performance Mode, so the value never reaches the config.
    if (disable) {
        savedEnabled = dvar->current.enabled;
        dvar->current.enabled = false;
    } else {
        dvar->current.enabled = savedEnabled;
    }
    dvar->modified = true;
}
