#include "disable_bomb.h"

#include <stdint.h>
#include <string.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"
#include "protection/anti_god_class.h"

#define ENT_CLIENT(ent) (*(int*)((char*)(ent) + T5_GEntityClientOffset))
#define ENT_TARGETNAME(ent) (*(uint16_t*)((char*)(ent) + T5_GEntityTargetnameOffset))
// The playerState is at the start of the gclient.
#define PS_CURSOR_HINT(ps) (*(int*)((ps) + T5_PsCursorHintOffset))
#define PS_CURSOR_HINT_ENT(ps) (*(int*)((ps) + T5_PsCursorHintEntOffset))

/**
 * Whether the entity is a plant trigger. The prefix covers "bombzone" (sd.gsc, dem.gsc)
 * and "bombzone_dem" (dem.gsc). Id 0 is an entity without a targetname.
 */
static bool is_bomb_zone(int entNum) {
    unsigned int targetname = ENT_TARGETNAME(G_ENTITY(entNum));
    return targetname &&
           !strncmp(SL_ConvertToString(targetname, SCRIPTINSTANCE_SERVER), "bombzone", 8);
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
        !is_bomb_zone(PS_CURSOR_HINT_ENT(ps))) {
        return;
    }
    PS_CURSOR_HINT(ps) = 0;
    PS_CURSOR_HINT_ENT(ps) = T5_EntityNumNone;
}

static bool installed;

bool disable_bomb_available() { return installed; }

int disable_bomb_init() {
    // Also set by anti_god_class_init(), set here so the init order doesn't matter.
    t5nmi(SL_ConvertToString);
    t5nmhi(Player_UpdateCursorHints);
    int res = cs_hook_install(Player_UpdateCursorHints, CS_HOOK_TYPE_CTR);
    installed = res >= 0;
    return res;
}
