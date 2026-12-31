#ifndef HOST_MENU_UI_H
#define HOST_MENU_UI_H

#include <cell/pad.h>
#include <stdbool.h>

#include "defines.h"
#include "tools/stats_file.h"

#define HOST_MENU_MAX_OPTIONS 30
#define HOST_MENU_KICK_BAN \
    0x40  // or'd into kickClient and lobbyKickMember, above any client num or member
          // index

typedef enum HostMenuOptionType {
    HOST_MENU_TYPE_ACTION = 0,
    HOST_MENU_TYPE_BOOL = 1,    ///< value: bool*, shows a box, filled when on
    HOST_MENU_TYPE_INT = 2,     ///< value: signed char*, LEFT/RIGHT cycles min..max
    HOST_MENU_TYPE_SUBMENU = 5  ///< shows ui_arrow_right
} HostMenuOptionType;

typedef enum HostMenuId {
    // The tabs, menus without a parent.
    HOST_MENU_MAIN = 0,
    HOST_MENU_PATCHES = 1,  ///< toggles for host-side game patches
    HOST_MENU_ACCOUNT = 2,  ///< own account: recovery, prestige, stats files, name
    HOST_MENU_PLAYERS = 3,  ///< player list
    /** actions for the player selected in HOST_MENU_PLAYERS, drawn as a modal over it */
    HOST_MENU_PLAYER = 4,
    HOST_MENU_STATS_LIST = 5,  ///< saved stats files
    /** actions for the file selected in HOST_MENU_STATS_LIST, a modal */
    HOST_MENU_STATS_FILE = 6,
    HOST_MENU_SETTINGS = 7,  ///< menu display and the active mod
    /** mod folders to switch to, a modal over HOST_MENU_SETTINGS */
    HOST_MENU_MOD_LIST = 8,
#ifdef SILINIUM_DEBUG
    HOST_MENU_DEBUG,    ///< test options, debug builds only
    HOST_MENU_VISUALS,  ///< submenu of HOST_MENU_DEBUG
#endif
    HOST_MENU_MAX_MENUS  ///< number of menus, keep last
} HostMenuId;

typedef enum HostMenuStatsAction {
    HOST_MENU_STATS_NONE,
    HOST_MENU_STATS_LOAD,
    HOST_MENU_STATS_LOAD_COMBAT_TRAINING,  ///< second step of a load, queued by the first
    HOST_MENU_STATS_DELETE
} HostMenuStatsAction;

typedef struct HostMenuOption {
    const char* text;
    HostMenuOptionType type;
    void* value;
    signed char min;
    signed char max;
    void (*func)(void);
    bool applyOnChange;  ///< func also runs on left / right (INT)
    bool lobbyOnly;      ///< hidden while in game
    bool inGameOnly;     ///< hidden while in lobby
    /** Extra condition for showing it, 0 = none. */
    bool (*visible)(const struct HostMenuOption* option, bool inGame);
    void (*valueText)(char* out, int size);  ///< text shown on the right, 0 = none
} HostMenuOption;

#ifdef SILINIUM_DEBUG
/** What draw_visuals shows, nothing without enemies or teammates. */
typedef struct HostMenuVisuals {
    // Whose players, equipment and killstreaks.
    bool enemies;
    bool teammates;  ///< and what the local player placed or threw

    // Of players.
    bool names;              ///< with the distance
    bool earnedKillstreaks;  ///< only in matches the console hosts
    bool bones;
    bool boxes;
    bool viewDirection;
    bool snapLines;
    bool arrows;  ///< to players outside the view
    bool weapons;

    // Of everything else.
    bool equipment;            ///< also grenades and other projectiles
    bool explosiveRanges;      ///< of claymores and C4
    bool explosiveWarnings;    ///< of either side, see is_threat
    bool deployedKillstreaks;  ///< also delivery markers and Valkyrie rockets
} HostMenuVisuals;
#endif

