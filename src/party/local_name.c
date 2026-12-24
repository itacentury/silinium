#include "party/local_name.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "host_menu/host_menu.h"
#include "t5.h"

#define LOCAL_USER_NAME(controller) \
    ((char*)(LOCAL_USER(controller) + T5_LocalUserNameOffset))
#define LOCAL_USER_NP_ID(controller) \
    ((char*)(t5o(LocalUserNpIds) + (controller) * T5_LocalUserNpIdSize))

/** The first player's, empty while they have it. The guests' names derive from it. */
static char originalName[T5_LocalUserNameSize];

/** The host index is unverified, so the slot must still hold the old name. */
static bool is_local_party_member(int party, int member, const char* name, bool guest) {
    if (!PARTY_MEMBER_USED(party, member) ||
        strcmp(PARTY_MEMBER_NAME(party, member), name) != 0) {
        return false;
    }
    return guest ? PARTY_MEMBER_ADDRESS_TYPE(party, member) == PARTY_ADDRESS_TYPE_LOCAL
                 : member == PARTY_HOST_INDEX(party);
}

/**
 * The party copies the name into the local member only when it's added; members only
 * see the new one with the next partystate (see host_menu_send_private_party_state).
 */
static bool rename_local_party_member(int party, const char* oldName, const char* name,
                                      bool guest) {
    if (!host_menu_party_is_local_host(party)) {
        return false;
    }
    for (int i = 0; i < t5o(PartyMaxMembers); i++) {
        if (is_local_party_member(party, i, oldName, guest)) {
            snprintf(PARTY_MEMBER_NAME_BUFFER(party, i), T5_PartyMemberNameSize, "%s",
                     name);
            return true;
        }
    }
    return false;
}

/** Only the first player's npid changes, a guest's isn't their own account's. */
static void set_local_user_name(int controller, const char* name, bool guest) {
    if (!guest) {
        strcpy(LOCAL_USER_NP_ID(controller), name);
    }
    snprintf(LOCAL_USER_NAME(controller), T5_LocalUserNameSize, "%s", name);
}

/**
 * The overlay bar shows party_hostname. The game only takes it from the host's member
 * slot on party events (0x20114C), not during a match. In someone else's lobby it holds
 * that host's name and stays. MP only, the dvar setter isn't located in zombies.
 */
static void update_host_name(const char* oldName, const char* name) {
    if (!isMultiplayer) {
        return;
    }
    const char* hostName = Dvar_GetString("party_hostname");
    if (hostName && (Dvar_GetBool("sv_running") || strcmp(hostName, oldName) == 0)) {
        Dvar_SetStringByName("party_hostname", name);
    }
}

/**
 * Guests get the name with the game's suffix, whether they joined before or after. In
 * zombies only the first player is renamed: what tells a guest's party slot apart isn't
 * located there.
 */
static void rename_local_users(const char* newName) {
    int lobbyParty = t5o(LobbyParty);
    int gameParty = t5o(GameParty);
    bool lobbyChanged = false;
    bool gameChanged = false;
    int localClients = isMultiplayer ? MAX_LOCAL_CLIENTS : 1;
    for (int i = 0; i < localClients; i++) {
        if (!LOCAL_USER_ACTIVE(i)) {
            continue;
        }
        bool guest = i > 0;
        char oldName[T5_LocalUserNameSize];
        snprintf(oldName, sizeof(oldName), "%s", LOCAL_USER_NAME(i));
        char name[T5_LocalUserNameSize];
        if (guest) {
            // Like the game does when a guest signs in (0x68D5E8).
            snprintf(name, sizeof(name), "%.13s(%i)", newName, i + 1);
        } else {
            snprintf(name, sizeof(name), "%s", newName);
        }
        set_local_user_name(i, name, guest);
        if (!guest) {
            update_host_name(oldName, name);
        }
        lobbyChanged |= rename_local_party_member(lobbyParty, oldName, name, guest);
        gameChanged |= rename_local_party_member(gameParty, oldName, name, guest);
    }
    if (lobbyChanged) {
        host_menu_send_private_party_state(lobbyParty);
    }
    if (gameChanged) {
        host_menu_send_private_party_state(gameParty);
    }

    // The userinfo takes the name from the sign-in info; the flag makes the clients send
    // it again, the server then updates the name for everyone. The |= is not atomic: it
    // is only safe because the keyboard callback and Menu_PaintAll presumably run on the
    // same thread as the client frame (0x1CDE70) and the clearing after it (unverified).
    if (Dvar_GetBool("cl_ingame")) {
        *(int*)t5o(DvarModifiedFlags) |= DVAR_USERINFO;
    }
}

void local_name_change(const char* name) {
    if (!*originalName) {
        strcpy(originalName, LOCAL_USER_NAME(0));
    }
    rename_local_users(name);
}

void local_name_reset() {
    if (!*originalName) {
        return;
    }
    rename_local_users(originalName);
    *originalName = '\0';
}
