#ifndef HOST_MENU_H
#define HOST_MENU_H

/**
 * @file host_menu.h
 * @brief "The Shake Package" mod menu, ported from the reconstruction of
 *        TheShakeBO1.sprx.
 *
 * Zombies only has a part of the options; what they don't need isn't initialized there.
 */

#include <cell/pad.h>
#include <stdbool.h>
#include <stdint.h>
#include <types.h>

#include "defines.h"
#include "offsets.h"
#include "t5.h"

// Game memory is accessed by raw offset.
#define CG_CLIENTINFO_BASE (*(int*)t5o(CgClientInfoBase))
#define CG_CLIENTNUM (*(int*)(CG_CLIENTINFO_BASE + t5o(CgClientNumOffset)))
// The _AT macros take a CG_CLIENTINFO_BASE that was read before.
#define CG_SNAP_AT(base) (*(int*)((base) + t5o(CgSnapOffset)))
#define CG_SNAP CG_SNAP_AT(CG_CLIENTINFO_BASE)
#define CG_CLIENT_NAME_AT(base, i) \
    ((const char*)((base) + (i) * t5o(CgClientInfoSize) + t5o(CgClientNameOffset)))
#define CG_CLIENT_NAME(i) CG_CLIENT_NAME_AT(CG_CLIENTINFO_BASE, i)
// The SNAP_ macros take a snapshot's address (CG_SNAP), zombies only.
#define SNAP_CLIENT_COUNT(snap) (*(int*)((snap) + T5_SnapClientCountOffset_ZM))
#define SNAP_CLIENTNUM(snap, i) \
    (*(int*)((snap) + T5_SnapClientsOffset_ZM + (i) * T5_SnapClientSize_ZM))
#define CG_CLIENT_CLAN(i) ((const char*)(CG_CLIENTINFO_BASE + (i) * 0x5D0 + 0x5DB50))
#define CG_CLIENT_RANK(i) \
    (*(int*)(CG_CLIENTINFO_BASE + (i) * 0x5D0 + T5_CgClientRankOffset))
#define CG_CLIENT_TEAM(cg, i) (*(int*)((cg) + (i) * 0x5D0 + T5_CgClientTeamOffset))
#define CG_CLIENT_PRESTIGE(i) \
    (*(int*)(CG_CLIENTINFO_BASE + (i) * 0x5D0 + T5_CgClientPrestigeOffset))
#define PLAYLIST_ENTRY(i) (T5_PlaylistEntries + (i) * 0x98)
#define PARTY_HOST_INDEX(party) (*(int*)((party) + t5o(PartyHostIndexOffset)))
#define PARTY_MEMBER(party, i) \
    ((party) + t5o(PartyMembersOffset) + (i) * t5o(PartyMemberSize))
#define PARTY_MEMBER_USED(party, i) (*(unsigned char*)PARTY_MEMBER(party, i) > 2)
#define PARTY_MEMBER_XUID(party, i) \
    (*(uint64_t*)(PARTY_MEMBER(party, i) + T5_PartyMemberXuidOffset))
#define PARTY_MEMBER_NAME(party, i) \
    ((const char*)(PARTY_MEMBER(party, i) + T5_PartyMemberNameOffset))
#define PARTY_MEMBER_NAME_BUFFER(party, i) \
    ((char*)(PARTY_MEMBER(party, i) + T5_PartyMemberNameOffset))
#define PARTY_MEMBER_ADDRESS_TYPE(party, i) \
    (*(int*)(PARTY_MEMBER(party, i) + T5_PartyMemberAddressTypeOffset))
#define PARTY_ADDRESS_TYPE_LOCAL 2
#define PARTY_MEMBER_CLAN(party, i) \
    ((const char*)(PARTY_MEMBER(party, i) + T5_PartyMemberClanOffset))
#define PARTY_MEMBER_CLAN_FEATURE(party, i) \
    (*(int*)(PARTY_MEMBER(party, i) + T5_PartyMemberClanFeatureOffset))
#define PARTY_MEMBER_RANK(party, i) \
    (*(int*)(PARTY_MEMBER(party, i) + T5_PartyMemberRankOffset))
#define PARTY_MEMBER_PRESTIGE(party, i) \
    (*(int*)(PARTY_MEMBER(party, i) + T5_PartyMemberPrestigeOffset))
