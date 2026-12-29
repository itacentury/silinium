#include "sniper_wallbang.h"

#include <string.h>

#include "cshook.h"
#include "gameplay/players.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"
#include "t5.h"
#include "utils.h"
#include "weapon_defs.h"

/**
 * So far above any wall's thickness that 1 - thickness / depth rounds to exactly 1. The
 * game truncates the damage, so anything below 1 would cost at least one point.
 */
#define WALLBANG_DEPTH 1e15f
/** The game's fixed depth for surfaces with the surface flag 0x4. */
#define FLAGGED_SURFACE_DEPTH 100.0f
/**
 * The game stops a bullet after 5 surfaces. More than a shot should meet within its
 * range, but still bounded: overlapping entities might keep a bullet from advancing
 * (unverified), and every impact can take up entity slots.
 */
#define WALLBANG_MAX_SURFACES 100

#define WEAPON_PARMS_VARIANT(parms) \
    (*(int*)((char*)(parms) + T5_WeaponParmsVariantDefOffset))

/**
 * Set while the server fires a boosted bullet. The client reads it on another thread
 * through the depth hook, an overlap only affects the effects it draws.
 */
static volatile bool wallbangActive;

/**
 * Read by the patched game code instead of its constant, which replaces the depth our
 * hook returned.
 */
static volatile float flaggedSurfaceDepth = FLAGGED_SURFACE_DEPTH;

/** penetrationCount before a boosted bullet raised it, -1 if nothing is pending. */
static int savedSurfaces = -1;

static bool should_wallbang(void* attacker, void* weaponParms) {
    if (!hostMenu.sniperWallbang || !attacker) {
        return false;
    }
    int gclient = ENT_CLIENT(attacker);
    const char* weapon = WEAPON_VARIANT_NAME(WEAPON_PARMS_VARIANT(weaponParms));
    if (!gclient || !weapon || !players_is_sniper_weapon(weapon)) {
        return false;
    }
    int team = GCLIENT_TEAM(gclient);
    // Modes without teams, the team value they use is unverified.
    if (!strcmp(Dvar_GetString("g_gametype"), "dm") ||
        (team != T5_TeamAxis && team != T5_TeamAllies)) {
        return true;
    }
    int host = players_host_gclient();
    return host && GCLIENT_TEAM(host) == team;
}

static void set_wallbang(bool active) {
    if (active == wallbangActive) {
        return;
    }
    wallbangActive = active;
    flaggedSurfaceDepth = active ? WALLBANG_DEPTH : FLAGGED_SURFACE_DEPTH;
    dvar_s* surfaces = Dvar_FindVar("penetrationCount");
    if (!surfaces) {
        return;
    }
    if (active) {
        savedSurfaces = surfaces->current.integer;
        // Written directly, Dvar_SetInt would reject a value above the dvar's maximum.
        surfaces->current.integer = WALLBANG_MAX_SURFACES;
    } else if (savedSurfaces >= 0) {
        surfaces->current.integer = savedSurfaces;
        savedSurfaces = -1;
    }
}

void sniper_wallbang_reset() { set_wallbang(false); }

void Bullet_FirePenetrate_Hook(void* attacker, float spread, void* weaponParms,
                               void* weaponEnt, int gameTime) {
    // A damage callback may fire another shot (magicBullet) while this one is running. A
    // script error in the callback doesn't skip the restore, the VM catches it per call.
    bool outerActive = wallbangActive;
    set_wallbang(should_wallbang(attacker, weaponParms));
    Bullet_FirePenetrate_Trampoline(attacker, spread, weaponParms, weaponEnt, gameTime);
    set_wallbang(outerActive);
}

float BG_GetPenetrationDepth_Hook(void* weaponDef, int surfaceType) {
    if (wallbangActive) {
        return WALLBANG_DEPTH;
    }
    return BG_GetPenetrationDepth_Trampoline(weaponDef, surfaceType);
}

/**
 * Points the two loads of the fixed depth (front and back side of a wall) at
 * flaggedSurfaceDepth. A mismatch only leaves these surfaces with their normal depth.
 *
 * @return the negative write error
 */
static int patch_flagged_surface_depth() {
    uint32_t address = (uint32_t)&flaggedSurfaceDepth;
    // lfs sign-extends its offset, the rounding makes up for a negative one.
    int high = (address + 0x8000) >> 16;
    int low = address & 0xFFFF;
    const InstructionPatch patches[] = {
        {T5_FlaggedSurfaceDepthFront_Patch, 0x3D200090, 0x3D200000 | high},     // lis r9
        {T5_FlaggedSurfaceDepthFront_Patch + 4, 0xC3C98C20, 0xC3C90000 | low},  // lfs f30
        {T5_FlaggedSurfaceDepthBack_Patch, 0x3FC00090, 0x3FC00000 | high},      // lis r30
        {T5_FlaggedSurfaceDepthBack_Patch + 4, 0xC3DE8C20, 0xC3DE0000 | low},   // lfs f30
    };
    return apply_instruction_patch_set(patches, sizeof(patches) / sizeof(*patches));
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
    if ((res = patch_flagged_surface_depth()) < 0) {
        return res;
    }
    installed = true;
    return 0;
}
