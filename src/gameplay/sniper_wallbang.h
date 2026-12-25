#ifndef SNIPER_WALLBANG_H
#define SNIPER_WALLBANG_H

/**
 * @file sniper_wallbang.h
 * @brief Snipers Wallbang Any Wall (MP only, host only): sniper bullets pass every wall
 *        with full damage.
 *
 * Players count as a surface too, so a shot also passes through them with full damage and
 * can hit several enemies in a line (not tested on a console).
 *
 * Applies to the host's team, in modes without teams to every player (not tested on a
 * console). The shooter's console still draws the bullet with the normal walls, only the
 * damage changes.
 */

#include <stdbool.h>

#include "defines.h"

t5nhd(void, Bullet_FirePenetrate,
      (void* attacker, float spread, void* weaponParms, void* weaponEnt, int gameTime));
t5nhd(float, BG_GetPenetrationDepth, (void* weaponDef, int surfaceType));

/** Installs the hooks. Returns the negative hook error. */
int sniper_wallbang_init();

/** Whether the hooks are installed, the host menu hides the option otherwise. */
bool sniper_wallbang_available();

/**
 * Undoes what a boosted shot left behind when a terminal error ended the server while it
 * was fired. Call it while no server runs, so matches joined as a client are unaffected.
 */
void sniper_wallbang_reset();

#endif /* SNIPER_WALLBANG_H */
