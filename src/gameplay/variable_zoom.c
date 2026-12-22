#include "variable_zoom.h"

#include <stdint.h>
#include <string.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "offsets.h"

#define LEVEL_CLIENTS (*(int*)T5_LevelClients)
#define PS_WEAPON(ps) (*(uint16_t*)((char*)(ps) + T5_PsWeaponOffset))
#define HELD_WEAPON(ps, i) \
    ((char*)(ps) + T5_PsHeldWeaponsOffset + (i) * T5_HeldWeaponSize)
#define HELD_WEAPON_INDEX(ps, i) (*(int*)(HELD_WEAPON(ps, i) + T5_HeldWeaponIndexOffset))
#define HELD_WEAPON_ZOOM(ps, i) ((int*)(HELD_WEAPON(ps, i) + T5_HeldWeaponZoomOffset))
#define WEAPON_VARIANT_DEF(i) (((void* const*)T5_BgWeaponDefs)[i])

typedef struct SavedZoom {
    int weaponIndex;         ///< 0 (no weapon) marks a free entry
    const void* variantDef;  ///< the weapon the index meant when the level was saved
    int level;
} SavedZoom;

typedef struct ClientZoom {
    uint64_t xuid;
    int next;  ///< entry overwritten when all are used
    SavedZoom weapons[VARIABLE_ZOOM_MAX_WEAPONS];
} ClientZoom;

/** Written and cleared only by the hooks, never while clients think. */
static ClientZoom clientZooms[HOST_MENU_MAX_CLIENTS];

/**
 * The client number if ps is a server client's playerState, -1 for the cgame's
 * predicted one, which runs through PM_UpdateVariableZoom as well.
 */
static int server_client_num(const void* ps) {
    int clients = LEVEL_CLIENTS;
    if (!clients) {
        return -1;
    }

    int offset = (int)ps - clients;
    if (offset < 0 || offset >= HOST_MENU_MAX_CLIENTS * T5_GClientSize ||
        offset % T5_GClientSize) {
        return -1;
    }
    return offset / T5_GClientSize;
}

static int* held_weapon_zoom(void* ps, int weaponIndex) {
    if (!weaponIndex) {
        return NULL;
    }

    for (int i = 0; i < T5_HeldWeaponCount; i++) {
        if (HELD_WEAPON_INDEX(ps, i) == weaponIndex) {
            return HELD_WEAPON_ZOOM(ps, i);
        }
    }
    return NULL;
}

/**
 * The saved levels of the client, cleared when another player took the slot. Relies on
 * the session table being indexed by the server's client number (unverified, only used
 * client-side elsewhere). An inactive entry still holds the previous occupant's xuid.
 */
static ClientZoom* client_zoom(int clientNum) {
    ClientZoom* client = &clientZooms[clientNum];
    uint64_t xuid = SESSION_CLIENT_ACTIVE(clientNum) ? SESSION_CLIENT_XUID(clientNum) : 0;
    if (client->xuid != xuid) {
        memset(client, 0, sizeof(*client));
        client->xuid = xuid;
    }
    return client;
}

static SavedZoom* find_saved_zoom(ClientZoom* client, int weaponIndex) {
    if (!weaponIndex) {
        return NULL;
    }

    for (int i = 0; i < VARIABLE_ZOOM_MAX_WEAPONS; i++) {
        if (client->weapons[i].weaponIndex == weaponIndex) {
            return &client->weapons[i];
        }
    }
    return NULL;
}

static void save_zoom(ClientZoom* client, int weaponIndex, int level) {
    SavedZoom* saved = find_saved_zoom(client, weaponIndex);
    if (!saved) {
        saved = &client->weapons[client->next];
        client->next = (client->next + 1) % VARIABLE_ZOOM_MAX_WEAPONS;
        saved->weaponIndex = weaponIndex;
    }
    saved->variantDef = WEAPON_VARIANT_DEF(weaponIndex);
    saved->level = level;
}

/** Only records a level the player picked, never the reset of a spawn. */
void PM_UpdateVariableZoom_Hook(void* pm) {
    void* ps = *(void**)pm;
    int weaponIndex = PS_WEAPON(ps);
    int* zoom = held_weapon_zoom(ps, weaponIndex);
    int before = zoom ? *zoom : 0;

    PM_UpdateVariableZoom_Trampoline(pm);

    if (!zoom || *zoom == before) {
        return;
    }
    int clientNum = server_client_num(ps);
    if (clientNum < 0) {
        return;
    }
    save_zoom(client_zoom(clientNum), weaponIndex, *zoom);
}

/**
 * Puts the saved level back into the slot the spawn's giveWeapon or an item pickup
 * (0x2E6F58, 0x2E9680) just created. A picked up weapon gets the picker's own level,
 * not the one of the player who dropped it.
 */
int G_GivePlayerWeapon_Hook(void* ps, int weaponIndex, char altModelIndex, int a4) {
    int result = G_GivePlayerWeapon_Trampoline(ps, weaponIndex, altModelIndex, a4);

    int clientNum = server_client_num(ps);
    if (clientNum < 0) {
        return result;
    }
    SavedZoom* saved = find_saved_zoom(client_zoom(clientNum), weaponIndex);
    int* zoom = held_weapon_zoom(ps, weaponIndex);
    if (saved && zoom && saved->variantDef == WEAPON_VARIANT_DEF(weaponIndex)) {
        *zoom = saved->level;
    }
    return result;
}

/**
 * A new map registers its weapons in another order, so the saved indices only hold
 * within one map. A map_restart (restart != 0, unverified) keeps the map and
 * (unverified) its weapon indices. Should it reorder them, the restore's variant def
 * check drops the levels instead of writing them into another weapon.
 */
void G_InitGame_Hook(int levelTime, int randomSeed, int restart, int registerDvars,
                     int loadGame) {
    if (!restart) {
        memset(clientZooms, 0, sizeof(clientZooms));
    }
    G_InitGame_Trampoline(levelTime, randomSeed, restart, registerDvars, loadGame);
}

int variable_zoom_init() {
    t5nmhi(PM_UpdateVariableZoom);
    t5nmhi(G_GivePlayerWeapon);
    t5nmhi(G_InitGame);

    // G_InitGame goes first: it is the only thing that clears the levels, so after a
    // partial failure nothing is saved or restored without it.
    int res;
    if ((res = cs_hook_install(G_InitGame, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(PM_UpdateVariableZoom, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(G_GivePlayerWeapon, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return 0;
}
