#include "performance_mode.h"

#include <stdio.h>

#include "host_menu.h"
#include "host_menu_ui.h"

#define PERFORMANCE_MODE_VALUE_MAX 32

typedef struct PerformanceDvar {
    const char* name;
    const char* value;
} PerformanceDvar;

// The values are a starting point, to be tuned with the profiler. Every dvar listed is
// registered by the MP EBOOT (bo1-re data/mp/dvars.csv, defaults in the comments).
static const PerformanceDvar performanceDvars[] = {
    // Both default to 1 in retail. Each "dangerous" rigid body (likely grenades) takes a
    // global spin lock to queue a debug line (0x53F1A8, 0x53F690) that 0xF9330 drops
    // unless a debug buffer exists (0xD24DE4, static, unverified).
    {"phys_debugDangerousRigidBodies", "0"},
    {"phys_debugExpensivePushout", "0"},
    // Dynamic lights of explosions and muzzle flashes, default 4.
    {"r_dlightLimit", "1"},
    {"ragdoll_max_simulating", "6"},  // default 16
    // Dynamic entities one explosion pushes, default 20.
    {"dynEnt_explodeMaxEnts", "6"},
    // The rest default to on: decals on entities and static models, shell casings,
    // depth of field, blur, heat and explosion distortion, water simulation.
    {"fx_marks_ents", "0"},
    {"fx_marks_smodels", "0"},
    {"cg_brass", "0"},
    {"r_dof_enable", "0"},
    {"r_blur_allowed", "0"},
    {"r_distortion", "0"},
    {"r_watersim_enabled", "0"},
};

#define PERFORMANCE_DVAR_COUNT (sizeof(performanceDvars) / sizeof(*performanceDvars))

// The values from before the mode was turned on, valid while saved is set.
static char savedValues[PERFORMANCE_DVAR_COUNT][PERFORMANCE_MODE_VALUE_MAX];
static bool savedFound[PERFORMANCE_DVAR_COUNT];
static bool saved;
static bool wasInGame;

static void save_values() {
    for (int i = 0; i < PERFORMANCE_DVAR_COUNT; i++) {
        const char* value = Dvar_GetString(performanceDvars[i].name);
        savedFound[i] = value != 0;
        snprintf(savedValues[i], sizeof(savedValues[i]), "%s", value ? value : "");
    }
    saved = true;
}

static void apply() {
    if (!saved) {
        save_values();
    }
    for (int i = 0; i < PERFORMANCE_DVAR_COUNT; i++) {
        // A dvar this build doesn't register would only be created, unused.
        if (savedFound[i]) {
            Dvar_SetStringByName(performanceDvars[i].name, performanceDvars[i].value);
        }
    }
}

static void restore() {
    if (!saved) {
        return;
    }
    for (int i = 0; i < PERFORMANCE_DVAR_COUNT; i++) {
        if (savedFound[i]) {
            Dvar_SetStringByName(performanceDvars[i].name, savedValues[i]);
        }
    }
    saved = false;
}

void performance_mode_update(bool inGame) {
    bool matchStarted = inGame && !wasInGame;
    wasInGame = inGame;
    if (!hostMenu.performanceModePending && !(matchStarted && hostMenu.performanceMode)) {
        return;
    }
    hostMenu.performanceModePending = false;
    if (hostMenu.performanceMode) {
        apply();
    } else {
        restore();
    }
}
