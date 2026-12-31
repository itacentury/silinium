/**
 * @file host_menu_options.c
 * @brief The menu structure and what the options do.
 *
 * host_menu_ui_init builds the tabs and their options; the callbacks run in the menu
 * thread when an option is selected or changed. Work that needs the main or server thread
 * (va()-based dvar setters, map / gametype select, keyboards) is only queued here and run
 * by Menu_PaintAll or ClientEndFrame (host_menu.c).
 */

#include <ppu_intrinsics.h>
#include <stdio.h>
#include <string.h>
#include <sys/timer.h>

#include "gameplay/disable_bomb.h"
#include "gameplay/last_kill_damage.h"
#include "gameplay/precam_anims.h"
#include "gameplay/sniper_wallbang.h"
#include "host_menu_internal.h"
#include "party/keep_host.h"
#include "party/local_name.h"
#include "party/party_map.h"
#include "protection/anti_god_class.h"
#include "system/region_lock.h"
#include "t5.h"
#include "tools/contracts_dump.h"
#include "utils.h"

HostMenu hostMenu;

/** PLAYERS stays last. */
static const HostMenuId mpTabs[TAB_MAX] = {HOST_MENU_MAIN,    HOST_MENU_PATCHES,
                                           HOST_MENU_ACCOUNT, HOST_MENU_SETTINGS,
#ifdef SILINIUM_DEBUG
                                           HOST_MENU_DEBUG,
#endif
                                           HOST_MENU_PLAYERS};
static const HostMenuId zmTabs[] = {HOST_MENU_MAIN, HOST_MENU_PATCHES, HOST_MENU_ACCOUNT,
                                    HOST_MENU_SETTINGS, HOST_MENU_PLAYERS};
/**
 * The tabs of the running mode in the order of the tab bar, menus without a parent. Set
 * by host_menu_ui_init.
 */
static const HostMenuId* tabs;
static int tabCount;

static const char* savedPlaylistRules[64];
static int savedPlaylistMax[64];
static char playlistRuleBuffer[64][0x100];

typedef struct DisplayName {
    const char* internal;
    const char* display;
} DisplayName;

static const DisplayName mapNames[] = {
    {"mp_array", "Array"},
    {"mp_cairo", "Havana"},
    {"mp_cosmodrome", "Launch"},
    {"mp_cracked", "Cracked"},
    {"mp_crisis", "Crisis"},
    {"mp_duga", "Grid"},
    {"mp_firingrange", "Firing Range"},
    {"mp_hanoi", "Hanoi"},
    {"mp_havoc", "Jungle"},
    {"mp_mountain", "Summit"},
    {"mp_nuked", "Nuketown"},
    {"mp_radiation", "Radiation"},
    {"mp_russianbase", "WMD"},
    {"mp_villa", "Villa"},
    {"mp_berlinwall2", "Berlin Wall"},
    {"mp_discovery", "Discovery"},
    {"mp_kowloon", "Kowloon"},
    {"mp_stadium", "Stadium"},
    {"mp_gridlock", "Convoy"},
    {"mp_hotel", "Hotel"},
    {"mp_outskirts", "Stockpile"},
    {"mp_zoo", "Zoo"},
    {"mp_golfcourse", "Hazard"},
    {"mp_area51", "Hangar 18"},
    {"mp_drivein", "Drive-In"},
    {"mp_silo", "Silo"},
};

/**
 * For the Select Gametype row: the internal name uppercased, except koth and hlnd, which
 * don't read as their modes.
 */
static const DisplayName gametypeShortNames[] = {
    {"koth", "HQ"},
    {"hlnd", "S&S"},
};

static const char16 keyboardTitle[] = {'C', 'h', 'a', 'n', 'g', 'e',
                                       ' ', 'N', 'a', 'm', 'e', 0};
static const char16 keyboardPreset[] = {0};
static const char16 statsKeyboardTitle[] = {'S', 'a', 'v', 'e', ' ', 'S',
                                            't', 'a', 't', 's', 0};

/** Unknown names are shown as they are. */
static const char* lookup_name(const DisplayName* names, int count,
                               const char* internal) {
    for (int i = 0; i < count; i++) {
        if (!strcmp(names[i].internal, internal)) {
            return names[i].display;
        }
    }
    return internal;
}

