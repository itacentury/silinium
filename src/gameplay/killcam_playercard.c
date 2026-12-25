#include "killcam_playercard.h"

#include "host_menu/host_menu.h"

#define KILLCAM_DVAR "killcam_final"

void killcam_playercard_update() {
    if (!Dvar_GetBool(KILLCAM_DVAR)) {
        Dvar_SetStringByName(KILLCAM_DVAR, "1");
    }
}
