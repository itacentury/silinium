#ifndef DISABLE_BOMB_H
#define DISABLE_BOMB_H

/**
 * @file disable_bomb.h
 * @brief Disable Bomb (MP only, host only): nobody can plant the bomb in Search and
 *        Destroy and Demolition.
 *
 * Defusing a planted bomb still works, and so does picking up the bomb in Search and
 * Destroy (Demolition has none to carry). Demolition defuses with the plant trigger, so
 * a bomb site is only left usable while it has the game's defuse hint.
 */

#include <stdbool.h>

#include "defines.h"

t5nhd(void, Player_UpdateCursorHints, (void* ent));

/** Installs the hook. Returns the negative hook error. */
int disable_bomb_init();

/** Whether the hook is installed, the host menu hides the option otherwise. */
bool disable_bomb_available();

#endif /* DISABLE_BOMB_H */
