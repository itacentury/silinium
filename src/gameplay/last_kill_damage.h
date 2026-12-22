#ifndef LAST_KILL_DAMAGE_H
#define LAST_KILL_DAMAGE_H

/**
 * @file last_kill_damage.h
 * @brief One-Shot Sniper Last Kill (MP only, host only): a sniper bullet that would
 *        score the last kill of the match (in SnD of each round) kills with one hit and
 *        skips the victim's Second Chance.
 *
 * Last kill means: SnD, the host's team shoots and one enemy is alive; TDM, the host's
 * team is one kill from the scorelimit; FFA, the shooter is one kill from the
 * scorelimit. Never for damage to a teammate or to the shooter.
 */

#include <stdbool.h>
#include <stdint.h>

#include "defines.h"

/** The entref is passed through as the register holds it, see offsets.h. */
t5nhd(void, PlayerCmd_finishPlayerDamage, (uint64_t entref));
t5nd(int, Scr_GetPointerType, (unsigned int index, scriptInstance_t inst));
t5nd(void*, Scr_GetEntity, (unsigned int index));

/** Installs the hook. Returns the negative hook error. */
int last_kill_damage_init();

/** Whether the hook is installed, the host menu hides the option otherwise. */
bool last_kill_damage_available();

#endif /* LAST_KILL_DAMAGE_H */
