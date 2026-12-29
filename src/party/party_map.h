#ifndef PARTY_MAP_H
#define PARTY_MAP_H

/**
 * @file party_map.h
 * @brief Map and gametype selection for the hosted party (MP only): sends the host
 *        menu's select_map / select_game_mode choice to the members through the playlist
 *        rotation, switches the playlist if needed and handles the wager gametypes.
 */

#include <stdbool.h>
#include <stdint.h>

#include "defines.h"
#include "host_menu/host_menu.h"
#include "offsets.h"

#define PLAYLIST_ROTATION_FIRST(i) \
    (*(int*)(PLAYLIST_ENTRY(i) + T5_PlaylistRotationFirstOffset))
#define PLAYLIST_ROTATION_COUNT(i) \
    (*(int*)(PLAYLIST_ENTRY(i) + T5_PlaylistRotationCountOffset))
#define PLAYLIST_WAGER_COST1(i) (*(int*)(PLAYLIST_ENTRY(i) + T5_PlaylistWagerCostOffset1))
#define PLAYLIST_WAGER_COST2(i) (*(int*)(PLAYLIST_ENTRY(i) + T5_PlaylistWagerCostOffset2))
#define PLAYLIST_ROTATION_ENTRY(i) \
    (T5_PlaylistRotationEntries + (i) * T5_PlaylistRotationEntrySize)
#define PLAYLIST_ROTATION_MAP(i) (*(const char**)PLAYLIST_ROTATION_ENTRY(i))
#define PLAYLIST_ROTATION_GAMETYPE(i) (*(const char**)(PLAYLIST_ROTATION_ENTRY(i) + 4))
#define PLAYLIST_GAMETYPE_ENTRY(i) (T5_PlaylistGametypes + (i) * T5_PlaylistGametypeSize)
#define PLAYLIST_GAMETYPE_NAME(i) (*(const char**)PLAYLIST_GAMETYPE_ENTRY(i))
#define PLAYLIST_GAMETYPE_PLAYLIST_NAME(i) \
    (*(const char**)(PLAYLIST_GAMETYPE_ENTRY(i) + 4))
#define SESSION_INFO (*(int*)T5_SessionInfo)
#define SESSION_INFO_PLAYLIST \
    (SESSION_INFO ? *(int*)(SESSION_INFO + T5_SessionInfoPlaylistOffset) : -1)
#define UI_GAMETYPE_COUNT (*(int*)T5_UiGametypeCount)
#define UI_GAMETYPE(i) (T5_UiGametypes + (i) * T5_UiGametypeSize)
#define UI_GAMETYPE_NAME(i) ((char*)UI_GAMETYPE(i))
#define UI_GAMETYPE_LOCALIZED(i) ((char*)(UI_GAMETYPE(i) + T5_UiGametypeLocalizedOffset))
#define UI_GAMETYPE_SPLITSCREEN(i) \
    (*(int*)(UI_GAMETYPE(i) + T5_UiGametypeSplitscreenOffset))
#define UI_TRAINING_GAMETYPE_COUNT (*(int*)T5_UiTrainingGametypeCount)
#define UI_TRAINING_GAMETYPE_NAME(i) \
    ((char*)(T5_UiTrainingGametypes + (i) * T5_UiGametypeSize))
#define UI_TRAINING_GAMETYPE_LOCALIZED2(i) \
    (UI_TRAINING_GAMETYPE_NAME(i) + T5_UiTrainingGametypeLocalized2Offset)
#define STRING_TABLE_COLUMNS(table) \
    (*(const int*)((uint32_t)(table) + T5_StringTableColumnsOffset))
#define STRING_TABLE_ROWS(table) \
    (*(const int*)((uint32_t)(table) + T5_StringTableRowsOffset))
#define STRING_TABLE_CELL(table, row, column)                                      \
    (*(const char**)(*(uint32_t*)((uint32_t)(table) + T5_StringTableCellsOffset) + \
                     ((row) * STRING_TABLE_COLUMNS(table) + (column)) *            \
                         T5_StringTableCellSize))
#define PARTY_MAP_RING_INDEX(party) (*(int*)((party) + T5_PartyMapRingIndexOffset))
#define PARTY_MAP_RING_ENTRY(party, i) \
    (*(uint8_t*)((party) + T5_PartyMapRingOffset + (i)))

