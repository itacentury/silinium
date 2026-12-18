#include "np_cache.h"

#include <stdio.h>
#include <string.h>
#include <sys/sys_time.h>

#include "cshook.h"
#include "host_menu.h"
#include "offsets.h"
#include "utils.h"

#define NP_CACHE_MAX_ENTRIES 100  // PSN friends list limit
#define NP_CACHE_TTL_MS 1000

// The game clears 0x188 bytes before each call, the SDK struct has to match.
typedef char NpCacheDetailsSizeCheck[sizeof(SceNpBasicPresenceDetails) == 0x188 ? 1 : -1];

// Every caller (see T5_Np_GetFriendPresenceByNpId) reads only the first 16 bytes of
// data, the game's own presence blob, so only those are kept (from disassembly). The
// whole struct per entry would add ~40 KB of BSS: the module's segments take memory in
// 64 KB pages that the game then lacks when it loads libvoice at runtime (ENOMEM), and
// its voice code crashes on the missing port (0x56B3F8). For the same reason the time
// is kept in 32 bits.
#define NP_CACHE_DATA_SIZE 16

typedef struct NpCacheEntry {
    char handle[SCE_NET_NP_ONLINEID_MAX_LENGTH];
    uint32_t time;  // ms, 0 = unused
    int result;
    uint8_t data[NP_CACHE_DATA_SIZE];
} NpCacheEntry;

// Only used on the main thread.
static NpCacheEntry entries[NP_CACHE_MAX_ENTRIES];

// Wraps after ~49 days, which only makes one eviction pick a newer entry.
static uint32_t now_ms() { return (uint32_t)(sys_time_get_system_time() / 1000); }

// The entry for the id, or the one to reuse for it: a free one, else the oldest.
static NpCacheEntry* find_entry(const SceNpId* npId, bool* found) {
    NpCacheEntry* oldest = &entries[0];
    for (int i = 0; i < NP_CACHE_MAX_ENTRIES; i++) {
        NpCacheEntry* entry = &entries[i];
        // Only the id itself: callers need not zero the term and dummy padding.
        if (entry->time &&
            strncmp(entry->handle, npId->handle.data, sizeof(entry->handle)) == 0) {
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

    bool found;
    NpCacheEntry* entry = find_entry(npId, &found);
    if (found && now_ms() - entry->time < NP_CACHE_TTL_MS) {
        // The game clears the buffer before each call, so the rest stays as it was.
        memset(presence, 0, sizeof(*presence));
        memcpy(presence->data, entry->data, sizeof(entry->data));
        return entry->result;
    }

    int result = Np_GetFriendPresenceByNpId_Trampoline(npId, presence, options);

    memcpy(entry->handle, npId->handle.data, sizeof(entry->handle));
    entry->time = now_ms();
    entry->result = result;
    memcpy(entry->data, presence->data, sizeof(entry->data));
    return result;
}

// The launcher runs before the game loads the NP library, the import slot is still 0
// then, so the hook waits until it is resolved. Installed on the main thread, which is
// also where the friends menu calls the stub; another thread calling it while the two
// stub instructions are rewritten could only collide in that one frame (unverified).
// The trampoline keeps the OPD resolved here: the game never unloads SYSUTIL_NP, its
// only cellSysmoduleUnloadModule calls are NP_COMMERCE2 (0x677BF0) and NP_TROPHY
// (0x692BE8) (bo1-re).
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
