#ifndef VOICE_CHAT_H
#define VOICE_CHAT_H

/*
    Disable Voice Chat (MP only): sets the flag the game sets for a PSN account with chat
    restriction, so incoming voice no longer reaches libvoice and the microphone is no
    longer read. Only the own console: no one is heard and no one hears the player.
    Turning it off restores the value from before. For measuring, hostMenu.voiceChatAb
    switches it every 30 s in a match and logs the fps per segment and state.
*/

#include <stdbool.h>

// Applies hostMenu.disableVoiceChat, or the A/B state in a match. Main thread, every
// frame: the game clears the flag on its own (StartServer, voice init).
void voice_chat_update(bool inGame);

#endif /* VOICE_CHAT_H */
