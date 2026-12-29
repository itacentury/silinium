#ifndef KEEP_HOST_H
#define KEEP_HOST_H

/**
 * @file keep_host.h
 * @brief Keeps the local player host of the lobby while Force Host is on, and takes the
 *        host as a member with Force Host Migration.
 *
 * The game marks every new lobby for a host migration: once enough players are there, the
 * host asks all members for a better host before the countdown starts. A member that
 * loses its connection to the host can start the same vote. MP and zombies work the
 * same, addresses in comments are MP's. Traced statically, see offsets.h.
 */

#include <stdbool.h>

#include "defines.h"

t5nhd(void, Party_StartHostMigration, (int party));
t5nhd(void, Party_SendNomination,
      (int party, int localClientNum, int nominee, int preferred, int bandwidth,
       int natType, int flag));
/** 0 if the game rates this console as no good host (see T5_Live_IsGoodHost). */
t5nd(int, Live_IsGoodHost, (int controller, int slots));

t5nd(bool, Party_SendMessage,
     (uint32_t settings, int localClientNum, int memberIndex, uint32_t memberAddress,
      const char* text));
// The netadr (20 bytes) is passed by value, which takes three registers.
t5nd(int, Party_FindMemberByAddress,
     (int party, uint64_t address0, uint64_t address1, uint64_t address2));
t5nhd(int, Party_DispatchMigrationMessage,
      (int party, const char* name, int localClientNum, uint64_t address0,
       uint64_t address1, uint64_t address2, void* msg));

/** Installs the hooks. Returns the negative hook error. */
int keep_host_init();
/**
 * Both hooks are installed. Force Host Migration needs them, it calls one's
 * trampoline.
 */
bool keep_host_available();
/**
 * Starts a host migration as a member and votes for the local player. Main thread.
 *
 * Does nothing outside a public online lobby: a migration ends any other party. Also does
 * nothing while a vote is running, no matter who started it, or if the host announced
 * Silinium's Force Host, which would win the vote.
 */
void keep_host_force_migration();
/**
 * Announces Force Host to the lobby, and disarms the vote of Force Host Migration once
 * its migration is over, so it can't take the host in a later one. Main thread, every
 * frame.
 */
void keep_host_update();

#endif /* KEEP_HOST_H */
