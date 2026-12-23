#include "map_vote.h"

#include <stdio.h>
#include <string.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "party_map.h"
#include "t5.h"

/** The map ring's position in the match that started last, -1 if there is none. */
static int matchRingIndex = -1;
static int matchRingEntry;
static bool matchSeen;
/** The closed vote may still be the one of the last match, see track_vote. */
static bool voteStale;

/**
 * After a match the lobby's host draws the next map. A host that leaves before the draw
 * reached this console leaves the ring as it was in the match.
 */
static bool next_map_missing() {
    int index = PARTY_MAP_RING_INDEX(T5_LobbyParty);
    return matchRingIndex >= 0 && index == matchRingIndex &&
           PARTY_MAP_RING_ENTRY(T5_LobbyParty, index) == matchRingEntry;
}

/**
 * Only the first frame of a match counts: the next host may already send a new ring while
 * this console is still in the match.
 */
static void remember_match_map() {
    if (!host_menu_party_active(T5_LobbyParty)) {
        matchRingIndex = -1;
        matchSeen = false;
        return;
    }
    if (PARTY_RUNNING(T5_LobbyParty)) {
        matchSeen = false;
        // The new lobby's draw arrived. If the host then picks the match's map again, it
        // is meant to stay.
        if (!next_map_missing()) {
            matchRingIndex = -1;
        }
        return;
    }
    if (matchSeen) {
        return;
    }
    matchSeen = true;
    int index = PARTY_MAP_RING_INDEX(T5_LobbyParty);
    if (index < 0 || index >= T5_PartyMapRingSize) {
        matchRingIndex = -1;
        return;
    }
    matchRingIndex = index;
    matchRingEntry = PARTY_MAP_RING_ENTRY(T5_LobbyParty, index);
}

/**
 * After a match a member keeps the closed vote until the new lobby's first partystate. An
 * open vote or a countdown can only come from the new lobby, its start clears the old
 * countdown.
 *
 * Only a match makes the vote stale, a player who joins the lobby gets its real state.
 * LobbyParty stays active during a match. A join doesn't look like one: it sets active
 * only while the lobby is running (0x2023F4). Both static, unverified.
 */
static void track_vote() {
    if (!host_menu_party_active(T5_LobbyParty)) {
        voteStale = false;
        return;
    }
    if (!PARTY_RUNNING(T5_LobbyParty)) {
        voteStale = true;
        return;
    }
    if (PARTY_VOTE_OPEN(T5_LobbyParty) ||
        (PARTY_STATE(T5_LobbyParty) & T5_PartyStateCountdown)) {
        voteStale = false;
    }
}

/**
 * The game opens the vote again on a new host, also when the votes were already counted.
 * The members send their old votes again, so the same votes would be counted a second
 * time, and with Random or Previous change the map once more.
 *
 * It doesn't draw the next map either, only a host that starts the lobby does.
 */
void Party_BecomeHost_Hook(int party, int localClientNum) {
    // During the match nothing is decided, and the lobby start afterwards draws a map.
    bool inPublicLobby =
        party == T5_LobbyParty && Com_IsPublicOnlineGame() && PARTY_RUNNING(party);
    // Not tied to the countdown: the vote stays closed when it is aborted, and a new host
    // starts without one.
    bool decided = inPublicLobby && !PARTY_VOTE_OPEN(party) && !voteStale;
    Party_BecomeHost_Trampoline(party, localClientNum);
    if (decided) {
        PARTY_VOTE_OPEN(party) = 0;
        Party_UpdateState(party);
        printf(T5INFO "Map vote: became host, the decided vote is kept.");
        return;
    }
    if (inPublicLobby && next_map_missing()) {
        matchRingIndex = -1;
        Party_NextRotationMap(localClientNum);
        printf(T5INFO "Map vote: became host after a match, drew the next map.");
    }
}

/** One draw from the current playlist's rotation, indices are within the rotation. */
typedef struct {
    int first;  ///< the rotation's first entry in the table of all playlists
    int count;
    int current;   ///< never drawn
    int previous;  ///< not drawn either, -1 if it may be
} RotationDraw;

static bool rotation_entry_allowed(const RotationDraw* draw, int index) {
    const char* map = PLAYLIST_ROTATION_MAP(draw->first + index);
    return map && Party_HasMapPack(T5_LobbyParty, map);
}

static bool rotation_entry_is_candidate(const RotationDraw* draw, int index) {
    return index != draw->current && index != draw->previous &&
           PLAYLIST_ROTATION_WEIGHT(draw->first + index) > 0 &&
           rotation_entry_allowed(draw, index);
}

static int count_candidates(const RotationDraw* draw, bool withTickets) {
    int candidates = 0;
    for (int i = 0; i < draw->count; i++) {
        if (withTickets && PLAYLIST_ROTATION_REMAINING(draw->first + i) <= 0) {
            continue;
        }
        candidates += rotation_entry_is_candidate(draw, i);
    }
    return candidates;
}

/**
 * Adds the weights instead of resetting to them, so an entry that is still left keeps its
 * ticket and the maps come up as often as the playlist wants. The limit is for entries
 * that are never drawn because someone lacks the map pack.
 */
static void refill_tickets(const RotationDraw* draw) {
    for (int i = draw->first; i < draw->first + draw->count; i++) {
        int limit = PLAYLIST_ROTATION_WEIGHT(i) * 2;
        int tickets = PLAYLIST_ROTATION_REMAINING(i) + PLAYLIST_ROTATION_WEIGHT(i);
        PLAYLIST_ROTATION_REMAINING(i) = tickets < limit ? tickets : limit;
    }
}

