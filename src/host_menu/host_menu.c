#include "host_menu.h"

#include <cell/atomic.h>
#include <ppu_intrinsics.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/ppu_thread.h>
#include <sys/sys_time.h>
#include <sys/timer.h>

#include "cshook.h"
#include "gameplay/last_kill_damage.h"
#include "host_menu_ui.h"
#include "party/friend_party.h"
#include "party/np_cache.h"
#include "party/party_map.h"
#include "protection/anti_god_class.h"
#include "protection/client_command.h"
#include "t5.h"
#include "tools/performance.h"
#include "utils.h"

/**
 * Zombies and the campaign run their main menu as a level of its own, with a server:
 * "frontend" or a menu_* map, the names the game itself treats as menu maps (0x39CB78).
 */
static bool on_menu_map() {
    if (isMultiplayer) {
        return false;
    }
    const char* map = Dvar_GetString("mapname");
    return map && (strcmp(map, "frontend") == 0 || strncmp(map, "menu_", 5) == 0);
}

/** zombie_theater, zombie_cod5_*, zombietron (Dead Ops Arcade), ... */
static bool on_zombies_map() {
    const char* map = Dvar_GetString("mapname");
    return map && strncmp(map, "zombie", 6) == 0;
}

bool host_menu_in_game() { return Dvar_GetBool("cl_ingame") && !on_menu_map(); }

bool host_menu_server_running() { return Dvar_GetBool("sv_running") && !on_menu_map(); }

bool host_menu_available() {
    return isMultiplayer || !host_menu_in_game() || on_zombies_map();
}

bool host_menu_party_active(int party) { return *(int*)(party + t5o(PartyActiveOffset)); }

static bool party_is_host(int party, int clientNum) {
    return host_menu_party_active(party) &&
           *(int*)(party + t5o(PartyHostIndexOffset)) == clientNum;
}

/**
 * ClientCommand only runs on the host, so the host's server slot is the local player's.
 * The party host index is unverified, so a client only counts as host if it agrees with
 * cg.clientNum.
 */
static bool is_host(int clientNum) {
    return CG_CLIENTINFO_BASE && CG_CLIENTNUM == clientNum &&
           (party_is_host(t5o(LobbyParty), clientNum) ||
            party_is_host(t5o(GameParty), clientNum));
}

bool host_menu_party_is_local_host(int party) {
    return host_menu_party_active(party) && *(int*)(party + t5o(PartyIsHostOffset));
}

int host_menu_max_clients() {
    dvar_s* maxClients = Dvar_FindVar(isMultiplayer ? "sv_maxclients" : "com_maxclients");
    if (!maxClients) {
        return 0;
    }
    int count = maxClients->current.integer;
    if (count < 0) {
        return 0;
    }
    return count < HOST_MENU_MAX_CLIENTS ? count : HOST_MENU_MAX_CLIENTS;
}

bool host_menu_lobby_parties_both_active() {
    return host_menu_party_active(t5o(LobbyParty)) &&
           host_menu_party_active(t5o(GameParty));
}

int host_menu_lobby_view_party() {
    bool lobby = host_menu_party_active(t5o(LobbyParty));
    bool game = host_menu_party_active(t5o(GameParty));
    if (lobby && game) {
        return hostMenu.lobbyShowGameParty ? t5o(GameParty) : t5o(LobbyParty);
    }
    if (lobby) {
        return t5o(LobbyParty);
    }
    if (game) {
        return t5o(GameParty);
    }
    return 0;
}

int host_menu_lobby_party() {
    int party = host_menu_lobby_view_party();
    return party && host_menu_party_is_local_host(party) ? party : 0;
}

/**
 * The party copies the name into the local member only when it's added; members only
 * see the new one with the next partystate (see send_private_lobby_party_state). The host
 * index is unverified, so the slot must still hold the old name.
 */
static bool rename_local_party_member(int party, const char* oldName, const char* name) {
    if (!host_menu_party_is_local_host(party)) {
        return false;
    }
    int member = *(int*)(party + t5o(PartyHostIndexOffset));
    if (member < 0 || member >= t5o(PartyMaxMembers) ||
        !PARTY_MEMBER_USED(party, member) ||
        strcmp(PARTY_MEMBER_NAME(party, member), oldName) != 0) {
        return false;
    }
    snprintf(PARTY_MEMBER_NAME_BUFFER(party, member), T5_PartyMemberNameSize, "%s", name);
    return true;
}

/**
 * Used by the rename and Max Players. Party_UpdateState also copies ui_mapname /
 * ui_gametype into the party before sending.
 * In a private match those are the stock map / mode selection the stock lobby menus send
 * on load anyway; in other lobbies they may not be what the party advertises, so the
 * change only shows up with the next partystate there. That xblive_privatematch marks the
 * private match on 1.13 is unverified; without the dvar nothing is sent.
 */
static void send_private_lobby_party_state(int party) {
    if (host_menu_in_game() || !Dvar_GetBool("xblive_privatematch")) {
        return;
    }
    Party_UpdateState(party);
}

/**
 * Max Players sends partystate in any lobby, not in a match. Members take the value from
 * it (0x1FFAE8) and rebuild their count string; seen on the console that a member in a
 * public lobby keeps it, its own stock rules don't set it back.
 */
static void send_lobby_party_state(int party) {
    if (host_menu_in_game()) {
        return;
    }
    Party_UpdateState(party);
}

static bool party_can_show_player_count(int party) {
    return host_menu_party_is_local_host(party) && Party_GetMemberCount(party) > 0;
}

/**
 * Rebuilds the lobby's "count/max" string once. A party without members would clear it,
 * and the last call wins, so only a party with members builds it, the LobbyParty first.
 * The GameParty only while no lobby is active: in a lobby someone else hosts it would
 * overwrite the lobby's count with the private party's.
 */
static void refresh_lobby_player_count() {
    if (party_can_show_player_count(t5o(LobbyParty))) {
        Party_UpdatePlayerCountStrings(t5o(LobbyParty));
    } else if (!host_menu_party_active(t5o(LobbyParty)) &&
               party_can_show_player_count(t5o(GameParty))) {
        Party_UpdatePlayerCountStrings(t5o(GameParty));
    }
}

/**
 * The rule strings of Max Players only run in Playlist_SetRotationEntry (0x440910) on the
 * next map or playlist change, while the party join check (0x213608) reads the
 * party_maxplayers dvar, so set it right away. The lobby shows the string dvar
 * party_lobbyPlayerCount, which Party_UpdatePlayerCountStrings only rebuilds on party
 * changes, so rebuild it too, after the partystates (Party_UpdateState rebuilds it for
 * its own party). Members take the host's dvar from partystate (sent at
 * 0x2092D8, set at 0x1FFAE8). In a public lobby a member then runs its own stock rules
 * (0x200A14), which set party_maxplayers themselves (logged on the console), yet it keeps
 * the host's value (seen on two consoles, why is not traced), so the LobbyParty gets
 * partystate in any lobby. The GameParty keeps the private match only path the rename
 * uses too. At the match start a member runs its own stock rules again (NetMsg_go,
 * 0x1F5348 -> 0x440910) and shows their maximum in the match (seen: 18 in the lobby, 12
 * after the start). Only its display; the limit is the host's sv_maxclients.
 * In game the match start (0x2066A0) fixed sv_maxclients to party_maxplayers; the server
 * loops and level.maxclients (G_InitGame, which links only those slots to a gclient)
 * depend on it, so it stays and party_maxplayers is capped to it. No partystate there:
 * nobody checked what members do with one during a match.
 * Main thread only: Dvar_SetInt formats the value with va(), whose buffer is a game
 * thread-local slot (Sys_GetValue); on our own threads it faults on address 4.
 */
