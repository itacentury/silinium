#ifndef PLAYERS_H
#define PLAYERS_H

/**
 * @file players.h
 * @brief Server-side player, team and weapon lookups shared by the gameplay features (MP
 *        only).
 */

#include <stdbool.h>

#include "offsets.h"

#define LEVEL_CLIENTS (*(int*)T5_LevelClients)
#define GCLIENT(clientNum) (LEVEL_CLIENTS + (clientNum) * T5_GClientSize)
#define GCLIENT_TEAM(gclient) (*(int*)((gclient) + T5_GClientTeamOffset))
#define ENT_CLIENT(ent) (*(int*)((char*)(ent) + T5_GEntityClientOffset))

/** Whether the internal weapon name is one of the four sniper rifles. */
bool players_is_sniper_weapon(const char* weapon);

/** The current g_gametype, "" if unknown. */
const char* players_current_gametype();

/** The host's server gclient, 0 if the local client isn't known. */
int players_host_gclient();

#endif /* PLAYERS_H */
