#include "voice_chat.h"

#include <stdint.h>

#include "host_menu_ui.h"
#include "offsets.h"

#define VOICE_DISABLED (*(volatile uint8_t*)T5_Voice_Disabled)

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

void voice_chat_update() { set_voice_disabled(hostMenu.disableVoiceChat); }