/** The map and gametype picked in the lobby for the next match. */
static const char* lobby_map() {
    const char* map = dvar_string("ui_mapname");
    return *map ? map : dvar_string("mapname");
}

static const char* lobby_gametype() {
    const char* gametype = dvar_string("ui_gametype");
    return *gametype ? gametype : dvar_string("g_gametype");
}

static void set_party_dvars(bool connectToOthers, int minPlayers, int pregameTimer,
                            int connectTimeout, int maxTeamDiff) {
    dvar_s* dvar;
    if ((dvar = Dvar_FindVar("party_connectToOthers"))) {
        dvar->current.enabled = connectToOthers;
    }
    // While a file share upload runs, the host would look for a better host instead of
    // starting the countdown (0x20F480).
    if ((dvar = Dvar_FindVar("party_requestMigrateDuringAutoStartIfStreaming"))) {
        dvar->current.enabled = connectToOthers;
    }
    if ((dvar = Dvar_FindVar("party_minplayers"))) {
        dvar->current.integer = minPlayers;
    }
    if ((dvar = Dvar_FindVar("party_pregamestarttimerlength"))) {
        dvar->current.integer = pregameTimer;
    }
    if ((dvar = Dvar_FindVar("party_connectTimeout"))) {
        dvar->current.integer = connectTimeout;
    }
    if ((dvar = Dvar_FindVar("party_maxTeamDiff"))) {
        dvar->current.integer = maxTeamDiff;
    }
}

void host_menu_apply_force_host_dvars() {
    // party_maxTeamDiff only goes up to 2 in zombies.
    set_party_dvars(false, hostMenu.playersToStart, 1, 1, isMultiplayer ? 9 : 2);
}

void host_menu_set_bounce_dvars(bool depatched) {
    dvar_s* slowdown = *(dvar_s**)T5_DvarPtr_BBA19C;
    dvar_s* fallHeight = *(dvar_s**)T5_DvarPtr_BBA1A4;

    if (slowdown) {
        slowdown->current.enabled = !depatched;
    }
    if (fallHeight) {
        fallHeight->current.value = depatched ? 9999.0f : 300.0f;
    }
}

int host_menu_get_scorelimit() {
    if (hostMenu.maxPlayers < 5) {
        return 3000;
    }
    if (hostMenu.maxPlayers < 7) {
        return 5000;
    }
    if (hostMenu.maxPlayers < 13) {
        return 7500;
    }
    return 10000;
}

static void nothing() {}

static void force_host() {
    static const InstructionPatch mpPatches[] = {
        {T5_ForceHost_Patch, 0x4182FD0C, PPC_NOP},
        {T5_GoodHost_NatPatch, 0x4182FEBC, PPC_NOP},
        {T5_GoodHost_BandwidthPatch, 0x418500A8, PPC_NOP},
        {T5_GoodHost_AllowHostPatch, 0x40860034,
         PPC_B(T5_GoodHost_AllowHostPatch, T5_GoodHost_AllowHostTarget)},
        {T5_LagMigration_Patch, 0x41910118, PPC_NOP},
    };
    static const InstructionPatch zmPatches[] = {
        {T5_ForceHost_Patch_ZM, 0x4186FBF0, PPC_NOP},
        {T5_LocalOnlyLobby_Patch_ZM, 0x419A0090, PPC_NOP},
        {T5_LocalOnlyLobbyText_Patch_ZM, 0x40FEFE94,
         PPC_B(T5_LocalOnlyLobbyText_Patch_ZM, T5_LocalOnlyLobbyText_Target_ZM)},
        {T5_TooFewPlayers_Patch_ZM, 0x4082F948,
         PPC_B(T5_TooFewPlayers_Patch_ZM, T5_TooFewPlayers_Target_ZM)},
        {T5_GoodHost_NatPatch_ZM, 0x4182FF3C, PPC_NOP},
        {T5_GoodHost_BandwidthPatch_ZM, 0x39200000, 0x39200001},
        {T5_GoodHost_AllowHostPatch_ZM, 0x41860040, PPC_NOP},
    };
    const InstructionPatch* patches = isMultiplayer ? mpPatches : zmPatches;
    int count = isMultiplayer ? sizeof(mpPatches) / sizeof(*mpPatches)
                              : sizeof(zmPatches) / sizeof(*zmPatches);
    if (hostMenu.forceHost) {
        host_menu_apply_force_host_dvars();
    } else if (isMultiplayer) {
        set_party_dvars(true, 4, 10, 8000, 1);
    } else {
        set_party_dvars(true, 2, 5, 8000, 1);
    }
    for (int i = 0; i < count; i++) {
        apply_instruction_patch(&patches[i], hostMenu.forceHost);
    }
}