#define PARTY_MEMBER_READY(party, i) \
    (*(uint8_t*)(PARTY_MEMBER(party, i) + T5_PartyMemberReadyOffset))
#define PARTY_BAN_NAME(i)                                      \
    ((const char*)(t5o(LobbyParty) + t5o(PartyBanListOffset) + \
                   (i) * T5_PartyBanEntrySize))
#define KEY_BINDING(key) (*(const char**)(t5o(KeyBindings) + (key) * T5_KeyBindingSize))
#define UI_OPEN_MENU_COUNT(uiContext) \
    (*(int*)((char*)(uiContext) + T5_UiOpenMenuCountOffset))
#define UI_MENU_STACK_ENTRY(uiContext, i) \
    (*(void**)((char*)(uiContext) + T5_UiMenuStackOffset + (i) * T5_UiMenuStackEntrySize))

#define G_ENTITY(clientNum) ((void*)(T5_GEntities + (clientNum) * T5_GEntitySize))
#define G_ENTITY_NUM(ent) (((int)(ent) - T5_GEntities) / T5_GEntitySize)
/** The entity's gclient_t*, 0 for entities that aren't players. */
#define ENT_CLIENT(ent) (*(int*)((char*)(ent) + T5_GEntityClientOffset))
/**
 * 0 while no server runs, but not only then: a non-host in a match has it set too (seen
 * on the console). Whether the local machine hosts is sv_running.
 */
#define SV_CLIENTS (*(int*)t5o(SvClients))
#define SV_CLIENT(i) (SV_CLIENTS + (i) * t5o(ClientSize))
#define SV_CLIENT_NUM(client) (((int)(client) - SV_CLIENTS) / t5o(ClientSize))
/** Takes a client's address in the table, like the CLIENT_ macros below. */
#define CLIENT_IN_USE(client) \
    (*(int*)((client) + T5_ClientStateOffset) >= T5_ClientStateConnected)
#define SV_CLIENT_IN_USE(i) CLIENT_IN_USE(SV_CLIENT(i))
/**
 * An active client connected over the network, the ones the game's own ping checks count.
 */
#define SV_CLIENT_REMOTE_ACTIVE(i)                                           \
    (*(int*)(SV_CLIENT(i) + T5_ClientStateOffset) == T5_ClientStateActive && \
     *(int*)(SV_CLIENT(i) + T5_ClientAddressTypeOffset) == T5_NetAddressTypeIp)
/** The host's own client, zombies only. */
#define CLIENT_LOOPBACK(client) \
    (*(int*)((client) + T5_ClientAddressTypeOffset_ZM) == T5_NetAddressTypeLoopback_ZM)
#define SV_CLIENT_LOOPBACK(i) CLIENT_LOOPBACK(SV_CLIENT(i))
/** Zombies only. */
#define CLIENT_NAME(client) ((const char*)((client) + T5_ClientNameOffset_ZM))
#define SV_CLIENT_PING(i) (*(int*)(SV_CLIENT(i) + T5_ClientPingOffset))
/**
 * The session's client table, indexed by client number. Field meanings are unverified,
 * see offsets.h.
 */
#define SESSION_CLIENT(i) (T5_SessionClients + (i) * T5_SessionClientSize)
#define SESSION_CLIENT_ACTIVE(i) (*(char*)SESSION_CLIENT(i))
#define SESSION_CLIENT_XUID(i) \
    (*(uint64_t*)(SESSION_CLIENT(i) + T5_SessionClientXuidOffset))

#define HOST_MENU_MAX_CLIENTS 18
/** Player slots of a match and a party: 18 in MP, 4 in zombies. */
#define HOST_MENU_CLIENTS t5o(PartyMaxMembers)
/** Players on one console, also the number of controllers. */
#define MAX_LOCAL_CLIENTS 4
#define LOCAL_USER(controller) (t5o(LocalUsers) + (controller) * T5_LocalUserSize)
/**
 * The first user always counts: the game only leaves them signed out for a moment, during
 * the start and a PSN sign-in (0x695940, static, unverified).
 */
#define LOCAL_USER_ACTIVE(controller) \
    ((controller) == 0 || *(int*)LOCAL_USER(controller) > 0)
/**
 * Signed in to PSN. A guest only has a copy of the first user's state from when they
 * joined (0x68D5E8), so check the first user for them.
 */
