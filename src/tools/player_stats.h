#ifndef PLAYER_STATS_H
#define PLAYER_STATS_H

/**
 * @file player_stats.h
 * @brief Quick Recovery, Prestige and the stats side of Prestige Unlocks (MP only).
 *
 * They apply to the stats the game is using: those of Combat Training in its lobbies,
 * else the normal ones.
 *
 * Every controller has stats of its own. A split screen guest gets a copy of the first
 * player's when they join (0x6ABCC0), so what is changed after that is written to every
 * local player.
 */

#include <stdbool.h>
#include <stdint.h>

#include "defines.h"

// Kinds of LiveStats_GetStatsBuffer. From static analysis: reading and writing the Combat
// Training stats through kind 5 is unverified on a console.
#define STATS_KIND_ACTIVE 0  ///< Combat Training's in its lobbies, else the normal ones
#define STATS_KIND_NORMAL 1  ///< the normal ones, also in a Combat Training lobby
#define STATS_KIND_COMBAT_TRAINING 5  ///< Combat Training's, also in other lobbies

t5nd(uint8_t*, LiveStats_GetStatsBuffer, (int controller, int kind, int check));
t5nhd(int, DDL_SetFromString, (void* state, const char* value, void* buffer));

/**
 * Why the stats of the local players can't be changed now: the game would drop a change
 * made before the download or without a PSN sign-in.
 *
 * @return a text for the menu, NULL if they can be changed
 */
const char* player_stats_change_error(int kind);
/**
 * Why the first player's stats can't be read now. Unlike for a change, stats that were
 * downloaded before a sign-out are fine.
 *
 * @return a text for the menu, NULL if they can be read
 */
const char* player_stats_read_error(int kind);
/**
 * Writes level 50, COD points and pro perks into the stats of every local player.
 *
 * @return like player_stats_change_error, nothing was written then
 */
const char* player_stats_write_recovery();
/** @return like player_stats_write_recovery */
const char* player_stats_write_prestige(int prestige);
/** The first player's prestige in the stats that player_stats_write_prestige changes. */
int player_stats_prestige();
/**
 * The game only uploads a buffer that is marked as changed (static analysis only,
 * unverified). A guest's is never marked: it is an older copy of the first player's stats
 * and must not replace them.
 */
void player_stats_mark_changed(int controller, uint8_t* stats);
/** @return the negative hook error, else 0 */
int player_stats_init();

#endif /* PLAYER_STATS_H */
