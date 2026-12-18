#ifndef VARIABLE_ZOOM_H
#define VARIABLE_ZOOM_H

/*
    Variable Zoom (MP only): the host remembers each player's last zoom level per
    variable zoom weapon and restores it when the weapon is given again after a death or
    a new round. Only works on the host, for every player of the match.
*/

#include <stdbool.h>
#include <stdint.h>

#include "defines.h"

#define VARIABLE_ZOOM_MAX_CLIENTS 18
#define VARIABLE_ZOOM_MAX_WEAPONS 8

t5nhd(void, PM_UpdateVariableZoom, (void* pm));
t5nhd(int, G_GivePlayerWeapon, (void* ps, int weaponIndex, int a3, int a4));

// Installs the hooks. Returns the negative hook error.
int variable_zoom_init();
// Forgets all saved levels. Called when the match ends, while no server runs.
void variable_zoom_reset();

#endif /* VARIABLE_ZOOM_H */
