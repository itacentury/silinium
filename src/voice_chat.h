#ifndef VOICE_CHAT_H
#define VOICE_CHAT_H

/*
    Disable Voice Chat (MP only): sets the flag the game sets for a PSN account with chat
    restriction, so incoming voice no longer reaches libvoice and the microphone is no
    longer read. Only the own console: no one is heard and no one hears the player.
    Turning it off restores the value from before.
*/

// Applies hostMenu.disableVoiceChat. Main thread, every frame: the game clears the flag
// on its own (StartServer, voice init).
void voice_chat_update();

#endif /* VOICE_CHAT_H */