static void apply_max_players(bool inGame) {
    if (inGame && !host_menu_server_running()) {
        return;
    }
    dvar_s* maxPlayers = Dvar_FindVar("party_maxplayers");
    if (!maxPlayers) {
        return;
    }
    if (inGame) {
        int value = hostMenu.maxPlayers;
        int matchSlots = host_menu_max_clients();
        if (matchSlots > 0 && value > matchSlots) {
            value = matchSlots;
            hostMenu.maxPlayersCapped = true;
            host_menu_ui_show_status("Applies from the next map");
        }
        Dvar_SetInt(maxPlayers, value);
        return;
    }
    Dvar_SetInt(maxPlayers, hostMenu.maxPlayers);
    hostMenu.maxPlayersCapped = false;
    if (host_menu_party_is_local_host(t5o(LobbyParty))) {
        send_lobby_party_state(t5o(LobbyParty));
    }
    if (host_menu_party_is_local_host(t5o(GameParty))) {
        send_private_lobby_party_state(t5o(GameParty));
    }
    refresh_lobby_player_count();
}

void host_menu_set_local_name(const char* name) {
    char oldName[T5_PartyMemberNameSize];
    snprintf(oldName, sizeof(oldName), "%s", (const char*)t5o(PlayerName2));

    strcpy((char*)t5o(PlayerName1), name);
    strcpy((char*)t5o(PlayerName2), name);

    if (rename_local_party_member(t5o(LobbyParty), oldName, name)) {
        send_private_lobby_party_state(t5o(LobbyParty));
    }
    if (rename_local_party_member(t5o(GameParty), oldName, name)) {
        send_private_lobby_party_state(t5o(GameParty));
    }

    // The userinfo takes the name from PlayerName2; the flag makes the client send it
    // again, the server then updates the name for everyone. The |= is not atomic: it is
    // only safe because the keyboard callback and Menu_PaintAll presumably run on the
    // same thread as the client frame (0x1CDE70) that clears the flag (unverified).
    if (host_menu_in_game()) {
        *(int*)t5o(DvarModifiedFlags) |= DVAR_USERINFO;
    }
}

#define PARTY_REMOVE_COOLDOWN_US (1000 * 1000)

typedef struct {
    char name[sizeof(hostMenu.lobbyKickName)];
    system_time_t time;
} PartyRemoval;

/** Indexed by party (0 LobbyParty, 1 GameParty) and member slot. */
static PartyRemoval lastRemovals[2][HOST_MENU_MAX_CLIENTS];

static PartyRemoval* party_removal(int party, int member) {
    if (member < 0 || member >= HOST_MENU_MAX_CLIENTS) {
        return 0;
    }
    return &lastRemovals[party == t5o(GameParty)][member];
}

/**
 * Goes through the stock kick: Party_RemoveMember with notify sends "endparty" instead,
 * and with the host's own party in the lobby that dropped every party member along with
 * the kicked player (seen in game, the exact chain is unverified).
 * Whether the kick frees the slot right away is unverified. If it doesn't, the
 * banned member would be removed (and sent "kicked") every frame, so a slot just
 * removed is skipped for a second. The cooldown is kept per slot, so several members
 * waiting to be freed don't reset each other's. The name is compared so another player
 * taking the slot in that second is still removed.
 * The kick also removes every other slot at the member's netadr, the host's included, so
 * players on this console are never kicked, like the stock kickPlayer does.
 */
static void remove_party_member(int party, int member, const char* reason) {
    static bool logged;
    if (Live_IsLocalXuid(PARTY_MEMBER_XUID(party, member))) {
        return;
    }
    PartyRemoval* removal = party_removal(party, member);
    if (removal) {
        const char* name = PARTY_MEMBER_NAME(party, member);
        system_time_t now = sys_time_get_system_time();
        if (strncmp(removal->name, name, sizeof(removal->name) - 1) == 0 &&
            now - removal->time < PARTY_REMOVE_COOLDOWN_US) {
            return;
        }
        strncpy(removal->name, name, sizeof(removal->name) - 1);
        removal->name[sizeof(removal->name) - 1] = 0;
        removal->time = now;
    }
    Party_KickMember(party, member, reason);
    if (!logged) {
        logged = true;
        printf(T5INFO "Party_KickMember: slot %d still used afterwards: %d.", member,
               PARTY_MEMBER_USED(party, member));
    }
}

/** Same size as the game's ban list, so a full list here fits in it. */
#define HOST_MENU_MAX_BANS 16

/**
 * Names banned through the menu, kept for the whole session. The game's list is shared by
 * both parties and cleared by the party reset at 0x1F98B0, so restore_bans puts these
 * back.
 */
static char bannedNames[HOST_MENU_MAX_BANS][sizeof(hostMenu.lobbyKickName)];
static int bannedNext;
/** Set when Party_BanName did not add a name, cleared by Unban All. */
static bool banRestoreDisabled;

static void remember_ban(const char* name) {
    for (int i = 0; i < HOST_MENU_MAX_BANS; i++) {
        if (strncmp(bannedNames[i], name, sizeof(bannedNames[i]) - 1) == 0) {
            return;
        }
    }
    strncpy(bannedNames[bannedNext], name, sizeof(bannedNames[bannedNext]) - 1);
    bannedNames[bannedNext][sizeof(bannedNames[bannedNext]) - 1] = 0;
    bannedNext = (bannedNext + 1) % HOST_MENU_MAX_BANS;
}

int host_menu_ban_count() {
    int count = 0;
    for (int i = 0; i < HOST_MENU_MAX_BANS; i++) {
        if (PARTY_BAN_NAME(i)[0]) {
            count++;
        }
    }
    return count;
}

static int free_ban_entries() { return HOST_MENU_MAX_BANS - host_menu_ban_count(); }

/**
 * Clears the menu's remembered bans first, so restore_bans has nothing to put back, then
 * the game's list (menu and banClient bans), zeroed like the party reset's memset does,
 * and lets restoring start again after it stopped.
 */
static void unban_all() {
    memset(bannedNames, 0, sizeof(bannedNames));
    bannedNext = 0;
    banRestoreDisabled = false;
    memset((void*)(t5o(LobbyParty) + t5o(PartyBanListOffset)), 0,
           HOST_MENU_MAX_BANS * T5_PartyBanEntrySize);
    printf(T5INFO "Unban All: cleared the ban list.");
}

/**
 * Which transitions call the reset at 0x1F98B0 (7 callers) is unverified, so the list is
 * checked every frame while we host a party. What Party_BanName does with a full list is
 * only read from its disassembly (replace the oldest entry), not seen in game. Names only
 * go into free entries, so if it replaces, a restored name never pushes out the next one
 * (or a banClient entry) every frame; if it adds nothing, the check after the call
 * catches it.
 */