/**
 * The hook only forces values when the game writes them, so apply a new player count
 * right away.
 */
static void set_players_to_start() {
    if (hostMenu.forceHost) {
        host_menu_apply_force_host_dvars();
    }
}

/** The members are set to ready in the lobby frame, this keeps them from undoing it. */
static void ready_all_players() {
    static const InstructionPatch patch = {T5_NetMsgReady_Patch_ZM, 0x57980FFE,
                                           0x3B000001};
    apply_instruction_patch(&patch, hostMenu.readyAllPlayers);
}

/** Appends "party_maxplayers N" to every playlist rule string (MP only). */
static bool set_playlist_max_players() {
    bool applied = false;
    for (int i = 0; i < 64; i++) {
        const char* rules = *(const char**)PLAYLIST_ENTRY(i);
        if (!rules) {
            savedPlaylistRules[i] = 0;
            continue;
        }

        // Anything other than our buffer is a fresh rule string from the game (first
        // apply or playlist reload).
        if (rules != playlistRuleBuffer[i]) {
            savedPlaylistRules[i] = rules;
            savedPlaylistMax[i] = *(int*)(PLAYLIST_ENTRY(i) + T5_PlaylistMaxPartyOffset);
        }

        int len = snprintf(playlistRuleBuffer[i], sizeof(playlistRuleBuffer[i]),
                           "%s party_maxplayers %i", savedPlaylistRules[i],
                           hostMenu.maxPlayers);
        if (len < 0 || len >= (int)sizeof(playlistRuleBuffer[i])) {
            // Too long for our buffer: keep the game's rules untouched rather than cut
            // them off.
            *(const char**)PLAYLIST_ENTRY(i) = savedPlaylistRules[i];
            *(int*)(PLAYLIST_ENTRY(i) + T5_PlaylistMaxPartyOffset) = savedPlaylistMax[i];
            continue;
        }

        *(int*)(PLAYLIST_ENTRY(i) + T5_PlaylistMaxPartyOffset) = HOST_MENU_MAX_CLIENTS;
        *(char**)PLAYLIST_ENTRY(i) = playlistRuleBuffer[i];
        applied = true;
    }
    return applied;
}

/**
 * Zombies' playlist rules aren't located, so Menu_PaintAll sets the dvar again there when
 * the lobby changes it.
 */
static void set_max_players() {
    bool applied = !isMultiplayer || set_playlist_max_players();
    // Only let the TDM scorelimit follow Max Players when some playlist actually got it.
    hostMenu.maxPlayersSet = applied;
    // Dvar and partystate on the UI thread, where the party code runs.
    if (applied) {
        hostMenu.maxPlayersPending = true;
    }
}

static void set_german_region_lock() { region_lock_set(hostMenu.germanRegionLock); }

static void depatch_bounces() {
    static const InstructionPatch patches[] = {
        {T5_Bounce_Patch1, 0x41820084, PPC_NOP},
        {T5_Bounce_Patch2, 0x409A0018, PPC_NOP},
    };
    for (int i = 0; i < sizeof(patches) / sizeof(*patches); i++) {
        apply_instruction_patch(&patches[i], hostMenu.depatchBounces);
    }
    host_menu_set_bounce_dvars(hostMenu.depatchBounces);
}

/**
 * The Ghost checks are client-side, so this also works in matches the console doesn't
 * host.
 */
static void uav_shows_ghost() {
    static const InstructionPatch patches[] = {
        {T5_GhostRadar_UavPatch, 0x4086FB84, PPC_NOP},
        {T5_GhostRadar_UavClientsPatch, 0x409EFF48, PPC_NOP},
    };
    for (int i = 0; i < sizeof(patches) / sizeof(*patches); i++) {
        apply_instruction_patch(&patches[i], hostMenu.uavShowsGhost);
    }
}

/**
 * The plevel branches either become a nop (branch to locked) or an unconditional b
 * (branch past the lock).
 */
