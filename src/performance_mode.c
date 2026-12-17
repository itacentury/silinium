#include "performance_mode.h"

#include <ppu_intrinsics.h>
#include <stdio.h>

#include "host_menu.h"
#include "host_menu_ui.h"
#include "t5.h"

typedef struct PerformanceDvar {
    const char* name;
    int value;
} PerformanceDvar;

// The values are a starting point, to be tuned with the profiler. Every dvar listed is
// registered by the MP EBOOT (bo1-re data/mp/dvars.csv, defaults in the comments).
static const PerformanceDvar performanceDvars[] = {
    // Both default to 1 in retail. Each "dangerous" rigid body (likely grenades) takes a
    // global spin lock to queue a debug line (0x53F1A8, 0x53F690) that 0xF9330 drops
    // unless a debug buffer exists (0xD24DE4, static, unverified).
    {"phys_debugDangerousRigidBodies", 0},
    {"phys_debugExpensivePushout", 0},
    // Dynamic lights of explosions and muzzle flashes, default 4.
    {"r_dlightLimit", 1},
    // Dynamic entities one explosion pushes, default 20.
    {"dynEnt_explodeMaxEnts", 6},
    // The rest default to on: ragdolls, decals on entities and static models, shell
    // casings, depth of field, blur, heat and explosion distortion, water simulation,
    // environment map specular lighting (the gain of the last one on PS3 is unverified).
    // Without ragdolls the per-frame ragdoll update (0x553200) returns early and the CG
    // entity code (0x111C50) no longer treats corpses as ragdolls (entity types 12-14,
    // likely the corpse types, unverified): bodies only play their death animation.
    {"ragdoll_enable", 0},
    {"fx_marks_ents", 0},
    {"fx_marks_smodels", 0},
    {"cg_brass", 0},
    {"r_dof_enable", 0},
    {"r_blur_allowed", 0},
    {"r_distortion", 0},
    {"r_watersim_enabled", 0},
    {"r_envMapSpecular", 0},
    // Default 16. The renderer rebuilds its sampler states once the dvar is modified
    // (0x7906C8 via 0x72D568), so the change applies during a match.
    {"r_texFilterAnisoMax", 4},
    // Friendly overhead names: at most one visibility trace per frame (0xF5440, a hidden
    // dev dvar, default 0), and their head tag updated every 10 instead of every 1
    // (0xF3B38, likely ms like the aim_target_aim_tag_*_update_interval dvars,
    // unverified).
    {"cg_oneFriendlyHeadTracePerFrame", 1},
    {"cg_overheadNamesTagUpdateInterval", 10},
    // Default 30: the client sends a packet only once 1000 / cl_maxpackets ms have passed
    // (0x1B7C88), so at 60 fps only every second frame's input. A loopback or local
    // netchan skips that check, so it changes nothing for the host's own client.
    {"cl_maxpackets", 100},
    // Only matters while hosting. 0x3F3158 caps each client's rate (default 20000) with
    // it and holds the next snapshot back while the bytes sent in the last second exceed
    // it. The default 5000 allows ~450 bytes per snapshot at 10 snapshots/s, which big
    // fights exceed. Whether online play keeps the default 5000 is unverified.
    {"sv_maxRate", 25000},
};

#define PERFORMANCE_DVAR_COUNT (sizeof(performanceDvars) / sizeof(*performanceDvars))

// The dvars and their values from before the mode was turned on, valid while saved is
// set. A dvar this build doesn't register, or with another type, stays 0 and is skipped.
static dvar_s* savedDvars[PERFORMANCE_DVAR_COUNT];
static DvarValue savedValues[PERFORMANCE_DVAR_COUNT];
static bool saved;
static bool wasInGame;

static void save_values() {
    for (int i = 0; i < PERFORMANCE_DVAR_COUNT; i++) {
        dvar_s* dvar = Dvar_FindVar(performanceDvars[i].name);
        if (dvar && dvar->type != DVAR_TYPE_BOOL && dvar->type != DVAR_TYPE_INT) {
            printf(T5WARNING "Performance Mode: %s is not a bool or int dvar, skipped.",
                   dvar->name);
            dvar = 0;
        }
        savedDvars[i] = dvar;
        if (dvar) {
            savedValues[i] = dvar->current;
        }
    }
    saved = true;
}

// Writes only current, so the mode never reaches the player's config: Dvar_SetVariant
// would also write latched, which the config stores for archive dvars (0x3A7918 via
// 0x4C4840), and mark the config to be written (0x4C8788). This skips the domain
// clamp, so the table values must be in range.
static void set_value(dvar_s* dvar, int value) {
    if (dvar->type == DVAR_TYPE_BOOL) {
        dvar->current.enabled = value != 0;
    } else {
        dvar->current.integer = value;
    }
    dvar->modified = true;
}

static bool has_value(const dvar_s* dvar, int value) {
    if (dvar->type == DVAR_TYPE_BOOL) {
        return dvar->current.enabled == (value != 0);
    }
    return dvar->current.integer == value;
}

// Only writes values that differ, so modified is set only on a real change.
static void apply() {
    if (!saved) {
        save_values();
    }
    for (int i = 0; i < PERFORMANCE_DVAR_COUNT; i++) {
        dvar_s* dvar = savedDvars[i];
        if (dvar && !has_value(dvar, performanceDvars[i].value)) {
            set_value(dvar, performanceDvars[i].value);
        }
    }
}

static void restore() {
    if (!saved) {
        return;
    }
    for (int i = 0; i < PERFORMANCE_DVAR_COUNT; i++) {
        dvar_s* dvar = savedDvars[i];
        if (!dvar) {
            continue;
        }
        set_value(dvar, dvar->type == DVAR_TYPE_BOOL ? savedValues[i].enabled
                                                     : savedValues[i].integer);
    }
    saved = false;
}

void performance_mode_update(bool inGame) {
    bool matchStarted = inGame && !wasInGame;
    wasInGame = inGame;
    // Cheat dvars (flag 0x80: dynEnt_explodeMaxEnts, cg_overheadNamesTagUpdateInterval)
    // are reset to their default by 0x4C9120. G_InitGame calls it (0x2EF628, likely also
    // on round restarts, unverified) and so does the client when the systeminfo has
    // sv_cheats 0 (0x1D86F0), possibly while cl_ingame stays set. So the values are
    // kept every frame.
    if (!hostMenu.performanceModePending && hostMenu.performanceMode && inGame && saved) {
        apply();
        return;
    }
    if (!hostMenu.performanceModePending && !(matchStarted && hostMenu.performanceMode)) {
        return;
    }
    // Reads the performanceMode the menu thread wrote before it set the flag.
    __lwsync();
    hostMenu.performanceModePending = false;
    if (hostMenu.performanceMode) {
        apply();
    } else {
        restore();
    }
}
