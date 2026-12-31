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

#include <stdint.h>

#include "defines.h"

t5nd(uint8_t*, LiveStats_GetStatsBuffer, (int controller, int kind, int check));
t5nhd(int, DDL_SetFromString, (void* state, const char* value, void* buffer));

/** Writes level 50, COD points and pro perks into the stats of every local player. */
void player_stats_write_recovery();
void player_stats_write_prestige(int prestige);
/** @return the negative hook error, else 0 */
int player_stats_init();

#endif /* PLAYER_STATS_H */
