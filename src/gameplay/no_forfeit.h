#ifndef NO_FORFEIT_H
#define NO_FORFEIT_H

/**
 * @file no_forfeit.h
 * @brief Keeps a match running when all opponents have left (MP only, host only).
 *
 * The stock scripts end ranked and wager matches 20 seconds after the last opponent left.
 * default_onForfeit (_globallogic_defaults.gsc) sends the level notify "forfeit in
 * progress", announces the countdown and ends the match, unless the level notify "abort
 * forfeit" stops it. That notify is sent here, so the scripts and their checksum stay
 * unmodified. Script behavior taken from the PC version, unverified on PS3.
 *
 * With limited lives and no teams (One in the Chamber) updateGameEvents would then end
 * the match because only one player is alive, so level.maxPlayerCount is reset as well.
 */

#include "defines.h"

t5nhd(void, GScr_announcement, ());

/**
 * Installs the hook that hides the countdown. Returns the negative hook error, forfeits
 * are then still stopped but the countdown shows.
 */
int no_forfeit_init();

/** Called once per server script load, the string id is freed with the match. */
void no_forfeit_on_server_scripts_loaded();

/** Called for every notify of the server scripts, before the game handles it. */
void no_forfeit_on_notify(unsigned int notifyListOwnerId, unsigned int stringValue);

/** Called in the server frame while no script is running, stops a started forfeit. */
void no_forfeit_server_frame();

#endif /* NO_FORFEIT_H */
