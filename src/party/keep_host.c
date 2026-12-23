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

/**
 * Unmodded consoles compare preferred first as well, so they vote for this host too. The
 * game would still end the lobby after the won vote if it rates this console as a bad
 * host, T5_StayHost_Patch (applied with Force Host) prevents that.
 */
void Party_SendNomination_Hook(int party, int localClientNum, int nominee, int preferred,
                               int bandwidth, int natType, int flag) {
    if (should_keep_host(party)) {
        nominee = *(int*)(party + T5_PartyHostIndexOffset);
        preferred = 1;
        printf(T5INFO "Keep Host: voting for the local player as host.");
    }
    Party_SendNomination_Trampoline(party, localClientNum, nominee, preferred, bandwidth,
                                    natType, flag);
}

int keep_host_init() {
    t5nmhi(Party_StartHostMigration);
    t5nmhi(Party_SendNomination);
    int res;
    if ((res = cs_hook_install(Party_StartHostMigration, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return cs_hook_install(Party_SendNomination, CS_HOOK_TYPE_CTR);
}
