#include "killcam_playercard.h"

#include "host_menu/host_menu.h"
#include "offsets.h"

#define KILLCAM_DVAR "killcam_final"
/** The type the game's own setclientdvar sends with. */
#define SERVER_COMMAND_RELIABLE 1

/** String id of "begin", 0 until the first server script load. */
static unsigned int beginString;

void killcam_playercard_init() { t5nmi(SV_GameSendServerCommand); }

void killcam_playercard_update() {
    if (!Dvar_GetBool(KILLCAM_DVAR)) {
        Dvar_SetStringByName(KILLCAM_DVAR, "1");
    }
}

void killcam_playercard_on_server_scripts_loaded() {
    beginString = SL_GetString("begin", 1, SCRIPTINSTANCE_SERVER);
}

void killcam_playercard_on_server_notify(unsigned int notifyListOwnerId,
                                         unsigned int stringValue) {
    if (!beginString || stringValue != beginString || !notifyListOwnerId) {
        return;
    }

    int count = host_menu_max_clients();
    for (int i = 0; i < count; i++) {
        if (FindEntityId(SCRIPTINSTANCE_SERVER, i, CLASS_NUM_ENTITY, 0) ==
            notifyListOwnerId) {
            SV_GameSendServerCommand(i, SERVER_COMMAND_RELIABLE,
                                     "v " KILLCAM_DVAR " \"1\"");
            return;
        }
    }
}
