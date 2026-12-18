#include "voice_chat.h"

#include <stdint.h>

#include "cshook.h"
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

// May run off the main thread; only byte stores, so a race with voice_chat_update at
// worst restores an older game value once.
void Voice_SetDisabled_Hook(int disabled) {
    if (!applied) {
        Voice_SetDisabled_Trampoline(disabled);
        return;
    }
    // Restored when the option is turned off, the flag itself stays set.
    savedValue = (uint8_t)disabled;
}

int voice_chat_init() {
    t5nmhi(Voice_SetDisabled);
    return cs_hook_install(Voice_SetDisabled, CS_HOOK_TYPE_CTR);
}
