#ifndef MAP_VOTE_H
#define MAP_VOTE_H

/**
 * @file map_vote.h
 * @brief Fixes for the game's map vote in public lobbies (MP only, always on).
 *
 * Only the lobby's host draws maps and counts votes, so they act on the console that is
 * or becomes the host. Traced statically, see "Map vote" and "Host migration" in the
 * bo1-re repository.
 */

#include "defines.h"
#include "offsets.h"

#define PARTY_STATE(party) (*(uint8_t*)((party) + T5_PartyStateOffset))
#define PARTY_VOTE_OPEN(party) (*(uint8_t*)((party) + T5_PartyVoteOpenOffset))
#define PARTY_RUNNING(party) (*(int*)((party) + T5_PartyRunningOffset))
#define PARTY_ACTIVE(party) (*(int*)((party) + T5_PartyActiveOffset))
#define PARTY_IS_HOST(party) (*(int*)((party) + T5_PartyIsHostOffset))
#define PARTY_JOINING(party) (*(int*)((party) + T5_PartyJoiningOffset))
#define PARTY_MIGRATING(party) (*(uint8_t*)((party) + T5_PartyMigratingOffset))
#define PARTY_HOST_HEARD_TIME(party) (*(int*)((party) + T5_PartyHostHeardTimeOffset))
#define PLAYLIST_ROTATION_WEIGHT(i) \
    (*(int*)(PLAYLIST_ROTATION_ENTRY(i) + T5_PlaylistRotationWeightOffset))
#define PLAYLIST_ROTATION_REMAINING(i) \
    (*(int*)(PLAYLIST_ROTATION_ENTRY(i) + T5_PlaylistRotationRemainingOffset))

t5nhd(void, Party_BecomeHost, (int party, int localClientNum));
t5nhd(int, Playlist_PickRotationEntry, (int localClientNum, int currentIndex));
t5nd(bool, Party_HasMapPack, (int party, const char* mapName));
t5nd(void, Party_NextRotationMap, (int localClientNum));
t5nd(int, Sys_Milliseconds, ());

/**
 * Installs the hooks. Only after a successful host_menu_init(): it resolves natives the
 * hooks use, and its Menu_PaintAll hook runs map_vote_update().
 *
 * @return the negative hook error
 */
int map_vote_init();
/** Remembers a started match's map, logs party changes. UI thread, every frame. */
void map_vote_update();

#endif /* MAP_VOTE_H */