/** The ring's entry before the current one, the vote's Previous. */
static int previous_ring_entry() {
    unsigned int index = PARTY_MAP_RING_INDEX(T5_LobbyParty);
    return PARTY_MAP_RING_ENTRY(T5_LobbyParty, (index - 1) % T5_PartyMapRingSize);
}

/**
 * The game draws from a bag of tickets and refills it only once it is empty, so the last
 * map of a bag is known in advance. It may also draw Previous when Random won the vote,
 * and returns entry 0 without checking the map packs if no entry is left.
 */
int Playlist_PickRotationEntry_Hook(int localClientNum, int currentIndex) {
    dvar_s* playlist = Dvar_FindVar("playlist");
    if (!playlist || !party_map_uses_rotation_ring() ||
        Dvar_GetBool("party_linearMapCycle") ||
        Dvar_GetBool("party_linearMapCycleRandom")) {
        return Playlist_PickRotationEntry_Trampoline(localClientNum, currentIndex);
    }
    int slot = party_map_playlist_slot(playlist->current.integer);
    if (slot < 0) {
        return Playlist_PickRotationEntry_Trampoline(localClientNum, currentIndex);
    }

    RotationDraw draw = {PLAYLIST_ROTATION_FIRST(slot), PLAYLIST_ROTATION_COUNT(slot),
                         currentIndex, -1};
    // The ring holds bytes and T5_PlaylistRotationNone means no map.
    if (draw.count > T5_PlaylistRotationNone) {
        draw.count = T5_PlaylistRotationNone;
    }
    // Draws during the countdown are the result of Random.
    if (PARTY_STATE(T5_LobbyParty) & T5_PartyStateCountdown) {
        draw.previous = previous_ring_entry();
    }
    int candidates = count_candidates(&draw, false);
    if (!candidates) {
        draw.previous = -1;
        candidates = count_candidates(&draw, false);
    }
    if (!candidates) {
        if (currentIndex >= 0 && currentIndex < draw.count &&
            rotation_entry_allowed(&draw, currentIndex)) {
            printf(T5INFO "Map vote: no other map can be played, kept entry %i.",
                   currentIndex);
            return currentIndex;
        }
        printf(T5WARNING "Map vote: not everyone has the maps of this playlist.");
        return Playlist_PickRotationEntry_Trampoline(localClientNum, currentIndex);
    }

    int left = count_candidates(&draw, true);
    // Two, so that the draw is open. With tickets for one of them the game doesn't
    // refill.
    bool refill = left < (candidates < 2 ? candidates : 2);
    if (refill) {
        refill_tickets(&draw);
    }

    // The game only leaves out the current entry, one without tickets is never drawn.
    int excluded = draw.previous >= 0 && draw.previous < draw.count
                       ? draw.first + draw.previous
                       : -1;
    int excludedTickets = 0;
    if (excluded >= 0) {
        excludedTickets = PLAYLIST_ROTATION_REMAINING(excluded);
        PLAYLIST_ROTATION_REMAINING(excluded) = 0;
    }
    int index = Playlist_PickRotationEntry_Trampoline(localClientNum, currentIndex);
    if (excluded >= 0) {
        PLAYLIST_ROTATION_REMAINING(excluded) = excludedTickets;
    }

    const char* map =
        index >= 0 && index < draw.count ? PLAYLIST_ROTATION_MAP(draw.first + index) : 0;
    printf(T5INFO "Map vote: drew entry %i (%s), %i of %i maps were left%s.", index,
           map ? map : "?", left, candidates, refill ? ", refilled" : "");
    return index;
}

/** What the lobby menu shows depends on these, see log_party_changes. */
typedef struct {
    int active;
    int running;
    int isHost;
    int joining;
    int migrating;
    int state;
    int voteOpen;
    int privatePartyActive;
} PartySnapshot;

/**
 * After some host migrations the lobby stays without a map vote. The cause is not known
 * yet, the log shows which state it is stuck in.
 */
static void log_party_changes() {
    static PartySnapshot last;
    PartySnapshot now = {
        PARTY_ACTIVE(T5_LobbyParty),    PARTY_RUNNING(T5_LobbyParty),
        PARTY_IS_HOST(T5_LobbyParty),   PARTY_JOINING(T5_LobbyParty),
        PARTY_MIGRATING(T5_LobbyParty), PARTY_STATE(T5_LobbyParty),
        PARTY_VOTE_OPEN(T5_LobbyParty), PARTY_ACTIVE(T5_GameParty),
    };
    if (!memcmp(&now, &last, sizeof(now))) {
        return;
    }
    last = now;
    printf(T5INFO
           "Lobby: active %i, running %i, host %i, joining %i, migrating %i, state 0x%X, "
           "vote open %i, private party %i, host heard %i ms ago.",
           now.active, now.running, now.isHost, now.joining, now.migrating, now.state,
           now.voteOpen, now.privatePartyActive,
           Sys_Milliseconds() - PARTY_HOST_HEARD_TIME(T5_LobbyParty));
}

void map_vote_update() {
    remember_match_map();
    track_vote();
    log_party_changes();
}

int map_vote_init() {
    t5nmhi(Party_BecomeHost);
    t5nmhi(Playlist_PickRotationEntry);
    t5nmi(Party_HasMapPack);
    t5nmi(Party_NextRotationMap);
    t5nmi(Sys_Milliseconds);

    int res;
    if ((res = cs_hook_install(Party_BecomeHost, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return cs_hook_install(Playlist_PickRotationEntry, CS_HOOK_TYPE_CTR);
}
