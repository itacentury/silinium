#ifndef WEAPON_DEFS_H
#define WEAPON_DEFS_H

/**
 * @file weapon_defs.h
 * @brief Checked access to the game's weapon table (MP only).
 */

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

#endif /* WEAPON_DEFS_H */
