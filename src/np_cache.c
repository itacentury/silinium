#include "np_cache.h"

#include <stdio.h>
#include <string.h>
#include <sys/sys_time.h>

#include "cshook.h"
#include "host_menu.h"
#include "offsets.h"
#include "profiler.h"
#include "utils.h"

#define NP_CACHE_MAX_ENTRIES 100  // PSN friends list limit
#define NP_CACHE_TTL_US 1000000

// The game clears 0x188 bytes before each call, the SDK struct has to match.
typedef char NpCacheDetailsSizeCheck[sizeof(SceNpBasicPresenceDetails) == 0x188 ? 1 : -1];

typedef struct NpCacheEntry {
    SceNpOnlineId handle;
    system_time_t time;  // 0 = unused
    int result;
    SceNpBasicPresenceDetails presence;
} NpCacheEntry;

// Only used on the main thread.
static NpCacheEntry entries[NP_CACHE_MAX_ENTRIES];

// The entry for the id, or the one to reuse for it: a free one, else the oldest.
static NpCacheEntry* find_entry(const SceNpId* npId, bool* found) {
    NpCacheEntry* oldest = &entries[0];
    for (int i = 0; i < NP_CACHE_MAX_ENTRIES; i++) {
        NpCacheEntry* entry = &entries[i];
        // Only the id itself: callers need not zero the term and dummy padding.
        if (entry->time && strncmp(entry->handle.data, npId->handle.data,
                                   sizeof(entry->handle.data)) == 0) {
            *found = true;
            return entry;
        }
        if (entry->time < oldest->time) {
            oldest = entry;
        }
    }
    *found = false;
    return oldest;
}

int Np_GetFriendPresenceByNpId_Hook(const SceNpId* npId,
                                    SceNpBasicPresenceDetails* presence,
                                    uint32_t options) {
    if (!npId || !presence || options || !Sys_IsMainThread()) {
        return Np_GetFriendPresenceByNpId_Trampoline(npId, presence, options);
    }

    system_time_t now = sys_time_get_system_time();
    bool found;
    NpCacheEntry* entry = find_entry(npId, &found);
    if (found && now - entry->time < NP_CACHE_TTL_US) {
        memcpy(presence, &entry->presence, sizeof(*presence));
        return entry->result;
    }

    int result = Np_GetFriendPresenceByNpId_Trampoline(npId, presence, options);
    system_time_t end = sys_time_get_system_time();
    profiler_add_np_call(end - now);

    memcpy(&entry->handle, &npId->handle, sizeof(entry->handle));
    entry->time = end;
    entry->result = result;
    memcpy(&entry->presence, presence, sizeof(entry->presence));
    return result;
}

// The launcher runs before the game loads the NP library, the import slot is still 0
// then, so the hook waits until it is resolved. Installed on the main thread, which is
// also where the friends menu calls the stub; another thread calling it while the two
// stub instructions are rewritten could only collide in that one frame (unverified).
void np_cache_update() {
    static bool done;
    if (done || !resolve_import_stub(T5_Np_GetFriendPresenceByNpId)) {
        return;
    }
    // A failed install still registers the hook, a retry would not try again.
    done = true;
    t5nmhi(Np_GetFriendPresenceByNpId);
    int res = cs_hook_install(Np_GetFriendPresenceByNpId, CS_HOOK_TYPE_IMPORT);
    if (res < 0) {
        printf(T5ERROR "Friend presence cache init failed (0x%08X).", res);
    }
}