#define LOCAL_USER_PSN(controller) (*(int*)LOCAL_USER(controller) == T5_LocalUserStatePsn)
/** A split screen guest, who plays with a copy of the first user's stats. */
#define LOCAL_USER_GUEST(controller) \
    (*(uint8_t*)(LOCAL_USER(controller) + T5_LocalUserGuestOffset) != 0)

typedef unsigned short char16;  // the game's keyboard uses UTF-16 strings
typedef void (*KeyboardCallback_t)(int localClientNum, const char16* text, int length);

t5nd(void, Cbuf_AddText, (int localClientNum, const char* text));
t5nd(void, Menus_OpenByName, (int localClientNum, void* uiContext, const char* menu));
t5nd(void, R_AddCmdDrawStretchPic,
     (float x, float y, float w, float h, float s0, float t0, float s1, float t1,
      const float* color, void* material));
t5nd(void, R_AddCmdDrawText,
     (const char* text, int maxChars, void* font, float x, float y, float xScale,
      float yScale, float rotation, const float* color, int style));
t5nd(void, SV_Cmd_ArgvBuffer, (int arg, char* buffer, int bufferLength));
t5nd(int, I_stricmp, (const char* s0, const char* s1));
t5nd(void, UI_OpenKeyboard,
     (int localClientNum, const char16* title, const char16* preset, int maxLength,
      KeyboardCallback_t callback));
t5nd(void, UI_UpdateKeyboard, (int localClientNum));
t5nd(bool, Dvar_GetBool, (const char* name));
t5nd(int, R_TextHeight, (void* font));
t5nd(int, R_TextWidth, (const char* text, int maxChars, void* font));
t5nd(unsigned int, SL_GetString, (const char* str, unsigned int user, unsigned int inst));
t5nd(const char*, SL_ConvertToString, (unsigned int stringValue, unsigned int inst));
t5nd(void*, R_RegisterFont, (const char* name, int imageTrack));
t5nd(void*, Material_RegisterHandle, (const char* name, int imageTrack));
t5nd(void, Party_KickMember, (int party, int memberIndex, const char* reason));
t5nd(int, Live_IsLocalXuid, (uint64_t xuid));
t5nd(void, Party_UpdateState, (int party));
t5nd(void, Party_UpdatePlayerCountStrings, (int party));
t5nd(int, Party_GetMemberCount, (int party));
t5nd(void, Party_SetLocalReady, (int party, bool ready));
t5nd(void, Party_SendMemberState, (int party, int memberIndex));
t5nd(void, Party_BanName, (const char* name));
t5nd(int, Party_IsBanned, (const char* name));
t5nd(void, ClanTag_Format,
     (int feature, const char* clan, const char* name, const char* plain, char* out));
t5nd(void, RankIcon_Lookup, (int rank, int prestige, void** material));
t5nd(const char*, Dvar_GetString, (const char* name));
t5nd(void, Dvar_SetStringByName, (const char* name, const char* value));
t5nd(int, CL_ControllerIndexFromClientNum, (int localClientNum));
t5nd(void, GamerProfile_UpdateDvarsFromProfile, (int controller));
t5nd(void, GamerProfile_UpdateProfileFromDvars, (int controller, int a2));
/** unknown: only read in zombies, where the game passes 0. */
t5nd(void, CG_GameMessage, (int localClientNum, const char* msg, int unknown));
t5nd(bool, Sys_IsMainThread, ());
t5nd(int, CL_GetLocalClientActiveCount, ());
t5nd(void, Scr_Notify, (void* ent, unsigned int stringValue, unsigned int paramcount));
t5nd(unsigned int, FindEntityId,
     (unsigned int inst, int entnum, classNum_e classnum, unsigned int clientNum));

t5nhd(int, PadGetData, (uint32_t port, CellPadData* data));
t5nhd(int, VM_Notify,
      (unsigned int inst, unsigned int notifyListOwnerId, unsigned int stringValue,
       void* top));
t5nhd(void, Menu_PaintAll, (int localClientNum, void* uiContext));
t5nhd(void, SCR_DrawFullScreen, (int localClientNum, int view));
t5nhd(void, ClientEndFrame, (void* ent, void* a2));
t5nhd(void, ClanName_Sanitize, ());

