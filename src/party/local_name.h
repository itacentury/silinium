#ifndef LOCAL_NAME_H
#define LOCAL_NAME_H

/**
 * @file local_name.h
 * @brief Change Name and Reset Name of the host menu (MP only).
 *
 * Renames the local players in the hosted parties' member lists (sent to the members
 * right away in a private match lobby) and, in game, through the userinfo. Call it on the
 * UI thread, party state is only changed there.
 */

/**
 * In split screen the further players are called "Name(2)", like in the game.
 *
 * @param name not empty
 */
void local_name_change(const char* name);
/** Undoes local_name_change, also for players who joined after it. */
void local_name_reset();

#endif /* LOCAL_NAME_H */