t5nd(bool, Com_IsPublicOnlineGame, ());
t5nd(void, Playlist_SetRotationEntry, (int localClientNum, int rotationIndex));
t5nd(void, Dvar_SetInt, (dvar_s * dvar, int value));
t5nd(void, Session_SetPlaylist, (int localClientNum, int playlist));
t5nd(void, StringTable_Find, (const char* name, void** table));
t5nd(const char*, StringTable_Lookup,
     (void* table, int compareColumn, const char* value, int valueColumn));

/** Resolves the natives of this module (MP only). */
void party_map_init();
/**
 * Binds the sync to the menu Menus_OpenByName just pushed. UI thread, in the lobby.
 *
 * If the stack did not grow (menu not found, or the stack layout is wrong), the sync is
 * not armed at all, so it can never stay bound to a lobby menu. The first new entry is
 * bound, not the top: a menu the select menu's onOpen opens would sit above it. That
 * relies on Menus_OpenByName pushing the menu before running onOpen, as in CoD4
 * (unverified). The current selection counts as synced when the sync arms, so partystate
 * only goes out on a real change; arming a second menu keeps the baseline, so a change
 * made in the first is not swallowed. Without a hosted party the baseline would belong to
 * no lobby and could send partystate in the next one the player hosts.
 */
void party_map_arm_sync(void* uiContext, int openMenuCountBefore);
/**
 * Sends a changed map / gametype to the members while a bound menu is open. UI thread.
 */
void party_map_sync(void* uiContext);
void party_map_clear_sync();
/**
 * Adds the wager gametypes to the game's gametype list and, in Combat Training, all of
 * that list to the one it uses instead, before select_game_mode opens. Also corrects the
 * descriptions and icons the gametypes table has for the wager gametypes, on every open
 * because the game may load the table again.
 *
 * The game's list stops at maxnum_gametype, which leaves out the wager gametypes the
 * table has right after it. Adds the following indices like UI_LoadGametypes does, in the
 * table's order. UI_LoadGametypes may load the lists again, so this runs before every
 * open. Until it does, the lists stay extended for the game's own menus too. The Combat
 * Training list is not shortened again when the menu closes: whether the menu still reads
 * it to apply the choice is unknown. The entries added to it don't have their table index
 * there, the menu shows the right descriptions and icons anyway (seen on the console; how
 * it looks them up is unknown).
 */
void party_map_extend_gametype_list();
#ifdef SILINIUM_DEBUG
/**
 * Debug builds only: logs the gametypes table and the loaded materials and localized
 * strings that match a gametype, to see what select_game_mode shows. Only reads, but
 * without the game's lock on the assets: a zone unloaded at that moment could make it
 * read freed memory.
 */
void party_map_start_gametype_dump();
/**
 * Logs the next part of a started dump. Every frame in the lobby, on the main thread: a
 * dump started in a match waits until the return to the lobby.
 */
void party_map_run_gametype_dump();
#endif
/**
 * Keeps the session offered in its playlist after a playlist switch. Every frame.
 *
 * The game writes the session's playlist again from the playlist dvar at the match start
 * (0x20D420) and when it recreates the session, the switched one would then hide the
 * lobby from the original playlist, so it is checked every frame, in game as well.
 * Whether LobbyParty stays active and hosted during the match is unverified: while
 * loading and in game the running server stands for hosting, only without it does the
 * lobby decide that the host left.
 */
void party_map_keep_matchmaking_playlist(bool inGame);
/**
 * Forces xblive_wagermatch for a wager gametype in a private match and restores it after.
 * Every frame.
 *
 * The host forces it on the server script load already
 * (party_map_on_server_scripts_loaded), members once they are in the game. Restored after
 * the match, not before it: the host loads the scripts before it is in the game, with
 * sv_running already set. Without sv_running a load that never reached the game was
 * aborted, the forced value must not stay for the next (possibly public wager) match.
 * The check (a stringtable lookup) runs only when g_gametype differs from the last
 * checked one, not every frame. Not only once when entering the game: a member may
 * receive g_gametype after cl_ingame is set (unverified). It may then still hold the
 * previous match's gametype, a force made from it is undone once the real one arrives.
 */
void party_map_update_wager_match(bool inGame);
/**
 * Called once per server script load, before the gametype scripts run: they read
 * xblive_wagermatch at their start.
 */
void party_map_on_server_scripts_loaded();

#endif /* PARTY_MAP_H */
