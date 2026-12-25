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

/** Whether the hint is the stock defuse one. Id 0 converts to NULL. */
static bool is_defuse_hint(int hintString) {
    if (hintString < 0) {
        return false;
    }
    unsigned int text = SV_CONFIGSTRING(T5_ConfigstringHintStrings + hintString);
    return text && !strcmp(SL_ConvertToString(text, SCRIPTINSTANCE_SERVER),
                           "PLATFORM_HOLD_TO_DEFUSE_EXPLOSIVES");
}

/**
 * The use button only acts on the entity picked here, so dropping the pick blocks the
 * plant. Moving the triggers away like the scripts' triggerOff would need their origins
 * restored, and the stock scripts move them too.
 *
 * A bomb site counts as planting unless it has the defuse hint, so a mod with its own
 * plant hint can't get around the option.
 */
void Player_UpdateCursorHints_Hook(void* ent) {
    Player_UpdateCursorHints_Trampoline(ent);

    int ps = ENT_CLIENT(ent);
    if (!hostMenu.disableBomb || PS_CURSOR_HINT_ENT(ps) == T5_EntityNumNone ||
        !is_bomb_zone(PS_CURSOR_HINT_ENT(ps)) ||
        is_defuse_hint(PS_CURSOR_HINT_STRING(ps))) {
        return;
    }
    PS_CURSOR_HINT(ps) = 0;
    PS_CURSOR_HINT_ENT(ps) = T5_EntityNumNone;
    PS_CURSOR_HINT_STRING(ps) = -1;
}

static bool installed;

bool disable_bomb_available() { return installed; }

int disable_bomb_init() {
    t5nmhi(Player_UpdateCursorHints);
    int res = cs_hook_install(Player_UpdateCursorHints, CS_HOOK_TYPE_CTR);
    installed = res >= 0;
    return res;
}