typedef struct HostMenu {
    int current;
    int cursor[HOST_MENU_MAX_MENUS];
    int optionCount[HOST_MENU_MAX_MENUS];
    int parent[HOST_MENU_MAX_MENUS];
    const char* title[HOST_MENU_MAX_MENUS];
    HostMenuOption options[HOST_MENU_MAX_MENUS][HOST_MENU_MAX_OPTIONS];

    CellPadData pad;  ///< last pad state, written by the cellPadGetData hook
    /**
     * Buttons of DIGITAL2 pressed since the menu thread last polled, latched by the
     * cellPadGetData hook: a tap can start and end while the menu thread sleeps, and a
     * held button counts only once. 32 bits for cellAtomic*.
     */
    uint32_t buttonTaps;
    bool open;
    bool closing;  ///< the close fade runs while buttons are still hidden from the game
    bool showControls;
    bool changeNamePending;
    bool resetNamePending;   ///< set by Reset Name, run by Menu_PaintAll
    bool maxPlayersPending;  ///< set by Max Players, run by Menu_PaintAll
    /** capped to sv_maxclients in game, applied again in the lobby */
    bool maxPlayersCapped;
    bool selectMapPending;
    bool modReloadPending;  ///< set by Change Mod, run by Menu_PaintAll between loads
    bool selectGametypePending;
    bool endGamePending;
    bool restartGamePending;
    bool forceMigrationPending;  ///< set by Force Host Migration, starts the migration in
                                 ///< Menu_PaintAll
    bool recoveryPending;  ///< set by Quick Recovery, run by Menu_PaintAll in the lobby
    bool prestigePending;  ///< set by Prestige, run by Menu_PaintAll in the lobby
    bool scorelimitPending;
    /** set by the Anti Godmode Classes toggle, run by ClientEndFrame */
    bool antiGodClassCheckPending;
    /** Max Players was applied with the menu, the TDM scorelimit follows it */
    bool maxPlayersSet;

    bool forceHost;
    bool readyAllPlayers;  ///< keep all members of the hosted lobby ready (zombies)
    /** the German version's protocol version is used: only finds consoles with it too */
    bool germanRegionLock;
    bool depatchBounces;
    bool uavShowsGhost;  ///< enemies with Ghost on the own minimap during a UAV
    bool prestigeUnlocks;
    bool disableDlc;
    bool friendsAsParty;  ///< PSN friends in the party color (compass, names)
    bool antiGodClasses;  ///< fix an invalid body in the clients' classes
    /** one-hit sniper bullets for the last kill (SnD: of each round) */
    bool lastKillDamage;
    bool disableBomb;     ///< SnD: nobody can plant the bomb
    bool sniperWallbang;  ///< sniper bullets of the host's team pass every wall
    bool precamAnims;     ///< weapon animations as in the killcam
    signed char playersToStart;
    signed char maxPlayers;
    signed char prestige;
    /**
     * host_menu_in_game when the player modal was opened, the slot means something else
     * once it changes
     */
    bool playerModalInGame;
    int playerModalParty;  ///< party the modal was opened in the lobby for, 0 in game
    /** -1 = none, otherwise client num | HOST_MENU_KICK_BAN when banning */
    signed char kickClient;
    /** -1 = none, otherwise party member index | HOST_MENU_KICK_BAN when banning */
    signed char lobbyKickMember;
    int lobbyKickParty;  ///< party the queued lobby kick was chosen in
    /** name of the member it was chosen for, as long as Party_BanName copies */
    char lobbyKickName[32];
    bool unbanAllPending;  ///< set by Square in the player list, run by Menu_PaintAll
    /**
     * with both parties active, the player list shows GameParty ("Party") instead of
     * LobbyParty ("Lobby")
     */
    bool lobbyShowGameParty;

    // Save Stats: the option sets saveStatsKeyboardPending, Menu_PaintAll opens the
    // keyboard, its callback fills name, clan tag and class names and sets
    // saveStatsPending, the menu thread saves.
    bool saveStatsKeyboardPending;
    bool saveStatsPending;
    char saveStatsName[STATS_FILE_NAME_MAX + 1];
    StatsFileProfile saveStatsProfile;
    // Load and Delete from the stats modal, run by the menu thread on the file named.
    HostMenuStatsAction statsAction;
    char statsActionName[STATS_FILE_NAME_MAX + 1];
    // Loaded stats and their clan tag and class names, applied by Menu_PaintAll. Save,
    // Load and Delete wait while set, save and load share the file buffer.
    bool statsLoadPending;
    StatsFileProfile loadedProfile;
    bool loadedHasProfile;  ///< false for an Inphect file, the names stay as they are

    // Host performance.
    bool showPerformance;  ///< performance overlay, see performance.h

#ifdef SILINIUM_DEBUG
    HostMenuVisuals visuals;
#endif
} HostMenu;

extern HostMenu hostMenu;

/** 0 on success, else the error of the status mutex creation. */
int host_menu_ui_init();
void host_menu_ui_handle_input();
/** Once per frame, also in split screen. */
void host_menu_ui_draw();
#ifdef SILINIUM_DEBUG
/** Once per local player in a split screen match, see T5_Menu_PaintAll. */
void host_menu_ui_draw_visuals(int localClientNum);
#endif
void host_menu_ui_open_name_keyboard();
void host_menu_ui_open_stats_keyboard();
/** No on-screen keyboard is open or still unloading (zombies, see host_menu_osk.c). */
bool host_menu_ui_osk_idle();
/** Runs the on-screen keyboard, every frame on the UI thread. */
void host_menu_ui_osk_update();
/**
 * Shows a short status line at the top left for a few seconds, below the overlay bar
 * while that is shown.
 */
void host_menu_ui_show_status(const char* text);
/** Runs queued Save/Load/Delete Stats requests, in the menu thread (file access). */
void host_menu_ui_run_stats_actions(bool inGame);
/** The party dvars of Force Host with the chosen Players to Start. */
void host_menu_apply_force_host_dvars();
void host_menu_set_bounce_dvars(bool depatched);
/**
 * Clears the DLC map dvars. One that is set again was (re)set by the game, so that's what
 * to restore later.
 */
void host_menu_hide_dlc_maps();
int host_menu_get_scorelimit();

#endif /* HOST_MENU_UI_H */