static void restore_bans() {
    if (banRestoreDisabled || (!host_menu_party_is_local_host(t5o(LobbyParty)) &&
                               !host_menu_party_is_local_host(t5o(GameParty)))) {
        return;
    }
    int freeEntries = free_ban_entries();
    int restored = 0;
    for (int i = 0; i < HOST_MENU_MAX_BANS && freeEntries > 0; i++) {
        if (!bannedNames[i][0] || Party_IsBanned(bannedNames[i])) {
            continue;
        }
        Party_BanName(bannedNames[i]);
        if (!Party_IsBanned(bannedNames[i])) {
            // Retrying every frame would not change anything.
            banRestoreDisabled = true;
            printf(T5WARNING
                   "Party_BanName did not add %s to the ban list, stopped restoring "
                   "the host menu bans.",
                   bannedNames[i]);
            return;
        }
        freeEntries--;
        restored++;
    }
    if (restored > 0) {
        printf(T5INFO "Ban list was reset, restored %d host menu ban(s).", restored);
    }
}

/** That zombies has a text for bans isn't known. */
static const char* ban_reason() {
    return isMultiplayer ? "@EXE_PLAYERKICKED_BAN" : "@EXE_PLAYERKICKED";
}

/**
 * Server commands don't reach the pregame lobby, so the member is removed through the
 * party code. The party and name were taken when the kick was chosen; if either changed
 * since, the slot holds someone else. The party only has to still be hosted by us, not
 * shown, so switching lists before it runs doesn't drop it. A ban adds the name to the
 * list party joins are checked against, which banClient fills too and both parties share.
 * A kick on LobbyParty also removes the member from GameParty if we host it. Only
 * LobbyParty joins are checked against the list, so enforce_game_party_bans covers
 * rejoins of GameParty.
 */
static void lobby_kick(int party, int member, const char* name, bool ban) {
    if (!host_menu_party_is_local_host(party) ||
        member == *(int*)(party + t5o(PartyHostIndexOffset)) ||
        !PARTY_MEMBER_USED(party, member)) {
        return;
    }
    const char* memberName = PARTY_MEMBER_NAME(party, member);
    if (strncmp(memberName, name, sizeof(hostMenu.lobbyKickName) - 1) != 0) {
        return;
    }
    // remove_party_member never kicks players on this console, so a ban here would only
    // take up a list entry for the whole session.
    if (Live_IsLocalXuid(PARTY_MEMBER_XUID(party, member))) {
        return;
    }
    if (ban) {
        if (!Party_IsBanned(memberName)) {
            Party_BanName(memberName);
        }
        remember_ban(memberName);
    }
    remove_party_member(party, member, ban ? ban_reason() : "@EXE_PLAYERKICKED");
}

/**
 * The join handler skips the ban check for party id 1 (GameParty, beq at 0x21348C), so a
 * banned player can rejoin it. Remove them again as soon as they show up.
 */
static void enforce_game_party_bans() {
    int party = t5o(GameParty);
    if (!host_menu_party_is_local_host(party)) {
        return;
    }
    int host = *(int*)(party + t5o(PartyHostIndexOffset));
    for (int i = 0; i < HOST_MENU_CLIENTS; i++) {
        if (i == host || !PARTY_MEMBER_USED(party, i)) {
            continue;
        }
        if (Party_IsBanned(PARTY_MEMBER_NAME(party, i))) {
            remove_party_member(party, i, ban_reason());
        }
    }
}

static void write_stat_u8(int addr, uint8_t value) { *(uint8_t*)addr = value; }

static void write_stat_u32(int addr, uint32_t value) { *(uint32_t*)addr = value; }

void host_menu_write_recovery() {
    write_stat_u32(T5_Stats_CodPoints, 0x00E1F505);  // 100000000
    write_stat_u32(T5_Stats_RankXp, 0x7F969800);     // 9999999, level 50
    write_stat_u32(T5_Stats_Rank, 0x31000000);  // 49, the menus show the level from it

    // Which items are perks is only in the stats table, so every item gets the pro bits.
    for (int i = 0; i < T5_Stats_ItemStatsCount; i++) {
        int bit = T5_Stats_ItemStatsBit + i * T5_Stats_ItemStatsBits;
        ddl_write_bits((uint8_t*)T5_Stats_ItemStats, bit, 3, 0x7);  // the three pro bits
    }
}

void host_menu_write_prestige(int prestige) {
    write_stat_u8(T5_Stats_Prestige, prestige);
}

static bool is_gametype_tdm() {
    dvar_s* dvar = Dvar_FindVar("g_gametype");
    return dvar && dvar->current.string && strcmp(dvar->current.string, "tdm") == 0;
}

bool host_menu_open_combo(uint16_t digital1, uint16_t digital2) {
    return digital1 == CELL_PAD_CTRL_LEFT &&
           digital2 == (CELL_PAD_CTRL_L1 | CELL_PAD_CTRL_TRIANGLE);
}

/**
 * L1 / R1 held at the last pad sample, per port: the game polls every connected port, and
 * a shared value would turn a held button into a new press after each other port.
 */
static uint16_t lastPadShoulders[CELL_PAD_MAX_PORT_NUM];

int PadGetData_Hook(uint32_t port, CellPadData* data) {
    int res = PadGetData_Trampoline(port, data);

    if (res == CELL_PAD_OK && data->len > 0) {
        memcpy(&hostMenu.pad, data, sizeof(CellPadData));

        // The Triangle of the open combo would open the friends menu in the lobby and
        // switch the weapon in game. The menu thread only sets hostMenu.open later, so
        // it is hidden from the game until released. Only the exact combo counts.
        static bool hideTriangle = false;
        uint16_t digital1 = data->button[CELL_PAD_BTN_OFFSET_DIGITAL1];
        uint16_t digital2 = data->button[CELL_PAD_BTN_OFFSET_DIGITAL2];
        if (!(digital2 & CELL_PAD_CTRL_TRIANGLE)) {
            hideTriangle = false;
        } else if (!hostMenu.open && host_menu_open_combo(digital1, digital2) &&
                   host_menu_available()) {
            hideTriangle = true;
        }
        if (hideTriangle) {
            data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] &= ~CELL_PAD_CTRL_TRIANGLE;
        }

        // Only while open, so the L1 of the open combo never counts as a tab switch. Taps
        // from every pad count on purpose (unlike Up/Down/Cross, which come from the last
        // port read), so any of the host's controllers can switch tabs.
        if (port < CELL_PAD_MAX_PORT_NUM) {
            uint16_t shoulders = data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] &
                                 (CELL_PAD_CTRL_L1 | CELL_PAD_CTRL_R1);
            uint16_t pressed = shoulders & ~lastPadShoulders[port];
            lastPadShoulders[port] = shoulders;
            if (hostMenu.open && pressed) {
                cellAtomicOr32(&hostMenu.shoulderTaps, pressed);
            }
        }

        // Hide all buttons except Select from the game while the menu is open (sticks
        // stay active).
        if (hostMenu.open) {
            data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] &= CELL_PAD_CTRL_SELECT;
            data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] = 0;
            for (int i = CELL_PAD_BTN_OFFSET_PRESS_RIGHT;
                 i <= CELL_PAD_BTN_OFFSET_PRESS_R2; i++) {
                data->button[i] = 0;
            }
        }
    }
    return res;
}

/**
 * A menu script runs "statWriteDDL ... 0" on the prestige camos and the clan tag color
 * when joining a lobby. The menus themselves never write 0 to these fields with it
 * (deselecting goes through DDL_SetInt), so with Prestige Unlocks these writes are
 * dropped.
 *
 * @return the field index (20 camos, then the clan tag color), -1 for other bits
 */