static const InstructionPatch prestigeUnlockPatches[] = {
    {T5_PrestigeUnlock_ItemLocked, 0x41800008, PPC_NOP},
    {T5_PrestigeUnlock_ItemParentLocked, 0x41800008, PPC_NOP},
    {T5_PrestigeUnlock_ServerItemLocked, 0x41990008, PPC_NOP},
    {T5_PrestigeUnlock_WeaponOptionLocked, 0x41840008, PPC_NOP},
    {T5_PrestigeUnlock_WeaponOptionPlevel, 0x409E01FC, 0x480001FC},
    {T5_PrestigeUnlock_ItemPurchased, 0x419DFF50, PPC_NOP},
    {T5_PrestigeUnlock_ItemPurchase, 0x419D02A4, PPC_NOP},
    {T5_PrestigeUnlock_ItemPurchaseClassified, 0x41910018, PPC_NOP},
    {T5_PrestigeUnlock_ItemClassified, 0x40850010, 0x48000010},
    {T5_PrestigeUnlock_ClanTagLocked, 0x409900A4, 0x480000A4},
    {T5_PrestigeUnlock_EmblemBgLocked1, 0x419C0088, PPC_NOP},
    {T5_PrestigeUnlock_EmblemBgLocked2, 0x41990030, PPC_NOP},
    {T5_PrestigeUnlock_EmblemBgLockedUi, 0x4199FFB8, PPC_NOP},
    {T5_PrestigeUnlock_EmblemIconLocked, 0x40990080, 0x48000080},
    {T5_PrestigeUnlock_EmblemIconPurchased, 0x40980038, 0x48000038},
    {T5_PrestigeUnlock_EmblemIconPurchase, 0x4098016C, 0x4800016C},
    {T5_PrestigeUnlock_EmblemSaveCheck, 0x40840028, 0x48000028},
    {T5_PrestigeUnlock_EmblemIconList1, 0x40800054, 0x48000054},
    {T5_PrestigeUnlock_EmblemIconList2, 0x409C008C, 0x4800008C},
    {T5_PrestigeUnlock_EmblemIconLockedUi, 0x4199FFC4, PPC_NOP},
};

/**
 * Lets everything locked by prestige be bought and used at any prestige (rank locks and
 * costs stay), turning it off restores the checks. What was bought or picked meanwhile is
 * in the stats and stays.
 */
static void prestige_unlocks() {
    for (int i = 0; i < sizeof(prestigeUnlockPatches) / sizeof(*prestigeUnlockPatches);
         i++) {
        apply_instruction_patch(&prestigeUnlockPatches[i], hostMenu.prestigeUnlocks);
    }
}

/**
 * Starts the close fade right away and keeps the buttons hidden from the game for a fixed
 * 200 ms, a little longer than the fade (ANIM_CLOSE_US), so no press reaches the game
 * while the panel is still on screen. The pad hook hides the ones still held after that.
 */
static void close_menu() {
    hostMenu.closing = true;
    sys_timer_usleep(200000);
    hostMenu.open = false;
    // open has to be visible before closing clears, the draw reads closing first.
    __lwsync();
    hostMenu.closing = false;
}

static void select_map() {
    close_menu();
    hostMenu.selectMapPending = true;
}

static void select_gametype() {
    close_menu();
    hostMenu.selectGametypePending = true;
}

static void restart_game() {
    close_menu();
    hostMenu.restartGamePending = true;
}

static void end_game() {
    close_menu();
    hostMenu.endGamePending = true;
}

static void force_migration() { hostMenu.forceMigrationPending = true; }

static const char* dlcDvars[] = {"ui_showDLCMaps", "dlc2", "dlc3", "dlc4", "dlc5"};
#define DLC_DVAR_COUNT (sizeof(dlcDvars) / sizeof(*dlcDvars))
static bool dlcOriginal[DLC_DVAR_COUNT];

void host_menu_hide_dlc_maps() {
    for (int i = 0; i < DLC_DVAR_COUNT; i++) {
        dvar_s* dvar = Dvar_FindVar(dlcDvars[i]);
        if (dvar && dvar->current.enabled) {
            dlcOriginal[i] = true;
            dvar->current.enabled = false;
        }
    }
}

/**
 * Hides the DLC maps by clearing their dvars, turning it off restores what they were
 * before.
 */
