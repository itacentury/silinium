#ifndef NP_CACHE_H
#define NP_CACHE_H

/**
 * @file np_cache.h
 * @brief Friend presence cache (MP only): the friends menu asks sceNpBasic for every
 *        friend's presence on every feeder query and sort comparison, on the main
 *        thread, which also starts the listen server's frame.
 *
 * Answering repeated queries from a short-lived cache keeps the host (and with it every
 * client) from stalling while the menu is open.
 */

#include <np.h>
#include <stdint.h>

#include "defines.h"

t5nhd(int, Np_GetFriendPresenceByNpId,
      (const SceNpId* npId, SceNpBasicPresenceDetails* presence, uint32_t options));

/**
 * Installs the import hook once the game has loaded the NP library. Called every frame on
 * the main thread.
 *
 * The launcher runs before the game loads the NP library, the import slot is still 0
 * then, so the hook waits until it is resolved. Installed on the main thread, which is
 * also where the friends menu calls the stub; another thread calling it while the two
 * stub instructions are rewritten could only collide in that one frame (unverified).
 * The trampoline keeps the OPD resolved here: the game never unloads SYSUTIL_NP, its
 * only cellSysmoduleUnloadModule calls are NP_COMMERCE2 (0x677BF0) and NP_TROPHY
 * (0x692BE8) (bo1-re).
 */
void np_cache_update();

#endif /* NP_CACHE_H */
