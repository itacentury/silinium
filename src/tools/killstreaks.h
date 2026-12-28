#ifndef KILLSTREAKS_H
#define KILLSTREAKS_H

/**
 * @file killstreaks.h
 * @brief The killstreaks of all players for the visuals of the DEBUG tab (MP only).
 *
 * Debug builds only. The server keeps them in script variables (self.pers) and sends them
 * to nobody, so they are only known on the host. A mod with killstreaks of its own may
 * not fill these variables.
 */

#ifdef SILINIUM_DEBUG

/** The most earned killstreaks a player is shown with. */
#define KILLSTREAKS_EARNED_MAX 5

typedef struct PlayerKillstreaks {
    int kills;                           ///< the current killstreak, 0 after a death
    int earnedCount;                     ///< entries in earned
    int earned[KILLSTREAKS_EARNED_MAX];  ///< weapon indices, the next one to use first
} PlayerKillstreaks;

/** Forgets the names without a weapon: another map has other string ids and weapons. */
void killstreaks_on_server_scripts_loaded();
/**
 * Copies the killstreaks of a player out of the script variables. Server thread, every
 * frame of the player: only there the scripts don't run at the same time.
 */
void killstreaks_client_frame(void* ent);
/** @return the last copy, NULL if the console isn't the host. Any thread. */
const PlayerKillstreaks* killstreaks_of(int clientNum);
/**
 * @return the weapon's WeaponVariantDef, 0 for an index outside the table or an empty
 * slot (whether there are any is unverified)
 */
int killstreaks_weapon_variant(int weapon);

#endif

#endif /* KILLSTREAKS_H */
