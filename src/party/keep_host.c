#include "keep_host.h"

#include <stdio.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"

#define PARTY_WANTS_MIGRATION(party) (*(uint8_t*)((party) + T5_PartyWantsMigrationOffset))

static bool should_keep_host(int party) {
    return hostMenu.forceHost && host_menu_party_is_local_host(party);
}

void Party_StartHostMigration_Hook(int party) {
    if (!should_keep_host(party)) {
        Party_StartHostMigration_Trampoline(party);
        return;
    }
    // The countdown doesn't start while the flag is set, a finished migration clears it.
    PARTY_WANTS_MIGRATION(party) = 0;
    printf(T5INFO "Keep Host: skipped the search for a better host.");
}

int keep_host_init() {
    t5nmhi(Party_StartHostMigration);
    return cs_hook_install(Party_StartHostMigration, CS_HOOK_TYPE_CTR);
}