int host_menu_init();
/** The host menu hooks are installed. */
bool host_menu_ready();
/** In a match, cl_ingame without the menu level of zombies and the campaign. */
bool host_menu_in_game();
/** Hosting a match, sv_running without that menu level's server. */
bool host_menu_server_running();
/** False in a campaign level: the campaign shares the EBOOT with zombies. */
bool host_menu_available();
/** The party struct is active. */
bool host_menu_party_active(int party);
/** The server's client slots (zombies: com_maxclients), at most HOST_MENU_MAX_CLIENTS. */
int host_menu_max_clients();
/** Both party structs are active, so the player list can switch between them. */
bool host_menu_lobby_parties_both_active();
/**
 * The party of the pregame lobby the player list shows, 0 outside a lobby.
 *
 * With both parties active LobbyParty ("Lobby") is shown unless the player switched to
 * GameParty ("Party") with Triangle (labels verified in game). The choice names a struct,
 * not the larger party, so the list doesn't change when members join one party before the
 * other. In matchmaking we can host the private party while being a client of the lobby,
 * so the shown party may not be one we host.
 */
int host_menu_lobby_view_party();
/** That party if the local player hosts it, else 0. */
int host_menu_lobby_party();
/** The party is active and the local player hosts it. */
bool host_menu_party_is_local_host(int party);
/** The dvar's string, empty if it doesn't exist. */
void host_menu_read_dvar_string(const char* name, char* out, int size);
/** Names in the game's ban list (menu and banClient bans). */
int host_menu_ban_count();
/**
 * Host side: false if the client command being run is blocked (endround from a client
 * that isn't the host). Called from the ClientCommand hook, see client_command.c.
 *
 * Blocks "mr <n> <menu> endround" from everyone except the host. The command name is
 * matched with the game's I_stricmp like ClientCommand does, so "MR" can't slip past. The
 * response is compared case-sensitively by the script, so other casings of "endround" are
 * harmless. In zombies with a lobby the host's is blocked as well and ends the game with
 * GAME OVER instead.
 */
bool host_menu_client_command_ok(int clientNum, const char* cmd);
/** Called once per server script load, after the scripts are compiled. */
void host_menu_on_server_scripts_loaded();
/**
 * Shows a message in the kill feed of the local player, in game only. Called from the
 * server thread; queued until the host has spawned, dropped while the queue is full.
 */
void host_menu_game_message(const char* format, ...);
/** Blocked attempts of a client, reported to the host with host_menu_game_message. */
typedef enum {
    HOST_MENU_REPORT_END_GAME,
    HOST_MENU_REPORT_FREEZE,
    HOST_MENU_REPORT_GODMODE_CLASS,
    HOST_MENU_REPORT_GODMODE_KILL,
    HOST_MENU_REPORT_COUNT
} HostMenuReport;
/**
 * "<name> <report text>" in the host's kill feed, at most once per client and kind every
 * few seconds. Called from the server thread, also works if host_menu_init failed. NULL
 * as name takes it from the host's cgame client info, which only holds it once the client
 * is in the game.
 */
void host_menu_report_client(int clientNum, const char* name, HostMenuReport report);
struct StatsFileProfile;
/**
 * Used by the rename and Max Players. Party_UpdateState also copies ui_mapname /
 * ui_gametype into the party before sending.
 * In a private match those are the stock map / mode selection the stock lobby menus send
 * on load anyway; in other lobbies they may not be what the party advertises, so the
 * change only shows up with the next partystate there. That xblive_privatematch marks the
 * private match on 1.13 is unverified; without the dvar nothing is sent.
 */
void host_menu_send_private_party_state(int party);
/**
 * Reads the clan tag and class names from their dvars, for Save Stats. On the UI thread.
 */
void host_menu_read_profile_names(struct StatsFileProfile* profile);

/**
 * Opens the game keyboard on the host console (callkeyboard). The entered text is sent to
 * the client's player as "keyboard_input" notify. False while another request is waiting.
 */
bool host_menu_request_keyboard(const char* title, int clientNum);
/** Called from the Change Name keyboard's callback, lets callkeyboard open again. */
void host_menu_name_keyboard_closed();
/**
 * Copies a keyboard's text to out, cut to size and always terminated. Characters outside
 * ASCII become replacement. text may be NULL if length is 0 (cancelled).
 */
void host_menu_keyboard_text(char* out, int size, const char16* text, int length,
                             char replacement);

#endif /* HOST_MENU_H */
