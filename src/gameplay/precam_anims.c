#include "precam_anims.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"

#define CG_NEXT_SNAP(cg) (*(int*)((cg) + T5_CgNextSnapOffset))
#define PS_INT(ps, offset) (*(int*)((ps) + (offset)))
#define PS_AMMO_CLIPS(ps) ((void*)((ps) + T5_PsAmmoClipsOffset))

/**
 * What picks the animation, together with the ammo clips, which choose between the normal
 * and the empty one. The weapon has to come from the same snapshot as the animation, else
 * a weapon switch plays the old weapon's animation on the new model. The ADS fraction and
 * flag are left out, so aiming stays predicted.
 */
static const uint16_t animFields[] = {
    T5_PsWeapFlagsOffset,    T5_PsWeaponTimeOffset,  T5_PsOffhandWeaponOffset,
    T5_PsWeaponOffset,  // the word's other half is saved and restored with it
    T5_PsSwitchWeaponOffset, T5_PsWeaponStateOffset, T5_PsWeapAnimOffset,
    T5_PsWeapAnimLeftOffset,
};

#define ANIM_FIELD_COUNT ((int)(sizeof(animFields) / sizeof(*animFields)))

/**
 * Called by the frame draw, for the initial snapshot and, with forceRestart set, from two
 * places in the snapshot processing (once per restart). The function reads the
 * playerState from cg itself.
 */
void CG_RunViewmodelAnims_Hook(int localClientNum, int forceRestart) {
    int cg = CG_CLIENTINFO_BASE + localClientNum * T5_CgSize;
    int ps = cg + T5_CgPredictedPsOffset;
    // The function itself needs cg, so it is set here.
    int nextSnap = hostMenu.precamAnims ? CG_NEXT_SNAP(cg) : 0;
    if (!nextSnap) {
        CG_RunViewmodelAnims_Trampoline(localClientNum, forceRestart);
        return;
    }

    int snapPs = nextSnap + T5_SnapPsOffset;
    int predicted[ANIM_FIELD_COUNT];
    for (int i = 0; i < ANIM_FIELD_COUNT; i++) {
        predicted[i] = PS_INT(ps, animFields[i]);
        PS_INT(ps, animFields[i]) = PS_INT(snapPs, animFields[i]);
    }
    char predictedClips[T5_PsAmmoClipsSize];
    memcpy(predictedClips, PS_AMMO_CLIPS(ps), sizeof(predictedClips));
    memcpy(PS_AMMO_CLIPS(ps), PS_AMMO_CLIPS(snapPs), sizeof(predictedClips));

    CG_RunViewmodelAnims_Trampoline(localClientNum, forceRestart);

    // The prediction of the next frame continues from these.
    for (int i = 0; i < ANIM_FIELD_COUNT; i++) {
        PS_INT(ps, animFields[i]) = predicted[i];
    }
    memcpy(PS_AMMO_CLIPS(ps), predictedClips, sizeof(predictedClips));
}

static bool installed;

bool precam_anims_available() { return installed; }

int precam_anims_init() {
    t5nmhi(CG_RunViewmodelAnims);
    int res = cs_hook_install(CG_RunViewmodelAnims, CS_HOOK_TYPE_CTR);
    installed = res >= 0;
    return res;
}
