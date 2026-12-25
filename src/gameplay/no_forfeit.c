#include "no_forfeit.h"

#include <stdint.h>
#include <stdio.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "offsets.h"
#include "t5.h"

static unsigned int forfeitString;
/** Script object id of level while a started forfeit has to be stopped, else 0. */
static unsigned int pendingLevelId;

void no_forfeit_on_server_scripts_loaded() {
    pendingLevelId = 0;
    forfeitString = SL_GetString("forfeit in progress", 1, SCRIPTINSTANCE_SERVER);
}

void no_forfeit_on_notify(unsigned int notifyListOwnerId, unsigned int stringValue) {
    // The script only listens for the abort after this notify, so it can't be sent yet.
    if (stringValue == forfeitString) {
        pendingLevelId = notifyListOwnerId;
    }
}

void no_forfeit_server_frame() {
    if (!pendingLevelId) {
        return;
    }
    // level.gameForfeited stays set, so the scripts don't start the forfeit again until
    // there were opponents in between.
    uint32_t noParameters[2];  // value (unused), type
    noParameters[1] = T5_VarPrecodePos;
    VM_Notify_Trampoline(SCRIPTINSTANCE_SERVER, pendingLevelId,
                         SL_GetString("abort forfeit", 1, SCRIPTINSTANCE_SERVER),
                         noParameters);
    pendingLevelId = 0;
    printf(T5INFO "Forfeit aborted.");
}

/**
 * The forfeit announces its countdown right after its notify, before the abort can stop
 * it. The stock scripts use this builtin for nothing else.
 */
void GScr_announcement_Hook() {
    if (!pendingLevelId) {
        GScr_announcement_Trampoline();
    }
}

int no_forfeit_init() {
    t5nmhi(GScr_announcement);
    return cs_hook_install(GScr_announcement, CS_HOOK_TYPE_CTR);
}
