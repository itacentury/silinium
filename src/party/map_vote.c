#include "map_vote.h"

#include <stdio.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "party_map.h"

/**
 * The game opens the vote again on a new host, also when the countdown was running and
 * the votes were already counted. The members send their old votes again, so the same
 * votes would be counted a second time, and with Random or Previous change the map once
 * more.
 */
void Party_BecomeHost_Hook(int party, int localClientNum) {
    // During the match nothing is decided, and the lobby start afterwards draws a map.
    bool inPublicLobby =
        party == T5_LobbyParty && Com_IsPublicOnlineGame() && PARTY_RUNNING(party);
    bool decided = inPublicLobby && (PARTY_STATE(party) & T5_PartyStateCountdown) &&
                   !PARTY_VOTE_OPEN(party);
    Party_BecomeHost_Trampoline(party, localClientNum);
    if (decided) {
        PARTY_VOTE_OPEN(party) = 0;
        Party_UpdateState(party);
        printf(T5INFO "Map vote: became host, the decided vote is kept.");
        return;
    }
}

int map_vote_init() {
    t5nmhi(Party_BecomeHost);
    return cs_hook_install(Party_BecomeHost, CS_HOOK_TYPE_CTR);
}
