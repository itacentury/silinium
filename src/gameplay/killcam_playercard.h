#ifndef KILLCAM_PLAYERCARD_H
#define KILLCAM_PLAYERCARD_H

/**
 * @file killcam_playercard.h
 * @brief Shows the killer's own playercard in the killcam (MP only, always on).
 *
 * The killcam HUD hides the card on the console of the killer, unless the dvar
 * killcam_final is 1 (KILLCAM_OTHERPLAYER in ui_mp/hud_popups.menu of the PC rawfiles).
 * No stock script or menu there sets it. Dvar found by itacentury.
 */

/**
 * Sets the dvar on this console if it isn't set. Every frame, from Menu_PaintAll_Hook:
 * setting a dvar crashes on the module's own threads.
 */
void killcam_playercard_update();

#endif /* KILLCAM_PLAYERCARD_H */
