#include "player_stats.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "utils.h"

/** The Combat Training stats in its lobbies, else the normal ones. */
static uint8_t* active_stats_buffer(int controller) {
    return LiveStats_GetStatsBuffer(controller, STATS_KIND_ACTIVE, 0);
}

/**
 * The controller whose sign-in and download count for this one. A guest never downloads
 * stats and only keeps the sign-in state from when they joined, so it is the first
 * player's for them.
 */
static int stats_owner(int controller) {
    return LOCAL_USER_GUEST(controller) ? 0 : controller;
}

/**
 * Before the download the buffer is empty, and the download would overwrite a change.
 * Checks what the game does before an upload, which also rules out stats it couldn't
 * create or validate.
 */
static bool stats_loaded(int owner, int kind) {
    const uint8_t* stats = LiveStats_GetStatsBuffer(owner, kind, 0);
    return stats[T5_StatsPresentOffset] && stats[T5_StatsCrcValidOffset] &&
           stats[T5_StatsDdlValidOffset];
}

void player_stats_mark_changed(int controller, uint8_t* stats) {
    if (LOCAL_USER_GUEST(controller)) {
        return;
    }
    stats[T5_StatsDirtyOffset] |= T5_StatsDirtyFlag;
}

/** Waiting doesn't help without a sign-in, so it gets a text of its own. */
static const char* not_loaded_text(int owner) {
    return LOCAL_USER_PSN(owner) ? "Stats are not loaded yet" : "Sign in to PSN first";
}

const char* player_stats_change_error(int kind) {
    for (int i = 0; i < MAX_LOCAL_CLIENTS; i++) {
        if (!LOCAL_USER_ACTIVE(i)) {
            continue;
        }
        int owner = stats_owner(i);
        if (!LOCAL_USER_PSN(owner) || !stats_loaded(owner, kind)) {
            return not_loaded_text(owner);
        }
    }
    return NULL;
}

const char* player_stats_read_error(int kind) {
    return stats_loaded(0, kind) ? NULL : not_loaded_text(0);
}

const char* player_stats_write_recovery() {
    const char* error = player_stats_change_error(STATS_KIND_ACTIVE);
    if (error) {
        return error;
    }
    for (int i = 0; i < MAX_LOCAL_CLIENTS; i++) {
        if (!LOCAL_USER_ACTIVE(i)) {
            continue;
        }
        uint8_t* stats = active_stats_buffer(i);
        *(uint32_t*)(stats + T5_Stats_CodPointsOffset) = 0x00E1F505;  // 100000000
        *(uint32_t*)(stats + T5_Stats_RankXpOffset) = 0x7F969800;     // 9999999, level 50
        // 49, the menus show the level from it
        *(uint32_t*)(stats + T5_Stats_RankOffset) = 0x31000000;

        // Which items are perks is only in the stats table, so every item gets the pro
        // bits.
        for (int item = 0; item < T5_Stats_ItemStatsCount; item++) {
            int bit = T5_Stats_ItemStatsBit + item * T5_Stats_ItemStatsBits;
            ddl_write_bits(stats + T5_Stats_ItemStatsOffset, bit, 3, 0x7);
        }
        player_stats_mark_changed(i, stats);
    }
    return NULL;
}

const char* player_stats_write_prestige(int prestige) {
    const char* error = player_stats_change_error(STATS_KIND_ACTIVE);
    if (error) {
        return error;
    }
    for (int i = 0; i < MAX_LOCAL_CLIENTS; i++) {
        if (!LOCAL_USER_ACTIVE(i)) {
            continue;
        }
        uint8_t* stats = active_stats_buffer(i);
        stats[T5_Stats_PrestigeOffset] = prestige;
        player_stats_mark_changed(i, stats);
    }
    return NULL;
}

int player_stats_prestige() { return active_stats_buffer(0)[T5_Stats_PrestigeOffset]; }

static bool is_active_stats_buffer(const void* buffer) {
    for (int i = 0; i < MAX_LOCAL_CLIENTS; i++) {
        if (buffer == active_stats_buffer(i)) {
            return true;
        }
    }
    return false;
}

/**
 * A menu script runs "statWriteDDL ... 0" on the prestige camos and the clan tag color
 * when joining a lobby. The menus themselves never write 0 to these fields with it
 * (deselecting goes through DDL_SetInt), so with Prestige Unlocks these writes are
 * dropped.
 *
 * @return the field index (20 camos, then the clan tag color), -1 for other bits
 */
static int prestige_unlock_field(int bit) {
    if (bit == T5_Stats_ClanTagSelectedBit) {
        return 20;
    }
    for (int c = 0; c < 5; c++) {
        int custom = T5_Stats_CustomClassCamoBit + c * T5_Stats_ClassBits;
        int prestige = T5_Stats_PrestigeClassCamoBit + c * T5_Stats_ClassBits;
        if (bit == custom) {
            return c * 2;
        }
        if (bit == custom + T5_Stats_SecondaryCamoBits) {
            return c * 2 + 1;
        }
        if (bit == prestige) {
            return 10 + c * 2;
        }
        if (bit == prestige + T5_Stats_SecondaryCamoBits) {
            return 10 + c * 2 + 1;
        }
    }
    return -1;
}

int DDL_SetFromString_Hook(void* state, const char* value, void* buffer) {
    static int logged;  // fields already logged, one bit each
    if (hostMenu.prestigeUnlocks && is_active_stats_buffer(buffer) && value &&
        strcmp(value, "0") == 0) {
        int field = prestige_unlock_field(*(int*)state);
        if (field >= 0) {
            if (!(logged & (1 << field))) {
                printf(T5INFO "Prestige Unlocks: kept DDL bit 0x%X (statWriteDDL 0).",
                       *(int*)state);
            }
            logged |= 1 << field;
            return 1;
        }
    }
    return DDL_SetFromString_Trampoline(state, value, buffer);
}

int player_stats_init() {
    t5nmi(LiveStats_GetStatsBuffer);
    t5nmhi(DDL_SetFromString);
    return cs_hook_install(DDL_SetFromString, CS_HOOK_TYPE_CTR);
}