static int prestige_unlock_field(int bit) {
    if (bit == T5_Stats_ClanTagSelectedBit) {
        return 20;
    }
    for (int c = 0; c < 5; c++) {
        int custom = T5_Stats_CustomClassCamoBit + c * T5_Stats_ClassBits;
        int prestige = T5_Stats_PrestigeClassCamoBit + c * T5_Stats_ClassBits;
        if (bit == custom) {
            return c * 2;
        }
        if (bit == custom + T5_Stats_SecondaryCamoBits) {
            return c * 2 + 1;
        }
        if (bit == prestige) {
            return 10 + c * 2;
        }
        if (bit == prestige + T5_Stats_SecondaryCamoBits) {
            return 10 + c * 2 + 1;
        }
    }
    return -1;
}

int DDL_SetFromString_Hook(void* state, const char* value, void* buffer) {
    static int logged;  // fields already logged, one bit each
    if (hostMenu.prestigeUnlocks && (int)buffer == T5_Stats_Base && value &&
        strcmp(value, "0") == 0) {
        int field = prestige_unlock_field(*(int*)state);
        if (field >= 0) {
            if (!(logged & (1 << field))) {
                printf(T5INFO "Prestige Unlocks: kept DDL bit 0x%X (statWriteDDL 0).",
                       *(int*)state);
            }
            logged |= 1 << field;
            return 1;
        }
    }
    return DDL_SetFromString_Trampoline(state, value, buffer);
}

// Kill feed messages, queued on the server thread and shown on the UI thread once the
// host has spawned, so they don't scroll by behind the loading screen or the class menu.
// Only the server thread moves the head and only the UI thread the tail; a producer on
// another thread could lose a slot or show half-written text. All producers run on the
// server thread: ClientEndFrame in the game frame, ClientCommand and SV_ReceiveStats
// from its packet dispatcher (0x3EF7E8, direct call graph in bo1-re, indirect calls not
// covered). The Anti-Freeze reports come from ClientCommand and from the userinfo hooks
// (SV_UserinfoChanged, SV_GetUserinfo), which are assumed to run on the server thread
// too (unverified). Dropped while no server runs, so nothing carries over to the next
// match.
#define GAME_MESSAGE_COUNT 8
static char gameMessages[GAME_MESSAGE_COUNT][128];
static volatile uint32_t gameMessageHead;
static volatile uint32_t gameMessageTail;
/**
 * Set on the host's first spawn in a match, cleared on every server script load and while
 * no server runs.
 */
static volatile bool hostSpawned;

void host_menu_game_message(const char* format, ...) {
    uint32_t head = gameMessageHead;
    if (head - gameMessageTail == GAME_MESSAGE_COUNT) {
        return;
    }
    char* message = gameMessages[head % GAME_MESSAGE_COUNT];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(*gameMessages), format, args);
    va_end(args);
    // The text has to be visible before the head that marks it ready.
    __lwsync();
    gameMessageHead = head + 1;
}

/**
 * CL_ConsolePrint drops prints that don't come from the main thread, which guards buffers
 * that aren't thread-safe. Menu_PaintAll is expected to run on it; if it doesn't, the
 * messages are dropped instead of patching the check out for every caller.
 */
static void show_game_messages() {
    static bool warned;
    if (!hostSpawned) {
        return;
    }
    for (uint32_t tail = gameMessageTail; tail != gameMessageHead; tail++) {
        __lwsync();
        if (Sys_IsMainThread()) {
            CG_GameMessage(0, gameMessages[tail % GAME_MESSAGE_COUNT]);
        } else if (!warned) {
            warned = true;
            printf(T5WARNING
                   "Menu_PaintAll is not on the main thread, dropped kill feed message.");
        }
        // The slot may only be reused once the text has been read.
        __lwsync();
        gameMessageTail = tail + 1;
    }
}

// callkeyboard: requested on the server thread, opened on the UI thread, and the text is
// sent back on the server thread. Each step only runs in the state the previous one left.
// In game Change Name holds the same state (KEYBOARD_NAME): a second UI_OpenKeyboard most
// likely replaces the open keyboard's callback, so only one of them may be up at a time.
// The game calls the callback on cancel too (text NULL, length 0), but not if the
// keyboard failed to open or ended with an unexpected result. So once the game's keyboard
// is closed, a callkeyboard keyboard still open answers like a cancel (empty text) and
// Change Name's state is released; the state is also released when the client of a
// callkeyboard left. Closed means fully unloaded: no keyboard is opened and no state
// released while the game's previous keyboard is still unloading, up to a time limit.
// In game the game only updates its keyboard while a menu is open, so the update is
// driven from here (update_game_keyboard).
enum {
    KEYBOARD_IDLE,
    KEYBOARD_REQUESTED,
    KEYBOARD_OPEN,
    KEYBOARD_ENTERED,
    KEYBOARD_NAME
};
static volatile uint32_t keyboardState;
static char16 keyboardTitle[64];
static int keyboardClient;
static char keyboardText[65];
/**
 * String id of "keyboard_input", looked up on every server script load like
 * spawnedPlayerString.
 */
static unsigned int keyboardInputString;

bool host_menu_request_keyboard(const char* title, int clientNum) {
    if (keyboardState != KEYBOARD_IDLE || clientNum < 0 ||
        clientNum >= HOST_MENU_MAX_CLIENTS) {
        return false;
    }

    int i;
    for (i = 0; i < (int)(sizeof(keyboardTitle) / sizeof(*keyboardTitle)) - 1 && title[i];
         i++) {
        keyboardTitle[i] = (unsigned char)title[i];
    }
    keyboardTitle[i] = 0;
    keyboardClient = clientNum;
    // Title and client have to be visible before the state that marks them ready.
    __lwsync();
    // The UI thread may have taken the keyboard for Change Name since the check above.
    return cellAtomicCompareAndSwap32((uint32_t*)&keyboardState, KEYBOARD_IDLE,
                                      KEYBOARD_REQUESTED) == KEYBOARD_IDLE;
}

/** In the lobby there is no callkeyboard, so the name keyboard doesn't take the state. */
static void open_name_keyboard(bool inGame) {
    if (inGame && cellAtomicCompareAndSwap32((uint32_t*)&keyboardState, KEYBOARD_IDLE,
                                             KEYBOARD_NAME) != KEYBOARD_IDLE) {
        printf(T5INFO "Change Name skipped, a script keyboard is open.");
        return;
    }
    host_menu_ui_open_name_keyboard();
}

void host_menu_name_keyboard_closed() {
    cellAtomicCompareAndSwap32((uint32_t*)&keyboardState, KEYBOARD_NAME, KEYBOARD_IDLE);
}

/**
 * How long the game's keyboard may stay finished or unloading (2/3) before it counts as
 * closed anyway: the state values are only inferred, and a wait that never ends would
 * leave every later keyboard pending and a callkeyboard script without its answer.
 */
#define KEYBOARD_UNLOAD_TIMEOUT_US (2 * 1000 * 1000)

/**
 * A longer gap between two polls means nobody waited in between (no request pending, or a
 * hitch): the wait starts over instead of counting the gap as unload time.
 */
#define KEYBOARD_POLL_GAP_US (300 * 1000)

/**
 * Unloading (3) is not closed: its OSKDIALOG_UNLOADED still follows and sets 0, also
 * under a keyboard opened in between, and a new dialog most likely can't be loaded before
 * that. Open (1) never times out, the player may still be typing. Only called on the UI
 * thread.
 */
