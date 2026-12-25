#include "disable_bomb.h"

#include <stdint.h>
#include <string.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"

#define ENT_TARGETNAME(ent) (*(uint16_t*)((char*)(ent) + T5_GEntityTargetnameOffset))
// The playerState is at the start of the gclient.
#define PS_CURSOR_HINT(ps) (*(int*)((ps) + T5_PsCursorHintOffset))
#define PS_CURSOR_HINT_ENT(ps) (*(int*)((ps) + T5_PsCursorHintEntOffset))
#define PS_CURSOR_HINT_STRING(ps) (*(int*)((ps) + T5_PsCursorHintStringOffset))
#define SV_CONFIGSTRING(index) (((uint16_t*)T5_SvConfigstrings)[index])
#define PLANT_HINT_LETTER (sizeof("PLATFORM_HOLD_TO_") - 1)

/**
 * Whether the entity is the trigger of a bomb site. The prefix covers "bombzone" (sd.gsc,
 * dem.gsc) and "bombzone_dem" (dem.gsc). Once a bomb is planted, dem.gsc turns the same
 * trigger into the defuse trigger. Id 0 is an entity without a targetname.
 */
static bool is_bomb_zone(int entNum) {
    unsigned int targetname = ENT_TARGETNAME(G_ENTITY(entNum));
    return targetname &&
           !strncmp(SL_ConvertToString(targetname, SCRIPTINSTANCE_SERVER), "bombzone", 8);
}

/**
 * Whether the hint of a bomb site is the plant one. The scripts only give these triggers
 * PLATFORM_HOLD_TO_PLANT_EXPLOSIVES or PLATFORM_HOLD_TO_DEFUSE_EXPLOSIVES, so the first
 * letter that differs is enough. Comparing the whole text grew the module by a 64 KB
 * page.
 */
static bool is_plant_hint(int hintString) {
    if (hintString < 0) {
        return false;
    }
    unsigned int text = SV_CONFIGSTRING(T5_ConfigstringHintStrings + hintString);
    return SL_ConvertToString(text, SCRIPTINSTANCE_SERVER)[PLANT_HINT_LETTER] == 'P';
}

/**
 * The use button only acts on the entity picked here, so dropping the pick blocks the
 * plant. Moving the triggers away like the scripts' triggerOff would need their origins
 * restored, and the stock scripts move them too.
 */
void Player_UpdateCursorHints_Hook(void* ent) {
    Player_UpdateCursorHints_Trampoline(ent);

    int ps = ENT_CLIENT(ent);
    if (!hostMenu.disableBomb || PS_CURSOR_HINT_ENT(ps) == T5_EntityNumNone ||
        !is_bomb_zone(PS_CURSOR_HINT_ENT(ps)) ||
        !is_plant_hint(PS_CURSOR_HINT_STRING(ps))) {
        return;
    }
    PS_CURSOR_HINT(ps) = 0;
    PS_CURSOR_HINT_ENT(ps) = T5_EntityNumNone;
}

static bool installed;

bool disable_bomb_available() { return installed; }

int disable_bomb_init() {
    t5nmhi(Player_UpdateCursorHints);
    int res = cs_hook_install(Player_UpdateCursorHints, CS_HOOK_TYPE_CTR);
    installed = res >= 0;
    return res;
}
