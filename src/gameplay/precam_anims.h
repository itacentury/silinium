#ifndef PRECAM_ANIMS_H
#define PRECAM_ANIMS_H

/**
 * @file precam_anims.h
 * @brief Precam Animations (MP only): shows the weapon animations live as the killcam
 *        shows them ("glide", "over the shoulder").
 *
 * The killcam only sees the weapon state of the server's snapshots, so animations that
 * start and end within a server frame are skipped. cg_nopredict shows the same live, but
 * takes the whole player from the snapshots, which feels like input lag. Here only the
 * viewmodel animation does, everything else stays predicted.
 *
 * The animation trails the input by the ping plus up to one server frame. The view weapon
 * code (0x194780) still reads the predicted playerState. During a weapon switch the old
 * model may therefore briefly get the new weapon's position (this effect is unverified).
 *
 * Client side, only the console running the plugin sees it.
 */

#include <stdbool.h>

#include "defines.h"

t5nhd(void, CG_RunViewmodelAnims, (int localClientNum, int forceRestart));

/** Installs the hook. Returns the negative hook error. */
int precam_anims_init();

/** Whether the hook is installed, the host menu hides the option otherwise. */
bool precam_anims_available();

#endif /* PRECAM_ANIMS_H */