static bool game_keyboard_closed() {
    static system_time_t closingSince;
    static system_time_t lastPoll;
    static bool warned;
    int state = *(volatile int*)T5_KeyboardState;
    if (state == T5_KeyboardStateClosed || state == T5_KeyboardStateOpen) {
        closingSince = 0;
        warned = false;
        return state == T5_KeyboardStateClosed;
    }

    system_time_t now = sys_time_get_system_time();
    bool waitInterrupted = now - lastPoll > KEYBOARD_POLL_GAP_US;
    lastPoll = now;
    if (!closingSince || waitInterrupted) {
        closingSince = now;
        warned = false;
        return false;
    }
    if (now - closingSince < KEYBOARD_UNLOAD_TIMEOUT_US) {
        return false;
    }
    if (!warned) {
        warned = true;
        printf(T5WARNING "Game keyboard stuck in state %i, treated as closed.", state);
    }
    return true;
}

/**
 * An open keyboard stays up on the host's console; once its text is entered it is dropped
 * here.
 */
static void drop_keyboard_of_left_client() {
    uint32_t state = keyboardState;
    if ((state != KEYBOARD_REQUESTED && state != KEYBOARD_ENTERED) || !SV_CLIENTS ||
        SV_CLIENT_IN_USE(keyboardClient)) {
        return;
    }
    cellAtomicCompareAndSwap32((uint32_t*)&keyboardState, state, KEYBOARD_IDLE);
}

void host_menu_keyboard_text(char* out, int size, const char16* text, int length,
                             char replacement) {
    int i;
    for (i = 0; i < length && i < size - 1 && text[i]; i++) {
        out[i] = text[i] > 0x7F ? replacement : (char)text[i];
    }
    out[i] = 0;
}

static void keyboard_input_callback(int localClientNum, const char16* text, int length) {
    if (keyboardState != KEYBOARD_OPEN) {
        return;
    }

    host_menu_keyboard_text(keyboardText, sizeof(keyboardText), text, length, '?');
    __lwsync();
    keyboardState = KEYBOARD_ENTERED;
}

/**
 * In game UI_Refresh, the only caller of the keyboard update, runs only while a menu
 * catches the keys. Without one a finished dialog is never unloaded: it is gone from the
 * screen but keeps the pad and the PS button, and its callback never runs. A second call
 * in the same frame from UI_Refresh is harmless, the first one already left state 2.
 */
static void update_game_keyboard() {
    int state = *(volatile int*)T5_KeyboardState;
    if (state == T5_KeyboardStateOpen || state == T5_KeyboardStateFinished) {
        UI_UpdateKeyboard(0);
    }
}

/**
 * The game runs the callback before it leaves the finished state, so a callback that did
 * run has already moved the state on and nothing matches. A callkeyboard keyboard without
 * its callback is answered like a cancel, the script is still waiting on keyboard_input.
 * Both this and the callback run on the UI thread, so the callback's state check holds.
 */
static void release_closed_keyboard() {
    if (!game_keyboard_closed()) {
        return;
    }
    cellAtomicCompareAndSwap32((uint32_t*)&keyboardState, KEYBOARD_NAME, KEYBOARD_IDLE);
    keyboard_input_callback(0, NULL, 0);
}

static void open_requested_keyboard() {
    static const char16 preset[] = {0};
    // The menu hides the pad from the game, so the keyboard waits until it's closed.
    if (keyboardState != KEYBOARD_REQUESTED || hostMenu.open || !game_keyboard_closed()) {
        return;
    }
    __lwsync();
    keyboardState = KEYBOARD_OPEN;
    UI_OpenKeyboard(0, keyboardTitle, preset, sizeof(keyboardText) - 1,
                    keyboard_input_callback);
}

/**
 * Runs in the server frame of the client that asked for the keyboard, so the entity is
 * still that player's.
 */
static void send_keyboard_input(void* ent) {
    if (keyboardState != KEYBOARD_ENTERED || ent != G_ENTITY(keyboardClient) ||
        !keyboardInputString) {
        return;
    }
    __lwsync();
    Scr_AddString(keyboardText, SCRIPTINSTANCE_SERVER);
    Scr_Notify(ent, keyboardInputString, 1);
    keyboardState = KEYBOARD_IDLE;
}

/**
 * Always keeps ^ for color codes. % is dropped only from the clan tag: it is sent to the
 * other consoles in the lobby, and a % there turns into a format specifier wherever they
 * print it with a printf-style function. Class names stay local, so they keep it.
 * Control characters are dropped only on request: the game draws button glyphs with them
 * (`\x05`, `\x11`, `\x14`...), so a tag set through the dvar or GSC may use them on
 * purpose, while a stats file can hold any bytes. Writes at most size - 1 characters.
 */
static void name_filter(const char* name, char* out, int size, bool dropPercent,
                        bool dropControlCharacters) {
    int length = 0;
    for (const char* c = name; *c && length < size - 1; c++) {
        if ((dropPercent && *c == '%') ||
            (dropControlCharacters && (unsigned char)*c < 0x20)) {
            continue;
        }
        out[length++] = *c;
    }
    out[length] = 0;
}

/**
 * The dvars of the class names, in the order of the game's dvar table (see offsets.h).
 */
static const char* const classNameDvars[STATS_FILE_CLASS_COUNT] = {
    "customclass1",   "customclass2",   "customclass3",   "customclass4",
    "customclass5",   "prestigeclass1", "prestigeclass2", "prestigeclass3",
    "prestigeclass4", "prestigeclass5",
};

void host_menu_read_dvar_string(const char* name, char* out, int size) {
    const char* value = Dvar_GetString(name);
    snprintf(out, size, "%s", value ? value : "");
}

void host_menu_read_profile_names(StatsFileProfile* profile) {
    host_menu_read_dvar_string("clanName", profile->clanName, sizeof(profile->clanName));
    for (int i = 0; i < STATS_FILE_CLASS_COUNT; i++) {
        host_menu_read_dvar_string(classNameDvars[i], profile->classNames[i],
                                   sizeof(profile->classNames[i]));
    }
}

/**
 * Sets the loaded clan tag and class names like the game's class name keyboard does, so
 * they reach the gamer profile: the game sets the dvars back from the profile, clanName
 * included (GamerProfile_UpdateDvarsFromProfile). Empty class names keep the current
 * name. Control characters are dropped because a stats file can hold any bytes, % only
 * from the clan tag (see name_filter).
 */
static void apply_loaded_profile_names(const StatsFileProfile* profile) {
    int controller = CL_ControllerIndexFromClientNum(0);
    GamerProfile_UpdateDvarsFromProfile(controller);
    // Same buffer as the save and ClanName_Sanitize_Hook. Writing the profile cuts the
    // tag to its first 4 bytes right away (seen on the console, a color code takes 2),
    // so a longer saved tag doesn't survive the load.
    char clanName[STATS_FILE_CLAN_MAX];
    name_filter(profile->clanName, clanName, sizeof(clanName), true, true);
    Dvar_SetStringByName("clanName", clanName);
    for (int i = 0; i < STATS_FILE_CLASS_COUNT; i++) {
        char className[STATS_FILE_CLASS_NAME_MAX];
        name_filter(profile->classNames[i], className, sizeof(className), false, true);
        if (*className) {
            Dvar_SetStringByName(classNameDvars[i], className);
        }
    }
    GamerProfile_UpdateProfileFromDvars(controller, 1);
}

