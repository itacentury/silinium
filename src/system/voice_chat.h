#ifndef VOICE_CHAT_H
#define VOICE_CHAT_H

/**
 * @file voice_chat.h
 * @brief Voice chat removal (MP and ZM, always on): the game's voice init no longer
 *        loads libvoice, so its memory stays in the game's budget, and every cellVoice
 *        import stub returns 0 instead of calling into it.
 *
 * The init still runs against the stubs and sets up the game's voice state as on
 * success. The flag the game sets for a PSN account with chat restriction stays set, so
 * the microphone is never read and incoming voice is dropped; the popup the menu shows
 * for that restriction is skipped.
 */

/**
 * Patches the voice init, the cellVoice stubs and the flag. Has to run before the game's
 * voice init at boot; if that already ran or any patch site holds something unexpected,
 * it logs a warning, changes nothing and returns 0.
 *
 * @return the negative write error, else 0
 */
int voice_chat_remove();

#endif /* VOICE_CHAT_H */
