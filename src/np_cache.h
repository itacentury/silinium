#ifndef NP_CACHE_H
#define NP_CACHE_H

/*
    Friend presence cache (MP only): the friends menu asks sceNpBasic for every friend's
    presence on every feeder query and sort comparison, on the main thread, which also
    starts the listen server's frame. Answering repeated queries from a short-lived cache
    keeps the host (and with it every client) from stalling while the menu is open.
*/

#include <np.h>
#include <stdint.h>

#include "defines.h"

t5nhd(int, Np_GetFriendPresenceByNpId,
      (const SceNpId* npId, SceNpBasicPresenceDetails* presence, uint32_t options));

// Installs the import hook once the game has loaded the NP library. Called every frame on
// the main thread.
void np_cache_update();

#endif /* NP_CACHE_H */
