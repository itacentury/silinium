#include "friend_party.h"

#include <stdio.h>
#include <string.h>
#include <sys/sys_time.h>

#include "cshook.h"
#include "host_menu.h"
#include "host_menu_ui.h"
#include "offsets.h"

#define FRIEND_PARTY_REFRESH_US 250000
// After boot or a PSN sign-in sceNpBasic may still be loading the friends list at match
// start. An empty list can't be told apart from an account without friends, so the
// rebuild is only retried for a while.
#define FRIEND_PARTY_REBUILD_WINDOW_US 30000000

// The game's own friends list (filled from sceNpBasic on the main thread, rebuilt here
// at match start and while it is still empty, because the game only does it while a
// friends menu is open) and the session's client table. Field meanings are unverified,
// see offsets.h.
#define FRIEND_LIST_COUNT (*(uint32_t*)T5_FriendListCount)
#define FRIEND_ENTRY(i) (T5_FriendList + (i) * T5_FriendEntrySize)
#define FRIEND_ENTRY_XUID(i) (*(uint64_t*)(FRIEND_ENTRY(i) + T5_FriendEntryXuidOffset))
#define SESSION_CLIENT(i) (T5_SessionClients + (i) * T5_SessionClientSize)
#define SESSION_CLIENT_ACTIVE(i) (*(char*)SESSION_CLIENT(i))
#define SESSION_CLIENT_XUID(i) \
    (*(uint64_t*)(SESSION_CLIENT(i) + T5_SessionClientXuidOffset))
#define CG_CLIENT_TEAM(i) \
    (*(int*)(CG_CLIENTINFO_BASE + (i) * 0x5D0 + T5_CgClientTeamOffset))
#define TEAM_FREE 0

// Written and read on the main thread. Only the xuid match is cached, see is_teammate.
static bool friendFlags[FRIEND_PARTY_MAX_CLIENTS];
static system_time_t lastRefresh;
static system_time_t matchStart;
static int lastMatches = -1;
static uint32_t lastListCount = UINT32_MAX;

// Teammates only: a friend on the enemy team must not look like a teammate. The name
// colors check the team themselves, the compass is not verified to. The team is read
// live: a spawn or team switch changes it at once, and a cached team showed the teammate
// color until the next refresh.
static bool is_teammate(int clientNum) {
    if (!CG_CLIENTINFO_BASE) {
        return false;
    }
    int localClientNum = CG_CLIENTNUM;
    if (localClientNum < 0 || localClientNum >= FRIEND_PARTY_MAX_CLIENTS) {
        return false;
    }
    int localTeam = CG_CLIENT_TEAM(localClientNum);
    return localTeam != TEAM_FREE && CG_CLIENT_TEAM(clientNum) == localTeam;
}

int CG_IsPartyMember_Hook(int localClientNum, int clientNum) {
    if (CG_IsPartyMember_Trampoline(localClientNum, clientNum)) {
        return 1;
    }
    if (!hostMenu.friendsAsParty || clientNum < 0 ||
        clientNum >= FRIEND_PARTY_MAX_CLIENTS) {
        return 0;
    }
    return friendFlags[clientNum] && is_teammate(clientNum);
}

static void clear_friend_flags() { memset(friendFlags, 0, sizeof(friendFlags)); }

static bool is_friend_xuid(uint64_t xuid) {
    uint32_t count = FRIEND_LIST_COUNT;
    if (count > T5_FriendListMax) {
        count = T5_FriendListMax;
    }
    // The presence state is not checked: it may lag behind a friend who is in the match.
    for (uint32_t i = 0; i < count; i++) {
        if (FRIEND_ENTRY_XUID(i) == xuid) {
            return true;
        }
    }
    return false;
}

// Matched by xuid against the list the game keeps anyway: the only sceNpBasic access is
// the game's own rebuild, which reads sceNpBasic's local cache, and a changed in-game
// name doesn't matter.
static void update_friend_flags() {
    // cl_ingame turns true during the loading screen, before the cg client info is set.
    if (!CG_CLIENTINFO_BASE) {
        clear_friend_flags();
        return;
    }
    int localClientNum = CG_CLIENTNUM;
    if (localClientNum < 0 || localClientNum >= FRIEND_PARTY_MAX_CLIENTS) {
        clear_friend_flags();
        return;
    }

    int matches = 0;
    for (int i = 0; i < FRIEND_PARTY_MAX_CLIENTS; i++) {
        uint64_t xuid = SESSION_CLIENT_ACTIVE(i) ? SESSION_CLIENT_XUID(i) : 0;
        friendFlags[i] = xuid && is_friend_xuid(xuid);
        matches += friendFlags[i] && is_teammate(i);
    }
    // The offsets are unverified, the log shows on the console whether they match.
    uint32_t listCount = FRIEND_LIST_COUNT;
    if (matches != lastMatches || listCount != lastListCount) {
        lastMatches = matches;
        lastListCount = listCount;
        printf(T5INFO
               "Friends As Party: %d friends in the match, %u in the friends list.",
               matches, listCount);
    }
}

void friend_party_refresh(bool inGame) {
    if (!inGame || !hostMenu.friendsAsParty) {
        clear_friend_flags();
        lastRefresh = 0;
        lastMatches = -1;
        lastListCount = UINT32_MAX;
        return;
    }

    system_time_t now = sys_time_get_system_time();
    if (lastRefresh && now - lastRefresh < FRIEND_PARTY_REFRESH_US) {
        return;
    }
    if (!lastRefresh) {
        matchStart = now;
    }
    if (!lastRefresh ||
        (FRIEND_LIST_COUNT == 0 && now - matchStart < FRIEND_PARTY_REBUILD_WINDOW_US)) {
        LiveFriends_Rebuild(0);
    }
    lastRefresh = now;
    update_friend_flags();
}

int friend_party_init() {
    t5nmhi(CG_IsPartyMember);
    t5nmi(LiveFriends_Rebuild);
    return cs_hook_install(CG_IsPartyMember, CS_HOOK_TYPE_CTR);
}
