#ifndef REGION_LOCK_H
#define REGION_LOCK_H

#include <stdbool.h>

/**
 * @file region_lock.h
 * @brief Switches the region lock of the German version (ZM only).
 *
 * At boot the game looks its title ID up in a table. BLES01033 (German) is the only entry
 * with a flag that changes the protocol version from 0x440 to 0xC40. The session search,
 * the hosted session and the join checks all compare that version, which keeps the German
 * version to itself. MP has the flag in its table too, but doesn't read it.
 *
 * The game's own value stays at the start, so the German Region Lock option of the host
 * menu starts on in the German version and off in all others. It switches any version to
 * 0xC40 and back at runtime.
 */

/**
 * Switches to the protocol version of the German version (locked) or to the one of
 * all others. ZM only, once the game's main has set the version, and only without an
 * active party: the join checks, the connect at the match start and the session refresh
 * (0x603148) use the live value, so a switch in a lobby locks its players out.
 */
void region_lock_set(bool locked);
/** Whether the game uses the protocol version of the German version now. */
bool region_lock_active();

#endif /* REGION_LOCK_H */
