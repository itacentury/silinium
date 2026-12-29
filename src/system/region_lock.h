#ifndef REGION_LOCK_H
#define REGION_LOCK_H

/**
 * @file region_lock.h
 * @brief Region lock removal (ZM only, always on): the German version (BLES01033) uses
 *        the same protocol version as all others, so they find and join each other.
 *
 * At boot the game looks its title ID up in a table. BLES01033 is the only entry with a
 * flag that changes the protocol version from 0x440 to 0xC40. The session search, the
 * hosted session and the join checks all compare that version, which keeps the German
 * version to itself. MP has the flag in its table too, but doesn't read it.
 *
 * A German console without this patch stays on 0xC40, so a patched one no longer finds
 * it. The other versions never run the patched instruction.
 */

/**
 * Patches the value the game sets for BLES01033. Has to run before the game's main, which
 * sets the version. A patch site that holds something unexpected is logged and skipped.
 *
 * @return the negative write error, else 0
 */
int region_lock_remove();

#endif /* REGION_LOCK_H */
