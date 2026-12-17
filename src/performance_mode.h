#ifndef PERFORMANCE_MODE_H
#define PERFORMANCE_MODE_H

/*
    Performance Mode (MP only): lowers effect, physics and post-processing dvars for the
    player's own console and sends their input every frame, host or not. The host's
    frame also starts the listen server's frame, so a faster host helps every client.
    Turning it off restores the values from before.
    The values are never written to the config, so they end with the game.
*/

#include <stdbool.h>

// Applies a toggle of hostMenu.performanceMode, and applies the mode again when a match
// starts (map loads can reset some of the dvars). Main thread, every frame.
void performance_mode_update(bool inGame);

#endif /* PERFORMANCE_MODE_H */
