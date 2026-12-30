#ifndef REGION_LOCK_H
#define REGION_LOCK_H

#include <stdbool.h>

/**
 * @file region_lock.h
 * @brief Region lock removal (ZM only, on after every start): the German version
 * (BLES01033) uses the same protocol version as all others, so they find and join each
 * other.
 *
 * At boot the game looks its title ID up in a table. BLES01033 is the only entry with a
 * flag that changes the protocol version from 0x440 to 0xC40. The session search, the
 * hosted session and the join checks all compare that version, which keeps the German
 * version to itself. MP has the flag in its table too, but doesn't read it.
 *
 * A German console without this patch stays on 0xC40, so a patched one no longer finds
 * it. The other versions never run the patched instruction. The German Region Lock option
 * of the host menu switches any version to 0xC40 and back at runtime.
 */

/**
 * Patches the value the game sets for BLES01033. Has to run before the game's main, which
 * sets the version. A patch site that holds something unexpected is logged and skipped.
 *
 * @return the negative write error, else 0
 */
int region_lock_remove();
/**
 * Switches to the protocol version of unpatched German consoles (locked) or to the one of
 * all others. ZM only, once the game's main has set the version, and only without an
 * active party: the join checks, the connect at the match start and the session refresh
 * (0x603148) use the live value, so a switch in a lobby locks its players out.
 */
void region_lock_set(bool locked);
/** The game uses the German version now, also when the boot patch was skipped. ZM only.
 */
bool region_lock_active();

#endif /* REGION_LOCK_H */
