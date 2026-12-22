#ifndef FRIEND_PARTY_H
#define FRIEND_PARTY_H

/**
 * @file friend_party.h
 * @brief Friends As Party (MP only): shows the local player's PSN friends in the party
 *        color (blue compass arrow and name) like party members, as the PC version does
 *        with Steam friends.
 *
 * Client side, only the console running the plugin sees it.
 */

#include <stdbool.h>
#include <stdint.h>

#include "defines.h"

#define FRIEND_PARTY_MAX_CLIENTS 18

t5nhd(int, CG_IsPartyMember, (int localClientNum, int clientNum));
t5nd(void, LiveFriends_Rebuild, (int localClientNum));

/** Installs the hook. Returns the negative hook error. */
int friend_party_init();
/**
 * Matches the clients' xuids against the game's friends list, at most every
 * FRIEND_PARTY_REFRESH_US. Main thread, every frame.
 */
void friend_party_refresh(bool inGame);

#endif /* FRIEND_PARTY_H */
