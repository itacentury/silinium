#ifndef KILLCAM_PLAYERCARD_H
#define KILLCAM_PLAYERCARD_H

/**
 * @file killcam_playercard.h
 * @brief Shows the killer's own playercard in the killcam (MP only, always on).
 *
 * The killcam HUD hides the card on the console of the killer, unless the dvar
 * killcam_final is 1 (KILLCAM_OTHERPLAYER in ui_mp/hud_popups.menu of the PC rawfiles).
 * No stock script or menu there sets it. Dvar found by itacentury.
 *
 * The host also sends the dvar to every client, so players without Silinium see their
 * card too. It stays set on their console until something there changes it.
 */

#include "defines.h"

t5nd(void, SV_GameSendServerCommand, (int clientNum, int type, const char* text));

void killcam_playercard_init();

/**
 * Sets the dvar on this console if it isn't set. Every frame, from Menu_PaintAll_Hook:
 * setting a dvar crashes on the module's own threads.
 */
void killcam_playercard_update();
/** Once per server script load, which invalidates the string ids of the last match. */
void killcam_playercard_on_server_scripts_loaded();
/**
 * For every notify of the server scripts: sends the dvar to a client that enters the
 * match.
 */
void killcam_playercard_on_server_notify(unsigned int notifyListOwnerId,
                                         unsigned int stringValue);

#endif /* KILLCAM_PLAYERCARD_H */