static void disable_dlc() {
    for (int i = 0; i < DLC_DVAR_COUNT; i++) {
        dvar_s* dvar = Dvar_FindVar(dlcDvars[i]);
        if (hostMenu.disableDlc) {
            dlcOriginal[i] = dvar && dvar->current.enabled;
        } else if (dvar) {
            dvar->current.enabled = dlcOriginal[i];
        }
    }
    if (hostMenu.disableDlc) {
        host_menu_hide_dlc_maps();
    }
}

/** The check writes the clients' stats, so it runs on the server thread. */
static void anti_god_classes() {
    hostMenu.antiGodClassCheckPending = hostMenu.antiGodClasses;
}

/** Without its hooks the check would run on stats that were never fixed. */
static bool anti_god_classes_visible(const HostMenuOption* option, bool inGame) {
    return anti_god_class_available();
}

static bool force_migration_visible(const HostMenuOption* option, bool inGame) {
    return keep_host_available();
}

static bool restart_game_visible(const HostMenuOption* option, bool inGame) {
    return host_menu_server_running();
}

static bool last_kill_damage_visible(const HostMenuOption* option, bool inGame) {
    return last_kill_damage_available();
}

static bool disable_bomb_visible(const HostMenuOption* option, bool inGame) {
    return disable_bomb_available();
}

static bool sniper_wallbang_visible(const HostMenuOption* option, bool inGame) {
    return sniper_wallbang_available();
}

/** The game checks the live version in every lobby join and at the match start. */
static bool german_region_lock_visible(const HostMenuOption* option, bool inGame) {
    return !host_menu_lobby_view_party();
}

static bool precam_anims_visible(const HostMenuOption* option, bool inGame) {
    return precam_anims_available();
}

static void quick_recovery() { hostMenu.recoveryPending = true; }

static void set_prestige() {
    // The new value has to be visible before the flag.
    __lwsync();
    hostMenu.prestigePending = true;
}

/** The keyboard only works while the menu is closed, so it is opened by Menu_PaintAll. */
static void change_name() {
    close_menu();
    hostMenu.changeNamePending = true;
}

static void reset_name() { hostMenu.resetNamePending = true; }

#ifdef SILINIUM_DEBUG
/**
 * Debug builds only: shows a long status (party_map.c) to check its design and how far it
 * reaches.
 */
static void test_status() {
    show_status("Wager mode: players see the old mode in the lobby");
}

static void dump_gametypes() { party_map_start_gametype_dump(); }

static void dump_contracts() { contracts_dump_start(); }

static void open_visuals_menu() { hostMenu.current = HOST_MENU_VISUALS; }
#endif

/** Both options are lobby only, so these show the picks for the next match. */
static void map_value_text(char* out, int size) {
    const char* map =
        lookup_name(mapNames, sizeof(mapNames) / sizeof(*mapNames), lobby_map());
    snprintf(out, size, "%s", *map ? map : "-");
}

static void gametype_value_text(char* out, int size) {
    const char* gametype = lookup_name(
        gametypeShortNames, sizeof(gametypeShortNames) / sizeof(*gametypeShortNames),
        lobby_gametype());
    snprintf(out, size, "%s", *gametype ? gametype : "-");
    for (char* c = out; *c; c++) {
        if (*c >= 'a' && *c <= 'z') {
            *c -= 'a' - 'A';
        }
    }
}

static void keyboard_callback(int localClientNum, const char16* text, int length) {
    host_menu_name_keyboard_closed();
    char name[17];
    host_menu_keyboard_text(name, sizeof(name), text, length, '?');
    if (!*name) {
        return;
    }

    local_name_change(name);
}

void host_menu_ui_open_name_keyboard() {
    if (isMultiplayer) {
        UI_OpenKeyboard(0, keyboardTitle, keyboardPreset, 16, keyboard_callback);
    } else {
        osk_open(keyboardTitle, keyboardPreset, 16, keyboard_callback);
    }
}

/**
 * Runs on the UI thread, so the clan tag and class names are read here rather than in the
 * menu thread.
 */
static void stats_keyboard_callback(int localClientNum, const char16* text, int length) {
    if (hostMenu.saveStatsPending) {
        saveSkippedPending = true;
        return;
    }
    char entered[STATS_FILE_NAME_MAX + 1];
    host_menu_keyboard_text(entered, sizeof(entered), text, length, '_');
    if (!*entered) {
        return;
    }

    stats_file_sanitize_name(entered, hostMenu.saveStatsName);
    host_menu_read_profile_names(&hostMenu.saveStatsProfile);
    // Name, clan tag and class names have to be visible before the flag that marks them
    // ready.
    __lwsync();
    hostMenu.saveStatsPending = true;
}

