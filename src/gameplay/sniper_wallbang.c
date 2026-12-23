#include "sniper_wallbang.h"

#include <string.h>

#include "cshook.h"
#include "gameplay/players.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"
#include "t5.h"

/** Far above any wall's thickness, so a wall takes almost nothing off the damage. */
#define WALLBANG_DEPTH 100000.0f
/** The game stops a bullet after 5 surfaces. */
#define WALLBANG_MAX_SURFACES 20

#define WEAPON_PARMS_NAME(parms) \
    (**(const char***)((char*)(parms) + T5_WeaponParmsVariantDefOffset))

/**
 * Set while the server fires a boosted bullet. The client reads it on another thread
 * through the depth hook, an overlap only affects the effects it draws.
 */
static volatile bool wallbangActive;

/** penetrationCount before a boosted bullet raised it, -1 if nothing is pending. */
static int savedSurfaces = -1;

static bool should_wallbang(void* attacker, void* weaponParms) {
    if (!hostMenu.sniperWallbang || !attacker) {
        return false;
    }
    int gclient = ENT_CLIENT(attacker);
    const char* weapon = WEAPON_PARMS_NAME(weaponParms);
    if (!gclient || !weapon || !is_sniper_weapon(weapon)) {
        return false;
    }
    int team = GCLIENT_TEAM(gclient);
    // Modes without teams, the team value they use is unverified.
    if (!strcmp(current_gametype(), "dm") ||
        (team != T5_TeamAxis && team != T5_TeamAllies)) {
        return true;
    }
    int host = host_gclient();
    return host && GCLIENT_TEAM(host) == team;
}

void sniper_wallbang_reset() {
    wallbangActive = false;
    if (savedSurfaces < 0) {
        return;
    }
    dvar_s* surfaces = Dvar_FindVar("penetrationCount");
    if (surfaces) {
        surfaces->current.integer = savedSurfaces;
    }
    savedSurfaces = -1;
}

void Bullet_FirePenetrate_Hook(void* attacker, float spread, void* weaponParms,
                               void* weaponEnt, int gameTime) {
    // A GSC runtime error in a damage callback may longjmp out of the trampoline and skip
    // the reset below, so every shot first undoes what the last one left behind.
    sniper_wallbang_reset();
    if (!should_wallbang(attacker, weaponParms)) {
        Bullet_FirePenetrate_Trampoline(attacker, spread, weaponParms, weaponEnt,
                                        gameTime);
        return;
    }

    dvar_s* surfaces = Dvar_FindVar("penetrationCount");
    if (surfaces) {
        savedSurfaces = surfaces->current.integer;
        // Written directly, Dvar_SetInt would reject a value above the dvar's maximum.
        surfaces->current.integer = WALLBANG_MAX_SURFACES;
    }
    wallbangActive = true;
    Bullet_FirePenetrate_Trampoline(attacker, spread, weaponParms, weaponEnt, gameTime);
    sniper_wallbang_reset();
}

float BG_GetPenetrationDepth_Hook(void* weaponDef, int surfaceType) {
    if (wallbangActive) {
        return WALLBANG_DEPTH;
    }
    return BG_GetPenetrationDepth_Trampoline(weaponDef, surfaceType);
}

static bool installed;

bool sniper_wallbang_available() { return installed; }

int sniper_wallbang_init() {
    t5nmhi(Bullet_FirePenetrate);
    t5nmhi(BG_GetPenetrationDepth);
    int res;
    if ((res = cs_hook_install(BG_GetPenetrationDepth, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(Bullet_FirePenetrate, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    installed = true;
    return 0;
}
