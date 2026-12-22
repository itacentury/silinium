#ifndef VARIABLE_ZOOM_H
#define VARIABLE_ZOOM_H

/**
 * @file variable_zoom.h
 * @brief Variable Zoom (MP only): the host remembers each player's last zoom level per
 *        variable zoom weapon and restores it when the weapon is given again after a
 *        death or a new round.
 *
 * Only works on the host. The levels are kept per client slot, so a player who leaves
 * and rejoins into another slot starts over.
 *
 * The levels are cleared when G_InitGame loads a new map. Keeping them across the rounds
 * of a round-based mode (SnD) assumes that the round's map_restart reaches G_InitGame
 * with restart != 0 (unverified, only testable on a console).
 */

#include <stdint.h>

#include "defines.h"

#define VARIABLE_ZOOM_MAX_WEAPONS 8

t5nhd(void, PM_UpdateVariableZoom, (void* pm));
t5nhd(int, G_GivePlayerWeapon, (void* ps, int weaponIndex, char altModelIndex, int a4));
/** loadGame: name inferred (unverified), see offsets.h. */
t5nhd(void, G_InitGame,
      (int levelTime, int randomSeed, int restart, int registerDvars, int loadGame));

/** Installs the hooks. Returns the negative hook error. */
int variable_zoom_init();

#endif /* VARIABLE_ZOOM_H */
