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

/**
 * The local player's member slot, read from the party's host index. That index is
 * unverified and may be stale during a migration, so it only counts if it points at a
 * used slot with a local xuid.
 *
 * @return the slot, or -1 if the index doesn't point at the local player
 */
static int local_host_member(int party) {
    int member = PARTY_HOST_INDEX(party);
    if (member < 0 || member >= T5_PartyMaxMembers || !PARTY_MEMBER_USED(party, member) ||
        !Live_IsLocalXuid(PARTY_MEMBER_XUID(party, member))) {
        return -1;
    }
    return member;
}

void Party_StartHostMigration_Hook(int party) {
    if (!should_keep_host(party)) {
        Party_StartHostMigration_Trampoline(party);
        return;
    }
    // The countdown doesn't start while the flag is set; a finished migration clears it
    // too (see T5_PartyWantsMigrationOffset).
    PARTY_WANTS_MIGRATION(party) = 0;
    printf(T5INFO "Keep Host: skipped the search for a better host.");
}

/**
 * Unmodded consoles compare preferred first as well, so they vote for this host too. The
 * game would still end the lobby after the won vote if it rates this console as a bad
 * host. T5_GoodHost_NatPatch and T5_GoodHost_BandwidthPatch (applied with Force Host)
 * prevent that for the NAT type and the bandwidth; the lobby still ends without a
 * Demonware connection, after a server lag or with a bad host ratio.
 */
void Party_SendNomination_Hook(int party, int localClientNum, int nominee, int preferred,
                               int bandwidth, int natType, int flag) {
    if (should_keep_host(party)) {
        int member = local_host_member(party);
        if (member >= 0) {
            nominee = member;
            preferred = 1;
            printf(T5INFO "Keep Host: voting for the local player as host.");
        } else {
            printf(T5WARNING
                   "Keep Host: host index %d isn't the local player, vote unchanged.",
                   PARTY_HOST_INDEX(party));
        }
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
