#ifndef THEATER_RECORDING_H
#define THEATER_RECORDING_H

/*
    Disable Theater Recording (MP only): clears demo_enabled while the option is on, so
    a match the player hosts is not recorded for Theater. The host records server-side:
    0x6DEE78 checks the dvar in online games when the match starts (G_InitGame) and for
    every snapshot it sends (0x3F7508 -> 0x6FEFD8), so off saves work on the server.
    Turning it off restores the value from before. Not written to the config.
*/

#include <stdbool.h>

// Applies hostMenu.disableTheaterRecording outside a match only, as changing the dvar
// during a recording is unverified: a toggle in a match applies from the next one.
// Main thread, every frame.
void theater_recording_update(bool inGame);

#endif /* THEATER_RECORDING_H */
