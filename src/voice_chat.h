#ifndef VOICE_CHAT_H
#define VOICE_CHAT_H

/*
    Disable Voice Chat (MP only): sets the flag the game sets for a PSN account with chat
    restriction, so incoming voice no longer reaches libvoice and the microphone is no
    longer read. Only the own console: no one is heard and no one hears the player.
    Turning it off restores the value from before.
*/

#include <stdint.h>

#include "defines.h"

t5nhd(void, Voice_SetDisabled, (int disabled));

// Installs the setter hook, which keeps the flag set while the game writes it
// (StartServer during the load screen). Returns the negative hook error.
int voice_chat_init();
// Applies hostMenu.disableVoiceChat. Main thread, every frame: turns the option on and
// off, and covers the voice init, which writes the flag without the setter.
void voice_chat_update();

#endif /* VOICE_CHAT_H */