void host_menu_ui_open_stats_keyboard() {
    UI_OpenKeyboard(0, statsKeyboardTitle, keyboardPreset, STATS_FILE_NAME_MAX,
                    stats_keyboard_callback);
}

static HostMenuOption* add_option(HostMenuId m, const char* text, HostMenuOptionType type,
                                  void* value, signed char min, signed char max,
                                  void (*func)(void)) {
    HostMenuOption* option = &hostMenu.options[m][hostMenu.optionCount[m]++];
    option->text = text;
    option->type = type;
    option->value = value;
    option->min = min;
    option->max = max;
    option->func = func;
    return option;
}

static void init_tab(HostMenuId m, const char* label) {
    hostMenu.title[m] = label;
    hostMenu.parent[m] = -1;
}

static void add_restart_game_option() {
    HostMenuOption* option = add_option(HOST_MENU_MAIN, "Restart Game",
                                        HOST_MENU_TYPE_ACTION, 0, 0, 0, restart_game);
    option->inGameOnly = true;
    option->visible = restart_game_visible;
}

static void add_force_migration_option() {
    HostMenuOption* option = add_option(HOST_MENU_MAIN, "Force Host Migration",
                                        HOST_MENU_TYPE_ACTION, 0, 0, 0, force_migration);
    option->lobbyOnly = true;
    option->visible = force_migration_visible;
}

static void add_map_options() {
    HostMenuOption* option = add_option(HOST_MENU_MAIN, "Select Map",
                                        HOST_MENU_TYPE_ACTION, 0, 0, 0, select_map);
    option->lobbyOnly = true;
    option->valueText = map_value_text;
    option = add_option(HOST_MENU_MAIN, "Select Gametype", HOST_MENU_TYPE_ACTION, 0, 0, 0,
                        select_gametype);
    option->lobbyOnly = true;
    option->valueText = gametype_value_text;
}

static void init_main_tab() {
    init_tab(HOST_MENU_MAIN, "MAIN");
    add_option(HOST_MENU_MAIN, "Force Host", HOST_MENU_TYPE_BOOL, &hostMenu.forceHost, 0,
               0, force_host);
    add_force_migration_option();
    add_option(HOST_MENU_MAIN, "Players to Start", HOST_MENU_TYPE_INT,
               &hostMenu.playersToStart, 1, HOST_MENU_CLIENTS, set_players_to_start);
    if (!isMultiplayer) {
        add_option(HOST_MENU_MAIN, "Ready All Players", HOST_MENU_TYPE_BOOL,
                   &hostMenu.readyAllPlayers, 0, 0, ready_all_players);
    }
    add_option(HOST_MENU_MAIN, "Max Players", HOST_MENU_TYPE_INT, &hostMenu.maxPlayers, 1,
               HOST_MENU_CLIENTS, set_max_players)
        ->applyOnChange = true;
    if (isMultiplayer) {
        add_map_options();
    }
    if (!isMultiplayer) {
        add_restart_game_option();
    }
    add_option(HOST_MENU_MAIN, "End Game", HOST_MENU_TYPE_ACTION, 0, 0, 0, end_game)
        ->inGameOnly = true;
}