/**
 * Also safe in a match: the game only touches the ban list from the main thread,
 * banClient included, because server commands wait for the server frame (0x3F0650) and
 * then run on the main thread at 0x39C258 (traced over direct calls only). Menu_PaintAll
 * is expected to run there too (see show_game_messages), so the flag stays set until it
 * does. The guard is only needed in a match: the lobby callers rely on the UI-thread
 * rule.
 */
static void run_unban_all() {
    static bool warned;
    if (!hostMenu.unbanAllPending) {
        return;
    }
    if (Sys_IsMainThread()) {
        hostMenu.unbanAllPending = false;
        unban_all();
    } else if (!warned) {
        warned = true;
        printf(T5WARNING
               "Menu_PaintAll is not on the main thread, Unban All is waiting.");
    }
}

/**
 * The stats buffer and dvars are written on the main thread, where the game's stats code
 * runs, so it never sees half loaded stats. The menu thread only loads the file.
 */
static void apply_loaded_stats() {
    if (!hostMenu.statsLoadPending) {
        return;
    }
    __lwsync();
    stats_file_apply_loaded();
    hostMenu.prestige = *(uint8_t*)T5_Stats_Prestige;
    if (hostMenu.loadedHasProfile) {
        apply_loaded_profile_names(&hostMenu.loadedProfile);
    }
    // The file buffer is released only once it was read.
    __lwsync();
    hostMenu.statsLoadPending = false;
}

static void run_mp_frame(bool inGame) {
    // Messages left over from a match the host never spawned in name its players. Kept
    // while a server runs, so the ones queued during the host's loading screen survive.
    // The spawn flag is reset too, it would otherwise carry over until the next server
    // script load. Nothing sets it while no server runs.
    if (!SV_CLIENTS) {
        gameMessageTail = gameMessageHead;
        hostSpawned = false;
    }
    apply_loaded_stats();
    np_cache_update();
    party_map_update_wager_match(inGame);
    friend_party_refresh(inGame);
}

/** Keyboards stay pending until the previous one is unloaded. */
static void run_change_name(bool inGame) {
    if (!hostMenu.changeNamePending) {
        return;
    }
    if (isMultiplayer && game_keyboard_closed()) {
        hostMenu.changeNamePending = false;
        open_name_keyboard(inGame);
    } else if (!isMultiplayer && host_menu_ui_osk_idle()) {
        hostMenu.changeNamePending = false;
        host_menu_ui_open_name_keyboard();
    }
}

static void run_name_changes(bool inGame) {
    run_change_name(inGame);
    if (hostMenu.resetNamePending) {
        hostMenu.resetNamePending = false;
        if (hostMenu.originalName[0]) {
            host_menu_set_local_name(hostMenu.originalName);
        }
        hostMenu.originalName[0] = 0;
    }
}

/** At most once per interval, so it never fights a game value every frame. */
#define MAX_PLAYERS_REAPPLY_US (1000 * 1000)

/**
 * Zombies' lobby can set party_maxplayers again (no playlist rules hold the value there,
 * see set_max_players). Only in a lobby we host: a member takes the host's value.
 */
static bool zm_max_players_reset(bool inGame) {
    static system_time_t lastApply;
    if (isMultiplayer || inGame || !hostMenu.maxPlayersSet) {
        return false;
    }
    int party =
        host_menu_party_active(t5o(LobbyParty)) ? t5o(LobbyParty) : t5o(GameParty);
    dvar_s* maxPlayers = Dvar_FindVar("party_maxplayers");
    if (!maxPlayers || maxPlayers->current.integer == hostMenu.maxPlayers ||
        !host_menu_party_is_local_host(party)) {
        return false;
    }
    system_time_t now = sys_time_get_system_time();
    if (now - lastApply < MAX_PLAYERS_REAPPLY_US) {
        return false;
    }
    lastApply = now;
    return true;
}

/**
 * Also back in the lobby after a match that capped it: a private match may never run the
 * playlist rules that hold the full value.
 * Waits like Unban All if Menu_PaintAll ever runs off the main thread.
 */
static void run_max_players(bool inGame) {
    static bool warned;
    if (!hostMenu.maxPlayersPending && (inGame || !hostMenu.maxPlayersCapped) &&
        !zm_max_players_reset(inGame)) {
        return;
    }
    if (Sys_IsMainThread()) {
        hostMenu.maxPlayersPending = false;
        apply_max_players(inGame);
    } else if (!warned) {
        warned = true;
        printf(T5WARNING
               "Menu_PaintAll is not on the main thread, Max Players is waiting.");
    }
}

static void run_lobby_kick() {
    int kick = hostMenu.lobbyKickMember;
    if (kick == -1) {
        return;
    }
    // Pairs with the one in queue_kick: party and name are read only after the member
    // that marks them ready, and released only once they were read.
    __lwsync();
    lobby_kick(hostMenu.lobbyKickParty, kick & ~HOST_MENU_KICK_BAN,
               hostMenu.lobbyKickName, kick & HOST_MENU_KICK_BAN);
    __lwsync();
    hostMenu.lobbyKickMember = -1;
}

static void run_map_selects(void* uiContext) {
    if (hostMenu.selectMapPending) {
        hostMenu.selectMapPending = false;
        int openMenuCount = UI_OPEN_MENU_COUNT(uiContext);
        Menus_OpenByName(0, uiContext, "select_map");
        party_map_arm_sync(uiContext, openMenuCount);
    }
    if (hostMenu.selectGametypePending) {
        hostMenu.selectGametypePending = false;
        int openMenuCount = UI_OPEN_MENU_COUNT(uiContext);
        party_map_extend_gametype_list();
        Menus_OpenByName(0, uiContext, "select_game_mode");
        party_map_arm_sync(uiContext, openMenuCount);
    }
    party_map_sync(uiContext);
}

/**
 * The script loads run on the main thread too, so the reset can't land inside the mod
 * resolution, and a host load sets sv_running before it compiles. Menu_PaintAll doesn't
 * run during a map load either: the host menu, drawn from here without any condition,
 * stays hidden from the end of the pregame timer until the map is loaded (seen on console
 * as host; assumed the same for a client). Waits like Unban All if Menu_PaintAll ever
 * runs off the main thread.
 */
static void run_mod_reload() {
    if (hostMenu.modReloadPending && Sys_IsMainThread() && !host_menu_server_running()) {
        hostMenu.modReloadPending = false;
        hooks_reload_mod_path();
    }
}

/**
 * Lobby menus can only be opened from the UI thread, and party state is only changed from
 * it.
 */
static void run_lobby_frame(void* uiContext) {
    run_lobby_kick();
    restore_bans();
    enforce_game_party_bans();
    if (isMultiplayer) {
        run_map_selects(uiContext);
    }
    run_mod_reload();
    if (hostMenu.saveStatsKeyboardPending && game_keyboard_closed()) {
        hostMenu.saveStatsKeyboardPending = false;
        host_menu_ui_open_stats_keyboard();
    }
}

static void run_queued_kick() {
    int kick = hostMenu.kickClient;
    if (kick == -1) {
        return;
    }
    char buffer[32];
    sprintf(buffer, (kick & HOST_MENU_KICK_BAN) ? "banClient %i\n" : "clientkick %i\n",
            kick & ~HOST_MENU_KICK_BAN);
    Cbuf_AddText(0, buffer);
    hostMenu.kickClient = -1;
}

