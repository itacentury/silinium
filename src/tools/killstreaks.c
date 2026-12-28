#include "killstreaks.h"

#ifdef SILINIUM_DEBUG

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "protection/anti_freeze.h"
#include "script_fields.h"
#include "t5.h"

#define VARIANT_NAME(variant) (*(const char**)((variant) + T5_WeaponVariantNameOffset))

/** Against a broken array, more than anyone earns. */
#define EARNED_SCAN_MAX 64

/** The killstreaks whose weapon has another name (registerKillstreak in the scripts). */
static const struct {
    const char* killstreak;
    const char* weapon;
} weaponNames[] = {
    {"supply_drop_mp", "supplydrop_mp"},
    {"supply_station_mp", "supplystation_mp"},
};

/** Written by the server thread, drawn by the main thread. A torn copy lasts a frame. */
static PlayerKillstreaks killstreaks[HOST_MENU_MAX_CLIENTS];

/** An earned name without a weapon, so it isn't searched again every frame. */
typedef struct MissingWeapon {
    unsigned int name;  ///< string id, 0 if the last search found a weapon
    int weaponCount;    ///< at the search, another map has other weapons
} MissingWeapon;

static MissingWeapon missingWeapons[HOST_MENU_MAX_CLIENTS][KILLSTREAKS_EARNED_MAX];

/** Element of an array with string keys, 0 if there is none. */
static unsigned int array_field(unsigned int array, const char* key) {
    // Adds no reference per call, see draw_visuals.
    return FindVariable(SCRIPTINSTANCE_SERVER, array,
                        SL_GetString(key, 1, SCRIPTINSTANCE_SERVER));
}

static unsigned int array_element(unsigned int array, int index) {
    return FindVariable(SCRIPTINSTANCE_SERVER, array, T5_ArrayIndexBase + index);
}

/** The id of the array or object a variable holds, 0 if it holds something else. */
static unsigned int variable_object(unsigned int variable) {
    return variable && SERVER_VARIABLE_TYPE(variable) == T5_VarPointer
               ? SERVER_VARIABLE_VALUE(variable)
               : 0;
}

/** The array self.pers, 0 if there is none. */
static unsigned int pers_array(void* ent) {
    int gclient = ENT_CLIENT(ent);
    return gclient ? *(uint16_t*)(gclient + T5_GClientPersOffset) : 0;
}

static const char* killstreak_weapon_name(const char* killstreak) {
    for (size_t i = 0; i < sizeof(weaponNames) / sizeof(*weaponNames); i++) {
        if (strcmp(killstreak, weaponNames[i].killstreak) == 0) {
            return weaponNames[i].weapon;
        }
    }
    return killstreak;
}

int killstreaks_weapon_variant(int weapon) {
    if (weapon <= 0 || weapon >= BG_GetNumWeapons()) {
        return 0;
    }
    return ((int*)T5_BgWeaponDefs)[weapon];
}

static bool is_weapon(int weapon, const char* name) {
    int variant = killstreaks_weapon_variant(weapon);
    const char* weaponName = variant ? VARIANT_NAME(variant) : NULL;
    return weaponName && strcmp(weaponName, name) == 0;
}

/**
 * @param last the previous result, which mostly still fits and saves the search
 * @return 0 if there is no such weapon
 */
static int find_weapon(const char* name, int last) {
    if (is_weapon(last, name)) {
        return last;
    }
    int count = BG_GetNumWeapons();
    for (int i = 1; i < count; i++) {
        if (is_weapon(i, name)) {
            return i;
        }
    }
    return 0;
}

/** find_weapon for a string id, which skips the search for a name known to be missing. */
static int find_earned_weapon(unsigned int nameId, int last, MissingWeapon* missing) {
    int weaponCount = BG_GetNumWeapons();
    if (missing->name == nameId && missing->weaponCount == weaponCount) {
        return 0;
    }
    const char* name = SL_ConvertToString(nameId, SCRIPTINSTANCE_SERVER);
    int weapon = name ? find_weapon(killstreak_weapon_name(name), last) : 0;
    missing->name = weapon ? 0 : nameId;
    missing->weaponCount = weaponCount;
    return weapon;
}

/** self.pers["cur_kill_streak"] */
static int read_kills(unsigned int pers) {
    unsigned int field = array_field(pers, "cur_kill_streak");
    return field && SERVER_VARIABLE_TYPE(field) == T5_VarInteger
               ? (int)SERVER_VARIABLE_VALUE(field)
               : 0;
}

/** self.pers["killstreaks"], names in the order they were earned. The last is used first.
 */
static void read_earned(unsigned int pers, PlayerKillstreaks* out,
                        MissingWeapon* missing) {
    unsigned int array = variable_object(array_field(pers, "killstreaks"));
    int size = 0;
    while (array && size < EARNED_SCAN_MAX && array_element(array, size)) {
        size++;
    }

    int count = 0;
    for (int i = size - 1; i >= 0 && count < KILLSTREAKS_EARNED_MAX; i--) {
        unsigned int element = array_element(array, i);
        if (SERVER_VARIABLE_TYPE(element) != T5_VarString) {
            continue;
        }
        out->earned[count] = find_earned_weapon(SERVER_VARIABLE_VALUE(element),
                                                out->earned[count], &missing[count]);
        count++;
    }
    out->earnedCount = count;
}

void killstreaks_client_frame(void* ent) {
    int clientNum = G_ENTITY_NUM(ent);
    if (clientNum < 0 || clientNum >= HOST_MENU_MAX_CLIENTS) {
        return;
    }
    PlayerKillstreaks* player = &killstreaks[clientNum];
    // Without a display the copy is emptied, so turning one on shows nothing old.
    bool shown = hostMenu.visuals.killstreak || hostMenu.visuals.earnedKillstreaks;
    unsigned int pers = shown ? pers_array(ent) : 0;
    if (!pers) {
        player->kills = 0;
        player->earnedCount = 0;
        return;
    }
    int lastKills = player->kills;
    int lastEarnedCount = player->earnedCount;
    player->kills = read_kills(pers);
    read_earned(pers, player, missingWeapons[clientNum]);
    if (player->kills != lastKills || player->earnedCount != lastEarnedCount) {
        printf(T5INFO "Client %d: killstreak %d, %d earned, next weapon %d.", clientNum,
               player->kills, player->earnedCount,
               player->earnedCount ? player->earned[0] : 0);
    }
}

const PlayerKillstreaks* killstreaks_of(int clientNum) {
    // The copies of the last hosted match stay, but nobody hosts now.
    if (clientNum < 0 || clientNum >= HOST_MENU_MAX_CLIENTS ||
        !Dvar_GetBool("sv_running")) {
        return NULL;
    }
    return &killstreaks[clientNum];
}

#endif
