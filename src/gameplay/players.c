#include "players.h"

#include <string.h>

#include "host_menu/host_menu.h"
#include "t5.h"

bool players_is_sniper_weapon(const char* weapon) {
    static const char* const snipers[] = {"l96a1_", "wa2000_", "psg1_", "dragunov_"};
    for (unsigned int i = 0; i < sizeof(snipers) / sizeof(*snipers); i++) {
        if (strncmp(weapon, snipers[i], strlen(snipers[i])) == 0) {
            return true;
        }
    }
    return false;
}

const char* players_current_gametype() {
    dvar_s* dvar = Dvar_FindVar("g_gametype");
    return dvar && dvar->current.string ? dvar->current.string : "";
}

int players_host_gclient() {
    if (!CG_CLIENTINFO_BASE || !LEVEL_CLIENTS) {
        return 0;
    }
    return GCLIENT(CG_CLIENTNUM);
}