static void init_patches_tab() {
    init_tab(HOST_MENU_PATCHES, "PATCHES");
    add_option(HOST_MENU_PATCHES, "Depatch Bounces", HOST_MENU_TYPE_BOOL,
               &hostMenu.depatchBounces, 0, 0, depatch_bounces);
    add_option(HOST_MENU_PATCHES, "UAV Shows Ghost", HOST_MENU_TYPE_BOOL,
               &hostMenu.uavShowsGhost, 0, 0, uav_shows_ghost);
    add_option(HOST_MENU_PATCHES, "Disable DLC", HOST_MENU_TYPE_BOOL,
               &hostMenu.disableDlc, 0, 0, disable_dlc);
    add_option(HOST_MENU_PATCHES, "Anti Godmode Classes", HOST_MENU_TYPE_BOOL,
               &hostMenu.antiGodClasses, 0, 0, anti_god_classes)
        ->visible = anti_god_classes_visible;
    add_option(HOST_MENU_PATCHES, "One-Shot Sniper Last Kill", HOST_MENU_TYPE_BOOL,
               &hostMenu.lastKillDamage, 0, 0, nothing)
        ->visible = last_kill_damage_visible;
    add_option(HOST_MENU_PATCHES, "Disable Bomb", HOST_MENU_TYPE_BOOL,
               &hostMenu.disableBomb, 0, 0, nothing)
        ->visible = disable_bomb_visible;
    add_option(HOST_MENU_PATCHES, "Snipers Wallbang Any Wall", HOST_MENU_TYPE_BOOL,
               &hostMenu.sniperWallbang, 0, 0, nothing)
        ->visible = sniper_wallbang_visible;
    add_option(HOST_MENU_PATCHES, "Friends As Party", HOST_MENU_TYPE_BOOL,
               &hostMenu.friendsAsParty, 0, 0, nothing);
    add_option(HOST_MENU_PATCHES, "Precam Animations", HOST_MENU_TYPE_BOOL,
               &hostMenu.precamAnims, 0, 0, nothing)
        ->visible = precam_anims_visible;
}

static void add_name_options() {
    add_option(HOST_MENU_ACCOUNT, "Change Name", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               change_name);
    add_option(HOST_MENU_ACCOUNT, "Reset Name", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               reset_name);
}

static void init_account_tab() {
    init_tab(HOST_MENU_ACCOUNT, "ACCOUNT");
    add_option(HOST_MENU_ACCOUNT, "Quick Recovery", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               quick_recovery)
        ->lobbyOnly = true;
    add_option(HOST_MENU_ACCOUNT, "Prestige Unlocks", HOST_MENU_TYPE_BOOL,
               &hostMenu.prestigeUnlocks, 0, 0, prestige_unlocks);
    add_option(HOST_MENU_ACCOUNT, "Prestige", HOST_MENU_TYPE_INT, &hostMenu.prestige, 0,
               16, set_prestige)
        ->lobbyOnly = true;
    add_option(HOST_MENU_ACCOUNT, "Save Stats", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               save_stats)
        ->lobbyOnly = true;
    add_option(HOST_MENU_ACCOUNT, "Load Stats", HOST_MENU_TYPE_SUBMENU, 0, 0, 0,
               open_stats_menu)
        ->lobbyOnly = true;
    add_name_options();

    hostMenu.title[HOST_MENU_STATS_LIST] = "LOAD STATS";
    hostMenu.parent[HOST_MENU_STATS_LIST] =
        HOST_MENU_ACCOUNT;  // filled by open_stats_menu

    hostMenu.parent[HOST_MENU_STATS_FILE] = HOST_MENU_STATS_LIST;
    add_option(HOST_MENU_STATS_FILE, "Load", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               load_selected_stats);
    add_option(HOST_MENU_STATS_FILE, "Delete", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               delete_selected_stats);
}

static void init_settings_tab() {
    init_tab(HOST_MENU_SETTINGS, "SETTINGS");
    add_option(HOST_MENU_SETTINGS, "Show Controls", HOST_MENU_TYPE_BOOL,
               &hostMenu.showControls, 0, 0, nothing);
    add_option(HOST_MENU_SETTINGS, "Show Performance", HOST_MENU_TYPE_BOOL,
               &hostMenu.showPerformance, 0, 0, nothing);
    // The info line already shows the enabled mod. An action like Select Map, the modal
    // isn't a page of its own.
    add_option(HOST_MENU_SETTINGS, "Change Mod", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               open_mod_modal)
        ->lobbyOnly = true;

    hostMenu.parent[HOST_MENU_MOD_LIST] = HOST_MENU_SETTINGS;  // filled by open_mod_modal
}

static void init_players_tab() {
    init_tab(HOST_MENU_PLAYERS, "PLAYERS");
    for (int i = 0; i < HOST_MENU_CLIENTS; i++) {
        add_option(HOST_MENU_PLAYERS, "", HOST_MENU_TYPE_ACTION, 0, 0, 0,
                   open_player_modal)  // names are drawn live
            ->visible = player_slot_visible;
    }

    hostMenu.parent[HOST_MENU_PLAYER] = HOST_MENU_PLAYERS;
    add_option(HOST_MENU_PLAYER, "Kick", HOST_MENU_TYPE_ACTION, 0, 0, 0, kick_selected);
    add_option(HOST_MENU_PLAYER, "Ban", HOST_MENU_TYPE_ACTION, 0, 0, 0, ban_selected);
}

