#ifndef ANTI_GOD_CLASS_H
#define ANTI_GOD_CLASS_H

/**
 * @file anti_god_class.h
 * @brief Fixes the godmode/invisible custom classes of clients (MP only, host only).
 */

#include <stdint.h>

#include "defines.h"
#include "offsets.h"

/**
 * The game passes netadr_t by value in r3-r5 (assumed from the disassembly). The hook
 * takes the three register words as they are instead of depending on how the compiler
 * would pass a 20-byte struct.
 */
t5nhd(void, SV_ReceiveStats, (uint64_t from0, uint64_t from1, uint64_t from2, void* msg));
t5nd(void, player_die,
     (void* self, void* inflictor, void* attacker, int damage, int meansOfDeath,
      int weapon, const float* dir, int hitLoc, int psTimeOffset));
t5nd(void*, Com_GetServerDObj, (int entnum));

/**
 * Installs the stats hook that fixes godmode/invisible custom classes of clients (MP
 * only, needs the host menu state and script_fields_init).
 */
int anti_god_class_init();

/** Whether the init succeeded, the host menu hides the option otherwise. */
bool anti_god_class_available();

/**
 * Checks the clients whose stats are already in, for turning the option on in game, and
 * kills a living player who plays a fixed godmode class. Server thread only, the toggle
 * queues it for ClientEndFrame.
 *
 * The fixed body only reaches later getdstat reads: the loadout is read on spawn, so a
 * player who already spawned with the class keeps it until the next spawn. Such a player
 * is killed to respawn with the fixed class; one who plays a clean class and only had a
 * godmode class in another slot is left alive. Only here, the stats hook fixes before
 * the spawn. Calling player_die from ClientEndFrame of another client is assumed to be as
 * safe as the script's suicide() in the same game frame (unverified).
 */
void anti_god_class_check_clients();

/**
 * Drops all queued kills, on every server script load, since a new match reuses the
 * slots.
 */
void anti_god_class_reset();

/**
 * Runs the kill anti_god_class_check_clients queued for this player once the game built
 * its DObj. Server thread, from ClientEndFrame.
 */
void anti_god_class_client_frame(void* ent);

#endif /* ANTI_GOD_CLASS_H */
