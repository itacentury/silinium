#ifndef WEAPON_DEFS_H
#define WEAPON_DEFS_H

/**
 * @file weapon_defs.h
 * @brief Checked access to the game's weapon table (MP only).
 */

#include <stdbool.h>
#include <string.h>

#include "offsets.h"
#include "protection/anti_freeze.h"

/** The internal name, like "radar_mp". */
#define WEAPON_VARIANT_NAME(variant) \
    (*(const char**)((variant) + T5_WeaponVariantNameOffset))

/**
 * @return the weapon's WeaponVariantDef, 0 for an index outside the table or an empty
 * slot (whether there are any is unverified)
 */
static inline int weapon_variant(int weapon) {
    if (weapon <= 0 || weapon >= BG_GetNumWeapons()) {
        return 0;
    }
    return ((int*)T5_BgWeaponDefs)[weapon];
}

/** Whether the weapon has that internal name, false for an invalid one. */
static inline bool is_weapon_named(int weapon, const char* name) {
    int variant = weapon_variant(weapon);
    const char* weaponName = variant ? WEAPON_VARIANT_NAME(variant) : 0;
    return weaponName && strcmp(weaponName, name) == 0;
}

/**
 * @param last the previous result, which mostly still fits and saves the search
 * @return 0 if there is no such weapon
 */
static inline int find_weapon(const char* name, int last) {
    if (is_weapon_named(last, name)) {
        return last;
    }
    int count = BG_GetNumWeapons();
    for (int i = 1; i < count; i++) {
        if (is_weapon_named(i, name)) {
            return i;
        }
    }
    return 0;
}

#endif /* WEAPON_DEFS_H */
