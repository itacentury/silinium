#include "party/local_name.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "host_menu/host_menu.h"

#define LOCAL_USER_COUNT 4
#define LOCAL_USER(controller) (T5_LocalUsers + (controller) * T5_LocalUserSize)
#define LOCAL_USER_SIGNED_IN(controller) (*(int*)LOCAL_USER(controller) > 0)
#define LOCAL_USER_NAME(controller) \
    ((char*)(LOCAL_USER(controller) + T5_LocalUserNameOffset))
#define LOCAL_USER_NP_ID(controller) \
    ((char*)(T5_LocalUserNpIds + (controller) * T5_LocalUserNpIdSize))

/** By controller, empty while the user has the game's name. */
static char originalNames[LOCAL_USER_COUNT][T5_LocalUserNameSize];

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
    for (int i = 0; i < T5_PartyMaxMembers; i++) {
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
 * that host's name and stays.
 */
static void update_host_name(const char* oldName, const char* name) {
    const char* hostName = Dvar_GetString("party_hostname");
    if (hostName && (Dvar_GetBool("sv_running") || strcmp(hostName, oldName) == 0)) {
        Dvar_SetStringByName("party_hostname", name);
    }
}

/** Every signed in player gets the name, or without one their original name back. */
static void rename_local_users(const char* newName) {
    bool lobbyChanged = false;
    bool gameChanged = false;
    bool guest = false;  // everyone after the first player
    for (int i = 0; i < LOCAL_USER_COUNT; i++) {
        if (!LOCAL_USER_SIGNED_IN(i)) {
            continue;
        }
        char oldName[T5_LocalUserNameSize];
        snprintf(oldName, sizeof(oldName), "%s", LOCAL_USER_NAME(i));
        char name[T5_LocalUserNameSize];
        if (!newName) {
            snprintf(name, sizeof(name), "%s", originalNames[i]);
        } else if (guest) {
            snprintf(name, sizeof(name), "%s %i", newName, i + 1);  // like the game
        } else {
            snprintf(name, sizeof(name), "%s", newName);
        }
        if (*name) {
            if (newName && !originalNames[i][0]) {
                strcpy(originalNames[i], oldName);
            }
            set_local_user_name(i, name, guest);
            if (!guest) {
                update_host_name(oldName, name);
            }
            lobbyChanged |=
                rename_local_party_member(T5_LobbyParty, oldName, name, guest);
            gameChanged |= rename_local_party_member(T5_GameParty, oldName, name, guest);
        }
        guest = true;
    }
    if (lobbyChanged) {
        host_menu_send_private_party_state(T5_LobbyParty);
    }
    if (gameChanged) {
        host_menu_send_private_party_state(T5_GameParty);
    }

    // The userinfo takes the name from the sign-in info; the flag makes the clients send
    // it again, the server then updates the name for everyone. The |= is not atomic: it
    // is only safe because the keyboard callback and Menu_PaintAll presumably run on the
    // same thread as the client frame (0x1CDE70) and the clearing after it (unverified).
    if (Dvar_GetBool("cl_ingame")) {
        *(int*)T5_DvarModifiedFlags |= DVAR_USERINFO;
    }
}

void local_name_change(const char* name) { rename_local_users(name); }

void local_name_reset() {
    rename_local_users(NULL);
    memset(originalNames, 0, sizeof(originalNames));
}
