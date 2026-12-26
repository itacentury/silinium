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

/**
 * Whether the entity has the targetname sd.gsc looks up for its plant triggers. Defusing
 * uses a trigger of its own there. Id 0 is an entity without a targetname.
 */
static bool is_plant_trigger(int entNum) {
    unsigned int targetname = ENT_TARGETNAME(G_ENTITY(entNum));
    return targetname &&
           !strcmp(SL_ConvertToString(targetname, SCRIPTINSTANCE_SERVER), "bombzone");
}

/**
 * The use button only acts on the entity picked here, so dropping the pick blocks the
 * plant. Moving the triggers away like the scripts' triggerOff would need their origins
 * restored, and the stock scripts move them too.
 *
 * The gametype matters because dem.gsc can use the same targetname, and defuses with the
 * plant trigger.
 */
void Player_UpdateCursorHints_Hook(void* ent) {
    Player_UpdateCursorHints_Trampoline(ent);

    int ps = ENT_CLIENT(ent);
    if (!hostMenu.disableBomb || PS_CURSOR_HINT_ENT(ps) == T5_EntityNumNone ||
        !is_plant_trigger(PS_CURSOR_HINT_ENT(ps)) ||
        strcmp(Dvar_GetString("g_gametype"), "sd") != 0) {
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