static void run_match_frame() {
    if (isMultiplayer) {
        // The sync belongs to the lobby the menu was opened in.
        party_map_clear_sync();
    }
    // The same command as End Game in the pause menu. -1 is the menu index the game sends
    // for a menu that isn't a script menu.
    if (hostMenu.endGamePending) {
        hostMenu.endGamePending = false;
        char buffer[64];
        sprintf(buffer, "cmd mr %i -1 endround\n", *(int*)t5o(ClServerId));
        Cbuf_AddText(0, buffer);
    }
    if (isMultiplayer) {
        show_game_messages();
        update_game_keyboard();
        release_closed_keyboard();
        open_requested_keyboard();
    } else {
        // MP runs it in the server frame (ClientEndFrame_Hook), which isn't located here.
        run_queued_kick();
    }
}

void Menu_PaintAll_Hook(void* a1, void* uiContext) {
    Menu_PaintAll_Trampoline(a1, uiContext);
    if (!uiContext) {
        return;
    }

    bool inGame = host_menu_in_game();
    // Before restore_bans, so nothing comes back in the same frame.
    run_unban_all();
    if (isMultiplayer) {
        run_mp_frame(inGame);
    } else {
        host_menu_ui_osk_update();
    }
    run_name_changes(inGame);
    run_max_players(inGame);
    if (inGame) {
        run_match_frame();
    } else {
        run_lobby_frame(uiContext);
    }
    if (isMultiplayer) {
        party_map_keep_matchmaking_playlist(inGame);
    }
    if (host_menu_available()) {
        host_menu_ui_draw();
    }
}

/**
 * String id of "spawned_player", 0 until the first server script load. Game strings are
 * freed with the match, so it is looked up again on every server script load. Looking it
 * up once per load takes a single reference, freed with the match.
 */
static unsigned int spawnedPlayerString;

void host_menu_on_server_scripts_loaded() {
    // SL_GetString is only resolved by host_menu_init.
    if (!isMultiplayer || !SL_GetString) {
        return;
    }
    hostSpawned = false;
    anti_god_class_reset();
    party_map_on_server_scripts_loaded();
    spawnedPlayerString = SL_GetString("spawned_player", 1, SCRIPTINSTANCE_SERVER);
    keyboardInputString = SL_GetString("keyboard_input", 1, SCRIPTINSTANCE_SERVER);
}

int VM_Notify_Hook(unsigned int inst, unsigned int notifyListOwnerId,
                   unsigned int stringValue, void* top) {
    // Server script notifies only run on the host, and both settings are server-wide, so
    // any spawn re-applies them.
    if (inst == SCRIPTINSTANCE_SERVER && spawnedPlayerString &&
        stringValue == spawnedPlayerString) {
        // The scorelimit follows the max players set with the menu, only in team
        // deathmatch.
        if (hostMenu.maxPlayersSet && is_gametype_tdm()) {
            hostMenu.scorelimitPending = true;
        }
        if (hostMenu.depatchBounces) {
            host_menu_set_bounce_dvars(true);
        }
        // Scr_NotifyNumInternal computes the owner id with the same lookup.
        // cg.clientNum is the host's server slot.
        if (!hostSpawned && CG_CLIENTINFO_BASE &&
            notifyListOwnerId ==
                FindEntityId(SCRIPTINSTANCE_SERVER, CG_CLIENTNUM, CLASS_NUM_ENTITY, 0)) {
            hostSpawned = true;
            printf(T5INFO "Host spawn detected (client %d), kill feed enabled.",
                   CG_CLIENTNUM);
        }
    }
    return VM_Notify_Trampoline(inst, notifyListOwnerId, stringValue, top);
}

// Each kind of blocked attempt is reported at most once per client in this window, so a
// client repeating it can't flood the host's kill feed.
#define REPORT_MESSAGE_COOLDOWN_US (5 * 1000 * 1000)
static system_time_t reportTime[HOST_MENU_REPORT_COUNT][HOST_MENU_MAX_CLIENTS];

static const char* const reportText[HOST_MENU_REPORT_COUNT] = {
    [HOST_MENU_REPORT_END_GAME] = "tried to end the game",
    [HOST_MENU_REPORT_FREEZE] = "tried to freeze the game",
    [HOST_MENU_REPORT_GODMODE_CLASS] = "had a godmode class (fixed)",
    [HOST_MENU_REPORT_GODMODE_KILL] = "was killed for using a godmode class",
};

void host_menu_report_client(int clientNum, const char* name, HostMenuReport report) {
    if (clientNum < 0 || clientNum >= HOST_MENU_MAX_CLIENTS || report < 0 ||
        report >= HOST_MENU_REPORT_COUNT) {
        return;
    }
    if (!name) {
        if (!CG_CLIENTINFO_BASE) {
            return;
        }
        name = CG_CLIENT_NAME(clientNum);
    }
    if (!*name) {
        return;
    }

    system_time_t now = sys_time_get_system_time();
    system_time_t* last = &reportTime[report][clientNum];
    if (*last && now - *last < REPORT_MESSAGE_COOLDOWN_US) {
        return;
    }
    *last = now;
    host_menu_game_message("^1%s %s", name, reportText[report]);
}

/**
 * Zombies' scripts don't know "endround", they end a game on a notify on level (GAME
 * OVER, then back to the lobby): "end_game", in Dead Ops Arcade "end_the_game" (names
 * from the PC version's scripts). Like the game's own Scr_NotifyNum (0x5BD5E8) a notify
 * without parameters passes a stack entry of the type VM_Notify stops at. Runs in
 * ClientCommand, so on the thread the server's scripts run on.
 */
static void notify_end_game() {
    unsigned int levelId = *(unsigned int*)T5_ScrLevelId_ZM;
    if (!levelId) {
        printf(T5WARNING "End Game: no level object.");
        return;
    }
    const char* map = Dvar_GetString("mapname");
    bool isDeadOps = map && strcmp(map, "zombietron") == 0;
    const char* notify = isDeadOps ? "end_the_game" : "end_game";
    struct {
        int value;
        int type;
    } top = {0, T5_VarTypePrecodePos};
    VM_Notify(SCRIPTINSTANCE_SERVER, levelId,
              SL_GetString(notify, 1, SCRIPTINSTANCE_SERVER), &top);
    printf(T5INFO "End Game: sent %s to level %u.", notify, levelId);
}

/** End Game sends the same command as in MP, the stock scripts never see it. */
static bool zm_menu_response_ok(int clientNum, const char* response) {
    if (strcmp(response, "endround") != 0) {
        return true;
    }
    if (SV_CLIENT_LOOPBACK(clientNum)) {
        notify_end_game();
    }
    return false;
}

bool host_menu_client_command_ok(int clientNum, const char* cmd) {
    if (I_stricmp(cmd, "mr") != 0) {
        return true;
    }

    char arg3[37] = {0};
    SV_Cmd_ArgvBuffer(3, arg3, sizeof(arg3));
    if (!isMultiplayer) {
        return zm_menu_response_ok(clientNum, arg3);
    }

    if (strcmp(arg3, "endround") == 0 && !is_host(clientNum)) {
        host_menu_report_client(clientNum, NULL, HOST_MENU_REPORT_END_GAME);
        return false;
    }
    return true;
}

/** Server frame: runs the queued kick, scorelimit, class check and keyboard requests. */
void ClientEndFrame_Hook(void* ent, void* a2) {
    run_queued_kick();
    if (hostMenu.scorelimitPending) {
        hostMenu.scorelimitPending = false;
        char buffer[64];
        sprintf(buffer, "set scr_tdm_scorelimit %i\n", host_menu_get_scorelimit());
        Cbuf_AddText(0, buffer);
    }
    if (hostMenu.antiGodClassCheckPending) {
        hostMenu.antiGodClassCheckPending = false;
        anti_god_class_check_clients();
    }
    drop_keyboard_of_left_client();
    send_keyboard_input(ent);
    anti_god_class_client_frame(ent);
    ClientEndFrame_Trampoline(ent, a2);
}

