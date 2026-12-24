#include "keep_host.h"

#include <stdio.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"

#define PARTY_WANTS_MIGRATION(party) (*(uint8_t*)((party) + T5_PartyWantsMigrationOffset))

// Better than any real value in every tie-break, so Force Host also beats a nominee
// another console sends with preferred = 1.
#define KEEP_HOST_NAT_TYPE (-1)
#define KEEP_HOST_FLAG 1
#define KEEP_HOST_BANDWIDTH 0x7FFFFFFF

static bool should_keep_host(int party) {
    return hostMenu.forceHost && host_menu_party_is_local_host(party);
}

/** The party member slot of the local player, or -1 if this console holds none. */
static int local_member_index(int party) {
    for (int i = 0; i < T5_PartyMaxMembers; i++) {
        if (PARTY_MEMBER_USED(party, i) &&
            Live_IsLocalXuid(PARTY_MEMBER_XUID(party, i))) {
            return i;
        }
    }
    return -1;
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
 * Overrides the local player's host vote with preferred = 1.
 *
 * Keep Host votes for the current host (the local player when it hosts). All values are
 * replaced: the game may pass those of another player's nominee it took over. Force
 * Migration votes for the local member when it armed a grab, so it wins the migration it
 * started; only the own nomination is boosted, since the hook also fires when the console
 * re-broadcasts a nominee adopted from others. Unmodded consoles compare preferred first
 * as well, so they take the boosted nominee over too. A console the game rates as a bad
 * host would still end the lobby after the won vote; T5_StayHost_Patch (applied with
 * Force Host) prevents that.
 */
void Party_SendNomination_Hook(int party, int localClientNum, int nominee, int preferred,
                               int bandwidth, int natType, int flag) {
    if (should_keep_host(party)) {
        nominee = *(int*)(party + T5_PartyHostIndexOffset);
        preferred = 1;
        natType = KEEP_HOST_NAT_TYPE;
        flag = KEEP_HOST_FLAG;
        bandwidth = KEEP_HOST_BANDWIDTH;
        printf(T5INFO "Keep Host: voting for the local player as host.");
    } else if (hostMenu.grabHost && !host_menu_party_is_local_host(party) &&
               nominee == local_member_index(party)) {
        preferred = 1;
        printf(T5INFO "Force Migration: voting for the local player as host.");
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