#ifdef SILINIUM_DEBUG
static void add_visual_option(const char* text, bool* value) {
    add_option(HOST_MENU_VISUALS, text, HOST_MENU_TYPE_BOOL, value, 0, 0, nothing);
}

/** MP only, like the natives of the visuals. */
static void init_debug_tab() {
    init_visuals();
    init_tab(HOST_MENU_DEBUG, "DEBUG");
    add_option(HOST_MENU_DEBUG, "Visuals", HOST_MENU_TYPE_SUBMENU, 0, 0, 0,
               open_visuals_menu);
    add_option(HOST_MENU_DEBUG, "Test Status", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               test_status);
    add_option(HOST_MENU_DEBUG, "Dump Gametypes", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               dump_gametypes);
    add_option(HOST_MENU_DEBUG, "Dump Contracts", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               dump_contracts)
        ->lobbyOnly = true;

    hostMenu.title[HOST_MENU_VISUALS] = "VISUALS";
    hostMenu.parent[HOST_MENU_VISUALS] = HOST_MENU_DEBUG;
    add_visual_option("Enemies", &hostMenu.visuals.enemies);
    add_visual_option("Teammates", &hostMenu.visuals.teammates);
    add_visual_option("Names", &hostMenu.visuals.names);
    add_visual_option("Earned Killstreaks", &hostMenu.visuals.earnedKillstreaks);
    add_visual_option("Bones", &hostMenu.visuals.bones);
    add_visual_option("Boxes", &hostMenu.visuals.boxes);
    add_visual_option("View Direction", &hostMenu.visuals.viewDirection);
    add_visual_option("Snap Lines", &hostMenu.visuals.snapLines);
    add_visual_option("Off-Screen Arrows", &hostMenu.visuals.arrows);
    add_visual_option("Weapons", &hostMenu.visuals.weapons);
    add_visual_option("Equipment", &hostMenu.visuals.equipment);
    add_visual_option("Explosive Ranges", &hostMenu.visuals.explosiveRanges);
    add_visual_option("Explosive Warnings", &hostMenu.visuals.explosiveWarnings);
    add_visual_option("Deployed Killstreaks", &hostMenu.visuals.deployedKillstreaks);
}
#endif

static void init_mp_menu() {
    hostMenu.antiGodClasses = true;
    hostMenu.friendsAsParty = true;
    hostMenu.playersToStart = 4;
    hostMenu.maxPlayers = 12;

    tabs = mpTabs;
    tabCount = sizeof(mpTabs) / sizeof(*mpTabs);
    init_main_tab();
    init_patches_tab();
    init_account_tab();
    init_settings_tab();
    init_players_tab();
#ifdef SILINIUM_DEBUG
    init_debug_tab();
#endif
}

static void init_zm_menu() {
    // The game's own defaults.
    hostMenu.playersToStart = 2;
    hostMenu.maxPlayers = 4;

    tabs = zmTabs;
    tabCount = sizeof(zmTabs) / sizeof(*zmTabs);
    init_main_tab();
    init_tab(HOST_MENU_PATCHES, "PATCHES");
    HostMenuOption* regionLock =
        add_option(HOST_MENU_PATCHES, "German Region Lock", HOST_MENU_TYPE_BOOL,
                   &hostMenu.germanRegionLock, 0, 0, set_german_region_lock);
    regionLock->lobbyOnly = true;
    regionLock->visible = german_region_lock_visible;
    init_tab(HOST_MENU_ACCOUNT, "ACCOUNT");
    add_name_options();
    init_settings_tab();
    init_players_tab();
}

int host_menu_ui_init() {
    sys_lwmutex_attribute_t attr;
    sys_lwmutex_attribute_initialize(attr);
    sys_lwmutex_attribute_name_set(attr.name, "hmStatus");
    int res;
    if ((res = sys_lwmutex_create(&statusMutex, &attr)) != 0) {
        return res;
    }

    memset(&hostMenu, 0, sizeof(hostMenu));
    hostMenu.kickClient = -1;
    hostMenu.lobbyKickMember = -1;
    hostMenu.showControls = true;
    if (isMultiplayer) {
        init_mp_menu();
    } else {
        init_zm_menu();
    }
    hostMenu.current = tabs[0];
    return 0;
}