static void host_menu_thread(uint64_t arg) {
    for (;;) {
        host_menu_ui_handle_input();

        bool inGame = host_menu_in_game();

        // Queued requests only belong to the match they were made in.
        if (!inGame) {
            hostMenu.kickClient = -1;
            hostMenu.scorelimitPending = false;
            hostMenu.antiGodClassCheckPending = false;
            hostMenu.endGamePending = false;
            keyboardState = KEYBOARD_IDLE;
        }
        // Lobby menus and kicks can't happen in game, so don't let them carry over to the
        // next lobby.
        else {
            hostMenu.selectMapPending = false;
            hostMenu.selectGametypePending = false;
            hostMenu.saveStatsKeyboardPending = false;
            hostMenu.lobbyKickMember = -1;
        }
        host_menu_ui_run_stats_actions(inGame);
        // The list choice only applies while both parties are up; each lobby (and the one
        // after a match) starts on the Lobby list.
        if (inGame || !host_menu_lobby_parties_both_active()) {
            hostMenu.lobbyShowGameParty = false;
        }

        // The game resets the party dvars in the pregame lobby, keep them applied.
        if (hostMenu.forceHost && !inGame) {
            host_menu_apply_force_host_dvars();
        }
        // The game can set the DLC dvars again (lobby reload), keep them cleared while in
        // the lobby.
        if (hostMenu.disableDlc && !inGame) {
            host_menu_hide_dlc_maps();
        }
        sys_timer_usleep(10000);
    }
}

static void init_host_menu_offsets() {
    t5ni(Cbuf_AddText);
    t5ni(R_AddCmdDrawStretchPic);
    t5ni(R_AddCmdDrawText);
    t5ni(Dvar_GetBool);
    t5ni(Dvar_GetString);
    t5ni(Dvar_SetInt);
    t5ni(R_TextHeight);
    t5ni(R_TextWidth);
    t5ni(SL_GetString);
    t5ni(R_RegisterFont);
    t5ni(Party_KickMember);
    t5ni(Live_IsLocalXuid);
    t5ni(Party_UpdateState);
    t5ni(Party_UpdatePlayerCountStrings);
    t5ni(Party_GetMemberCount);
    t5ni(Party_BanName);
    t5ni(Party_IsBanned);
    t5ni(Sys_IsMainThread);
    if (!isMultiplayer) {
        // Hooked in MP, only called in zombies.
        t5ni(VM_Notify);
    }
}

static void init_mp_host_menu_offsets() {
    t5nmi(Menus_OpenByName);
    t5nmi(UI_OpenKeyboard);
    t5nmi(UI_UpdateKeyboard);
    t5nmi(ClanTag_Format);
    t5nmi(RankIcon_Lookup);
    t5nmi(Dvar_SetStringByName);
    t5nmi(CL_ControllerIndexFromClientNum);
    t5nmi(GamerProfile_UpdateDvarsFromProfile);
    t5nmi(GamerProfile_UpdateProfileFromDvars);
    t5nmi(CG_GameMessage);
    t5nmi(Scr_Notify);
    t5nmi(FindEntityId);
}

static int init_host_menu_hooks() {
    t5nhi(PadGetData);
    t5nhi(Menu_PaintAll);

    int res;
    if ((res = cs_hook_install(PadGetData, CS_HOOK_TYPE_IMPORT)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(Menu_PaintAll, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return client_command_init();
}

static int init_mp_host_menu_hooks() {
    t5nmhi(VM_Notify);
    t5nmhi(ClientEndFrame);
    t5nmhi(DDL_SetFromString);
    t5nmhi(ClanName_Sanitize);

    int res;
    if ((res = cs_hook_install(VM_Notify, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(ClientEndFrame, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(DDL_SetFromString, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(ClanName_Sanitize, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    return 0;
}

/** Replaces the game's sanitizer, which turns ^ into a space (see name_filter). */
void ClanName_Sanitize_Hook() {
    const char* clanName = Dvar_GetString("clanName");
    if (!clanName) {
        return;
    }

    char sanitized[STATS_FILE_CLAN_MAX];
    name_filter(clanName, sanitized, sizeof(sanitized), true, false);
    if (strcmp(sanitized, clanName) == 0) {
        return;
    }
    Dvar_SetStringByName("clanName", sanitized);
}

/**
 * Lets the game's own menus take any class name and clan tag: skips the character,
 * profanity and "3arc"/"COD" checks of the keyboard callbacks. Always on. The clan tag
 * keeps its color codes through ClanName_Sanitize_Hook, which also runs when the profile
 * is loaded and saved.
 */
static void unfilter_names() {
    static const InstructionPatch patches[] = {
        {T5_ClanTagInvalidChars_Patch, 0x4192011C, PPC_NOP},
        {T5_ClanTagOffensive_Patch, 0x419A009C,
         PPC_B(T5_ClanTagOffensive_Patch, T5_ClanTagOffensive_Target)},
        {T5_ClanTagCodNotAllowed_Patch, 0x418200AC,
         PPC_B(T5_ClanTagCodNotAllowed_Patch, T5_ClanTagCodNotAllowed_Target)},
        {T5_KeyboardInvalidChars_Patch, 0x40860048,
         PPC_B(T5_KeyboardInvalidChars_Patch, T5_KeyboardInvalidChars_Target)},
    };
    for (int i = 0; i < sizeof(patches) / sizeof(*patches); i++) {
        apply_instruction_patch(&patches[i], true);
    }
}

static bool ready;

bool host_menu_ready() { return ready; }

/** Optional MP features, the menu works without them. */
static void init_mp_features() {
    int res;
    if ((res = anti_god_class_init()) < 0) {
        hostMenu.antiGodClasses = false;
        printf(T5ERROR "Anti Godmode Classes init failed (0x%08X), hid the option.", res);
    }
    if ((res = last_kill_damage_init()) < 0) {
        hostMenu.lastKillDamage = false;
        printf(T5ERROR "One-Shot Sniper Last Kill init failed (0x%08X), hid the option.",
               res);
    }
}

int host_menu_init() {
    // The hooks read the menu state, so it has to be ready first.
    int res;
    if ((res = host_menu_ui_init()) != 0) {
        return res;
    }
    init_host_menu_offsets();
    if (isMultiplayer) {
        init_mp_host_menu_offsets();
        party_map_init();
        unfilter_names();
    }

    if ((res = init_host_menu_hooks()) < 0) {
        return res;
    }
    if (isMultiplayer && (res = init_mp_host_menu_hooks()) < 0) {
        return res;
    }
    // Optional, the menu works without it.
    if ((res = performance_init()) < 0) {
        hostMenu.showPerformance = false;
        printf(T5ERROR "Performance init failed (0x%08X), turned it off.", res);
    }
    if (isMultiplayer) {
        init_mp_features();
    }

    sys_ppu_thread_t id;
    if ((res = sys_ppu_thread_create(&id, host_menu_thread, 0, 1000, 0x4000, 0,
                                     "[Silinium] host menu")) != CELL_OK) {
        return res;
    }

    ready = true;
    return 0;
}
