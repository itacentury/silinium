#ifndef OFFSETS_H
#define OFFSETS_H

// clang-format off: tables of offsets with trailing comments
// Natives functions
#define T5_Dvar_FindVar 0x4C55A0
#define T5_Dvar_FindVar_ZM 0x452AA0
#define T5_Scr_GetChecksum 0x5BA818
#define T5_Scr_GetChecksum_ZM 0x5A4248
#define T5_Scr_GetFunction 0x310FD8
#define T5_Scr_GetFunction_ZM 0x2BC3E0
#define T5_Scr_GetNumParam 0x5CB210
#define T5_Scr_GetNumParam_ZM 0x5B5088
#define T5_Scr_GetString 0x5D0D68
#define T5_Scr_GetString_ZM 0x5BBCC0
#define T5_Scr_GetInt 0x5D16C0
#define T5_Scr_GetInt_ZM 0x5BCB60
#define T5_Scr_AddInt 0x5DF2A0
#define T5_Scr_AddInt_ZM 0x5C8BF0
#define T5_Scr_AddString 0x5DE750
#define T5_Scr_AddString_ZM 0x5C8840
#define T5_Scr_LoadRawFile_FastFile 0x5AB578
#define T5_Scr_LoadRawFile_FastFile_ZM 0x595110
#define T5_Hunk_AllocateTempMemoryHigh 0x4BD4E0
#define T5_Hunk_AllocateTempMemoryHigh_ZM 0x449E98

// Patches
#define T5_Hunk_AllocateTempMemoryHigh_ErrorCheck 0x4BD584 // bgt to Com_Error on oversized allocations
#define T5_Hunk_AllocateTempMemoryHigh_ErrorCheck_ZM 0x449F3C
#define T5_Dvar_SetVariant_ReadOnlyCheck 0x4C8EC4 // flag 0x40
#define T5_Dvar_SetVariant_ReadOnlyCheck_ZM 0x45690C
#define T5_Dvar_SetVariant_WriteProtectedCheck 0x4C8ED0 // flag 0x10
#define T5_Dvar_SetVariant_WriteProtectedCheck_ZM 0x456918
#define T5_Dvar_SetVariant_CheatCheck 0x4C8EDC // beq before the cheat (0x80) check, replaced by an unconditional b
#define T5_Dvar_SetVariant_CheatCheck_ZM 0x456924
#define T5_Dvar_SetVariant_CheatCheckTarget 0x4C8D4C // TODO: describe the code at this address (per disassembly)
#define T5_Dvar_SetVariant_CheatCheckTarget_ZM 0x456794

// Host menu, names of the game functions are inferred from usage. In zombies it only has a part of the options, so what
// the others need has no _ZM define. The _ZM addresses come from matching the MP functions against the ZM EBOOT (static
// analysis, see bo1-re) and are unverified on the console unless their comment says otherwise. Confirmed on a console as a
// whole: opening, drawing (pictures, text, fonts) and controlling the menu.
#define T5_Cbuf_AddText 0x399CC8
#define T5_Cbuf_AddText_ZM 0x395BA8
#define T5_Menus_OpenByName 0x45EC08
// Open menu stack in the UI context Menu_PaintAll gets: entries of T5_UiMenuStackEntrySize at T5_UiMenuStackOffset,
// the first word is the menuDef_t* (0x465624 loads it and reads +0xB4 from it), the count at T5_UiOpenMenuCountOffset
// bounds the loop (0x4653F4, 0x46540C). 16 entries end right at the count, as in CoD4's UiContext (menuStack[16],
// openMenuCount); the names and that Menus_OpenByName pushes onto the top are taken from CoD4 (unverified).
#define T5_UiMenuStackOffset 0x14F8
#define T5_UiMenuStackEntrySize 8
#define T5_UiMenuStackMax 16
#define T5_UiOpenMenuCountOffset 0x1578
#define T5_R_AddCmdDrawStretchPic 0x751940
#define T5_R_AddCmdDrawStretchPic_ZM 0x692140
#define T5_R_AddCmdDrawText 0x754410
#define T5_R_AddCmdDrawText_ZM 0x694420
#define T5_SV_Cmd_ArgvBuffer 0x3997C8
#define T5_SV_Cmd_ArgvBuffer_ZM 0x3956B0
#define T5_I_stricmp 0x4DD8C0 // ClientCommand matches command names with it, folds only A-Z
#define T5_I_stricmp_ZM 0x46A890
#define T5_UI_OpenKeyboard 0x56A118
// Name inferred. Only called from UI_Refresh (0x432FF8), which in game (connection state 10) only runs while a menu
// catches the keys (keyCatchers & 0x10, checked at 0x1DC36C): without one the dialog is never unloaded.
#define T5_UI_UpdateKeyboard 0x56A270
// int, the keyboard's state (meanings inferred from the disassembly): UI_OpenKeyboard sets 1 only if
// cellOskDialogLoadAsync succeeded, otherwise the callback never runs. The game's sysutil callback (0x565978)
// passes the dialog's events on to 0x56A070, which sets 2 (finished) on OSKDIALOG_FINISHED and 0 on
// OSKDIALOG_UNLOADED. UI_UpdateKeyboard runs only in states 1 and 2; in state 2 it unloads the dialog, calls the
// callback with the text for result 0 and with (NULL, 0) for results 1-3 (cancel, abort, no text), not at all for
// other results, then sets 3 (unloading).
#define T5_KeyboardState 0x1B2942C
#define T5_KeyboardStateClosed 0
#define T5_KeyboardStateOpen 1
#define T5_KeyboardStateFinished 2
#define T5_Dvar_GetBool 0x4C7BF0
#define T5_Dvar_GetBool_ZM 0x455638
#define T5_R_TextHeight 0x734340
#define T5_R_TextHeight_ZM 0x6749D8
#define T5_R_TextWidth 0x734570
#define T5_R_TextWidth_ZM 0x674C08
#define T5_SL_GetString 0x5B9A28
#define T5_SL_GetString_ZM 0x5A3458
#define T5_R_RegisterFont 0x734350
#define T5_R_RegisterFont_ZM 0x6749E8
// DB_FindXAssetHeader(material, name, errorIfMissing 1, wait forever): a miss creates a default entry, only for fixed
// names.
#define T5_Material_RegisterHandle 0x7458D8
#define T5_Material_RegisterHandle_ZM 0x685C28
// (party, memberIndex, reason), name inferred. The stock kick: used by the kickPlayer UI script (0x44ADF8) and wager
// kicks. Sends "%ikicked %s" to the member, then removes every member at its netadr (guests on the same console) with
// 0x208BD8 (party, memberIndex, notify 0, reason). That loop does not skip the host's slot, so the stock kickPlayer
// refuses local XUIDs first (0x44AE80). 0x208BD8 removes the member's XUID from the linked party as well
// (LobbyParty + 0x57E0 = GameParty, set at 0x1E8B04) if we host it, for either notify value: notify 1 only sends
// "endparty <reason>" first (0x208D00), then joins the same path at 0x208D60.
#define T5_Party_KickMember 0x20DA18
#define T5_Party_KickMember_ZM 0x51A958 // removes the members with 0x5167E8
// (xuid), 1 if the XUID is one of the 4 local users' (table at 0x2000A10, stride 0x48, XUID at +0x28). Name inferred,
// whether the table only holds signed-in users is unverified.
#define T5_Live_IsLocalXuid 0x68BFC8
#define T5_Live_IsLocalXuid_ZM 0x603ED0 // table at 0x1C33E88, same layout
// (party), the xupdatepartystate command (0x1D02C0, with LobbyParty). Returns unless the party is active and the
// local player hosts it (0x1E7068), then copies ui_mapname / ui_gametype into the party (0x1EAE70 / 0x1EAE38) and
// sends partystate, which carries both to the members. Name inferred.
#define T5_Party_UpdateState 0x207770
#define T5_Party_UpdateState_ZM 0x515178
// (party) formats MENU_LOBBYPLAYERCOUNT ("count/max") from party_playerCount and party_maxplayers into the string
// dvars party_lobbyPlayerCount / party_partyPlayerCount (0x21B2B8 - 0x21B308), which the lobby menus show. Only
// Party_UpdateState (0x2077CC) and Party_SendPartyState (0x209430) call it, besides joins and leaves, so a changed
// party_maxplayers shows up only after it runs again. A party without members (T5_Party_GetMemberCount 0) sets both
// dvars to "" (0x21B478), and the game calls it for either party, so the last call decides. Name inferred.
#define T5_Party_UpdatePlayerCountStrings 0x21B278
#define T5_Party_UpdatePlayerCountStrings_ZM 0x5257F0
// (party) 0 unless the party has +0x5718 and +0x5714 set, else the members with a status above 2 (+0x11B0, stride
// 0x220). Name inferred.
#define T5_Party_GetMemberCount 0x1E6748
#define T5_Party_GetMemberCount_ZM 0x4F9928
// Members of a private match or Combat Training take the map and gametype from partystate as strings
// (Com_SessionModeIs(3) at 0x2003C8, (5) at 0x2004A8, host side 0x209678 / 0x209778). Host and members look the
// display name for party_gametype up in a list of their own (0x42D8F8), a name missing there stays the internal one: in
// Combat Training T5_UiTrainingGametypes, else a list (count 0x187501C) that 0x46B730 fills from
// maps/mp/gametypes/_gametypes.txt, not T5_UiGametypes.
// In a public online game the members ignore the strings: the host sends the 8 playlist rotation indices of the
// LobbyParty map ring (Party_SendPartyState at 0x2098FC), a member pushes them into its own ring and sets
// ui_mapname / ui_gametype from the current one (0x200880 - 0x200A14). The game's own host side is 0x1F0268.
// Traced statically, names inferred.
// The playlist number goes along: the host writes the playlist dvar as a byte before the ring (0x2098EC), the member
// sets its own playlist from it (0x200828 - 0x200838) before it resolves the ring, so a rotation index of another
// playlist works once the host switched to it. NetMsg_go (0x1F4E68) applies playlist and rotation index again at the
// match start (0x1F5338 / 0x1F5348) and copies ui_mapname / ui_gametype into party_* afterwards, which undoes a
// gametype that is not in the rotation. Traced statically, unverified on the console.
// () onlinegame && !xblive_privatematch && !xblive_basictraining && !xblive_theater, dvar reads only. Wager matches
// pass.
#define T5_Com_IsPublicOnlineGame 0x39EC58
#define T5_Com_IsPublicOnlineGame_ZM 0x39AD80 // onlinegame && !xblive_privatematch
// (localClientNum, rotationIndex) sets ui_mapname / ui_gametype (and xblive_rankedmatch, party_teambased, ...) from the
// current playlist's rotation entry. Wager matches pick the playlist by wagerCategory instead.
#define T5_Playlist_SetRotationEntry 0x440910
#define T5_PartyMapRingOffset 0x676D // 8 rotation indices (bytes)
#define T5_PartyMapRingIndexOffset 0x6778 // int, the current ring slot
#define T5_PartyMapRingSize 8
#define T5_PlaylistRotationNone 0xFF // ring entry without a map, Playlist_SetRotationEntry skips it (0x440950)
#define T5_PlaylistRotationEntries 0x1898250 // + i * 16: +0 map name, +4 gametype name (read at 0x440EDC)
#define T5_PlaylistRotationEntrySize 16
// The gametype of a rotation entry (+4) is a playlist gametype name, not the ui_gametype value: 0x440910 looks it up in
// this table (+4, I_stricmp at 0x440D20 ff., 64 entries) and sets ui_gametype to +0 of the hit (0x44104C - 0x4410A8),
// an unknown name is a Com_Error (0x440EB0). Field meanings inferred from that code, unverified.
#define T5_PlaylistGametypes 0x1897D2C
#define T5_PlaylistGametypeSize 0x14
#define T5_PlaylistGametypeMax 64
// Matchmaking session info (pointer). Searches send the searcher's playlist dvar (0x69A79C), the host offers +0x148.
// Only written by 0x68B5B8: host start (0x20D420), session creation / host migration (0x69C09C), search (0x69A788)
// and members on partystate (0x200844), so changing the playlist dvar alone leaves it. Traced statically, unverified.
#define T5_SessionInfo 0x20009EC
#define T5_SessionInfoPlaylistOffset 0x148
// (localClientNum, playlist) sets the session info's playlist (+0x148) and slot (+0x144, +0x110) and marks it for the
// next session update (+0x160). Does nothing while the dvar at 0x1FE074C is off. Inferred from code, unverified.
#define T5_Session_SetPlaylist 0x68B5B8
// (name, StringTable** out) DB_FindXAssetHeader for a stringtable (type 0x27). StringTable: +4 column count, +8 row
// count, +0xC cells of 8 bytes (+0 string), row by row.
#define T5_StringTable_Find 0x4BEE30
#define T5_StringTableColumnsOffset 0x4
#define T5_StringTableRowsOffset 0x8
#define T5_StringTableCellsOffset 0xC
#define T5_StringTableCellSize 8
// mp/gametypesTable.csv: the columns select_game_mode shows (dumped on the console). The wager gametypes have the
// descriptions of other gametypes there, hlnd and oic also materials that don't exist.
#define T5_GametypesTableDescriptionColumn 2 // key of a localized string
#define T5_GametypesTableIconColumn 3 // material name
// (table, compareColumn, value, valueColumn) the cell of the first row whose compareColumn is value, "" if there is none.
#define T5_StringTable_Lookup 0x4BED78
// The UI's gametype list (select_game_mode feeders 0x40FED0 / 0x410A98 / 0x410DD0, validatePrivateMatchGametype).
// UI_LoadGametypes (0x416398, name inferred) fills it from mp/gametypesTable.csv: count = the maxnum_gametype row,
// entry i = the row whose column 4 is i (column 0 name, column 1 localized name, column 5 "YES" = splitscreen).
// maxnum_gametype is 8, the wager gametypes follow in the table with the indices 8 - 11 (hlnd, oic, gun, shrp; seen on
// the console). Entries added after the game's own show up and can be played (seen on the console). The Combat Training
// list follows at 0x18782A8, so 32 entries fit (traced statically, unverified).
#define T5_UiGametypeCount 0x1877824
#define T5_UiGametypes 0x1877828
#define T5_UiGametypeSize 0x50
#define T5_UiGametypeMax 32
#define T5_UiGametypeNameSize 12
#define T5_UiGametypeLocalizedOffset 0xC
#define T5_UiGametypeLocalizedSize 32
#define T5_UiGametypeSplitscreenOffset 0x4C
// The list select_game_mode shows in Combat Training instead (Com_SessionModeIs(5): count 0x4106BC, text 0x40F2A0,
// selection 0x40D9B8, which sets ui_preview to the name). UI_LoadGametypes fills it from the rows after
// maxnum_basictraining_gametype. Same entries as above, plus the localized name again at +0x2C (read at 0x4352B8). It
// clears 0xA00 bytes, so 32 entries fit here too (traced statically, unverified). Added entries work here as well (seen
// on the console with 14).
#define T5_UiTrainingGametypeCount 0x18782A8
#define T5_UiTrainingGametypes 0x18782AC
#define T5_UiTrainingGametypeLocalized2Offset 0x2C
#define T5_Party_BanName 0x1E7338 // (name), adds to the ban list at LobbyParty + 0x53CC (16 x 0x24) that party joins check
                                  // (0x1E7830 at 0x2134CC), skipped for party id 1 (GameParty). One
                                  // list for both parties, cleared by the party reset 0x1F98B0
                                  // (memset at 0x1F9A48) for either party. Takes the first entry with an empty
                                  // name, in a full list the one with the smallest time, I_strncpyz(.., 0x20)
#define T5_Party_BanName_ZM 0x4FA1B0 // banClient (0x4C2948) calls it
#define T5_Party_IsBanned 0x1E7830 // (name), 1 if the name is in the ban list Party_BanName fills, 0 for a null or
                                   // empty name. r3 at the join check 0x2134CC is a 0x20 copy of the joining name,
                                   // compared case-sensitively (0x4DCF50)
#define T5_Party_IsBanned_ZM 0x4FA6A8
#define T5_PartyBanListOffset 0x53CC // on LobbyParty, 16 entries: +0x00 name (0x20), +0x20 int from 0x169528C
                                     // (a time, unverified)
#define T5_PartyBanListOffset_ZM 0x15DC
#define T5_PartyBanEntrySize 0x24
// (feature, clan, name, plain, out): for the "tagcolor" feature writes "[^%i%s^7]%s" to out, for "tagrot" the same with a
// color that changes over time, otherwise leaves out as it is. The caller fills out with the plain text first, the lobby
// list (0x222A90) passes name "" and plain "[clan]", out is 0x80 bytes.
#define T5_ClanTag_Format 0x21B560
// (rankId, prestige, Material** out): looks up mp/rankIconTable.csv (row rankId, column prestige + 1) and registers the
// material, out is 0 for the default material. Called by cgame with clientinfo + 0x38/0x3C (0x16ABA0) and by the lobby
// with the party member's rank and prestige (0x143240).
#define T5_RankIcon_Lookup 0x1DAB40

// Both are tail calls of CL_ConsolePrint (0x1AF228) with channel 2 / 3
#define T5_CG_GameMessage 0x113550 // (localClientNum, msg), in ZM a third parameter follows, 0 in the game's own calls
#define T5_CG_GameMessage_ZM 0x534C00
#define T5_Sys_IsMainThread 0x3D2CF8 // compares the current thread id with the saved one
#define T5_Sys_IsMainThread_ZM 0x3B2CF0
#define T5_Scr_Notify 0x354F08 // (ent, stringValue, paramcount), Scr_NotifyNum on ent->s.number
#define T5_GEntities 0x12AB290 // g_entities
#define T5_GEntitySize 0x2F8
// FindEntityId(inst, entnum, classnum, clientNum), name inferred from CoD4: Scr_NotifyNumInternal (0x5D34F8) calls it
// at 0x5D3678 and passes the result to VM_Notify as the owner id, skipping the notify if it is 0. Leaf function that
// looks up entnum + 0x800000 in the class map at 0xB62DD0 and never allocates (unlike Scr_GetEntityId at 0x5C2B00).
// Only used in MP, so no _ZM define; the ZM counterpart would be 0x5AFDA0 (bo1-re match, unverified).
#define T5_FindEntityId 0x5C60B8
// (clientNum, type, text): sends a server command to one client, or to all for clientNum -1. The GSC method
// setclientdvar (0x2C8E50) sends v <name> "<value>" with type 1. The client's handler (0x166010) takes any dvar name and
// creates a missing dvar (0x4CED78).
#define T5_SV_GameSendServerCommand 0x3E95F0
#define T5_ClServerId 0xD25EF0 // cl.serverId, UIScript_scriptmenuresponse (0x44BB18) sends it as "cmd mr %i %i %s"
#define T5_ClServerId_ZM 0x16F4980 // UIScript_scriptmenuresponse (0x3ED100)

#define T5_PadGetData 0x8C6A98 // import stub of cellPadGetData
#define T5_PadGetData_ZM 0x7DB9D8 // confirmed on a console
// Bindings of the first local client: pointer to the command text or 0, one entry per key number. Traced statically from
// unbind (0x1C3598) and unbindall (0x1C32E0), which index 0xD19798 + client * 0x1128 + 0x12C + key * 0x10.
#define T5_KeyBindings 0xD198C4
#define T5_KeyBindings_ZM 0xB4EB78 // unbindall (0x1758B8) indexes 0xB4EA4C the same way, the key numbers match MP; confirmed on a console
#define T5_KeyBindingSize 0x10
#define T5_KeyLeftStick 16 // BUTTON_LSTICK in the game's key names, BUTTON_RSTICK is 17
#define T5_VM_Notify 0x5CD370
#define T5_VM_Notify_ZM 0x5B7288
// unsigned int, scrVarPub[0].levelId in ZM (scrVarPub at 0x1AE9600, 0x58 per instance), the owner id of the scripts'
// "level". 0x5B5D58 allocates it with the time array and anim objects, in CoD4's order. Static analysis, unverified.
#define T5_ScrLevelId_ZM 0x1AE9620
#define T5_VarTypePrecodePos 8 // name from CoD4, type of the stack entry below a notify's parameters (0x5BD8CC, 0x5B766C in ZM)
// (localClientNum, uiContext). In a match the 2D function of each local client calls it (0xF25EC).
#define T5_Menu_PaintAll 0x465368
#define T5_Menu_PaintAll_ZM 0x407150 // called by UI_Refresh (0x3DF030) and cgame (0xD2AC0) like in MP; confirmed on a console
// (localClientNum, stereo view?) starts the frame's full screen command list (0x74ECE0) after the views of all local
// clients. The backend runs it behind them on the whole buffer (0x797B48); the lobby's menus are drawn there too. Called
// once per frame (0x1DCAEC, 0x1DCDF4). Traced statically, name inferred.
#define T5_SCR_DrawFullScreen 0x1DC4B0
#define T5_SCR_DrawFullScreen_ZM 0x179798 // command list 0x68F508, after the views (0x17A11C, 0x17A27C); confirmed on a console
#define T5_CL_GetLocalClientActiveCount 0x704D70 // () -> active local clients, more than 1 in a split screen match
#define T5_CL_GetLocalClientActiveCount_ZM 0x17E500 // same code as MP, confirmed on a console
#define T5_ClientCommand 0x2D6140
#define T5_ClientCommand_ZM 0x26CFF8
#define T5_ClientEndFrame 0x2BE130

#define T5_ForceHost_Patch 0x20EE5C // original: beq (0x4182FD0C)
#define T5_ForceHost_Patch_ZM 0x51BFEC // original: beq cr1 (0x4186FBF0), in 0x51B978
// Zombies only: a public lobby whose members are all local players never starts, whatever party_minplayers says. The
// host's lobby frame compares the member count with the local ones (0x4FF4D8), and the lobby's status text (0x5006C0)
// then always asks for 1 more player. Confirmed on a console: with the first patch a public lobby starts alone. The patch
// of the text is unverified.
#define T5_LocalOnlyLobby_Patch_ZM 0x51C3F0 // original: beq cr6 (0x419A0090)
#define T5_LocalOnlyLobbyText_Patch_ZM 0x500C60 // original: bne+ cr7 (0x40FEFE94)
#define T5_LocalOnlyLobbyText_Target_ZM 0x500AF4 // the text for party_minplayers minus the member count
// Zombies only: in SV_WakeServer the server ends an online or LAN match with EXE_TOOFEWPLAYERS once all players are
// connected and exactly one client is left. The branch skips that for any other count. Confirmed on a console in a
// public match.
#define T5_TooFewPlayers_Patch_ZM 0x4CD948 // original: bne (0x4082F948)
#define T5_TooFewPlayers_Target_ZM 0x4CD290
// In NetMsg_ready (0x5210E0), where the host turns the "<party id>ready <0/1>" of a member into the value for its ready
// byte. li r24, 1 instead takes every member as ready. Static analysis, unverified.
#define T5_NetMsgReady_Patch_ZM 0x52120C // original: srwi r24, r28, 31 (0x57980FFE)
// 0x697B20 (controller, slots) rates the console as a good host. It returns false if the Demonware NAT type is 3, if
// the allow-host byte 0x1FE0908 is clear (set by the Live init, cleared for good by SV_ServerThread when the server
// lags, which then runs hostmigration_start: 0x3F0530), if the host ratio from the stats fails (0x6ABF30, dvars
// allowHost_matchesHostedRatio / disableHost_matchesPlayedRatio), if Demonware's network isn't running (bdNet object
// [0x2762C28], state +0x9C != 2; restarting it after a sign-out sets 0) or if the bandwidth for the slots is too
// low. Party_StayHost (0x216260) runs on the host when it wins a host vote and ends the lobby with @MENU_NOGOODHOST
// if it is false. Other callers: matchmaking (0x1F7228), the own nomination (0x218274, 0x218690), 0x1EAF08. The
// patches skip the NAT, bandwidth and allow-host checks; the host ratio and the Demonware network stay. Traced
// statically, names and meanings inferred.
#define T5_Live_IsGoodHost 0x697B20
#define T5_Live_IsGoodHost_ZM 0x60E470 // same checks without the host ratio, allow-host byte 0x1C13D88
// Party_StayHost passes (*(*(party + 0) + 0x7B0), *(*(party + 0) + 0x48) + *(*(party + 0) + 0x4C)) to
// T5_Live_IsGoodHost (0x2162A0, all lwz); the own nomination adds the same two counts (0x218584). Probably the
// controller and the slot counts. The same pointer is the session T5_Party_SendMessage takes, with its +0x7B0 as the
// localClientNum, so +0x7B0 may be the local client instead. Meanings unverified.
#define T5_PartySettingsOffset 0x0 // pointer, name inferred
#define T5_PartySettingsControllerOffset 0x7B0
#define T5_PartySettingsControllerOffset_ZM 0x200 // read by Party_StayHost (0x522A14)
#define T5_PartySettingsSlotsOffset 0x48
#define T5_PartySettingsExtraSlotsOffset 0x4C
#define T5_GoodHost_NatPatch 0x697CC4 // NAT type 3 -> no good host, original: beq (0x4182FEBC)
#define T5_GoodHost_BandwidthPatch 0x697C24 // too little bandwidth -> no good host, original: bgt cr1 (0x418500A8)
// allow-host byte clear -> no good host, original: bne cr1 T5_GoodHost_AllowHostTarget (0x40860034)
#define T5_GoodHost_AllowHostPatch 0x697B7C
#define T5_GoodHost_AllowHostTarget 0x697BB0
#define T5_GoodHost_NatPatch_ZM 0x60E5CC // original: beq (0x4182FF3C)
#define T5_GoodHost_BandwidthPatch_ZM 0x60E694 // the result for too little bandwidth, original: li r9, 0 (0x39200000)
#define T5_GoodHost_AllowHostPatch_ZM 0x60E4C8 // original: beq cr1 (0x41860040)
// SV_ServerThread, public online games with sv_endGameIfISuck (default 1) only: a ring of the last 200 server frames
// (0x1703954) marks each frame with more than 2 clients where more of them are lagged out than not. Above 100 marked
// frames it clears the allow-host byte (0x68C2B8) and runs hostmigration_start, whose server handler (0x3E02C8)
// hands the match to another player in a public game (0x3F2AF8: drops the clients with EXE_MIGRATIONDROPPED, sends
// mstart; up to a migration limit per match, more than 2 clients). The patch never takes that branch. Traced
// statically.
#define T5_LagMigration_Patch 0x3F0404 // original: bgt cr4 (0x41910118)
#define T5_Bounce_Patch1 0x92838 // original: beq (0x41820084)
#define T5_Bounce_Patch2 0x92844 // original: bne cr6 (0x409A0018)

// UAV Shows Ghost (MP only): skips the specialty_gpsjammer checks of the UAV sweep on the compass enemy dots. Call
// paths, the checks left in place and the open questions: bo1-re docs/re-journal.md, "UAV Shows Ghost (MP)".
#define T5_GhostRadar_UavPatch 0xEC264 // original: bne cr1 (0x4086FB84)
#define T5_GhostRadar_UavClientsPatch 0xEB8B8 // original: bne cr7 (0x409EFF48)

// Built-in keyboards: the clan tag callback (0x3FEB30, editclanname) and the ui_keyboard callback (0x3FEFC0) the class
// names are entered with. The character check 0x46B3B0 rejects ^ { } @ % \ ; " and is also used for the email entry.
#define T5_ClanTagInvalidChars_Patch 0x3FEDE4 // character check failed -> MENU_INVALIDCHARS, original: beq cr4 (0x4192011C)
#define T5_ClanTagOffensive_Patch 0x3FEE0C // profanity check (0x227C90) passed, original: beq cr6 (0x419A009C)
#define T5_ClanTagOffensive_Target 0x3FEEA8
#define T5_ClanTagCodNotAllowed_Patch 0x3FEEC4 // "3arc"/"COD" check (0x42CE40) passed, original: beq (0x418200AC)
#define T5_ClanTagCodNotAllowed_Target 0x3FEF70
// clanName sanitizer (^ becomes a space, other characters are dropped), also run when the profile is loaded and saved.
// Takes no arguments and returns nothing, it reads the dvar and writes it back.
#define T5_ClanName_Sanitize 0x1C5B18
// Gamer profile, one per controller at 0x1B12B70 + controller * 0xDD8. It holds the clan tag (+0x27C, 5 bytes) and the
// class names (+0xC81, 10 names of 16 bytes each: the dvars customclass1-5 and prestigeclass1-5, dvar table
// 0xD24C8C; order inferred from the copy at 0x563950). The class name keyboard callback (0x3FEFC0) runs: controller =
// CL_ControllerIndexFromClientNum(localClientNum), UpdateDvarsFromProfile(controller), set the dvar,
// UpdateProfileFromDvars(controller, 1). UpdateProfileFromDvars is named by its own log string; the other two names
// and the meaning of its second argument are inferred, unverified.
#define T5_CL_ControllerIndexFromClientNum 0x39D640
#define T5_GamerProfile_UpdateDvarsFromProfile 0x563080 // also sets clanName from the profile
#define T5_GamerProfile_UpdateProfileFromDvars 0x562090
#define T5_Dvar_GetString 0x4C7370
#define T5_Dvar_GetString_ZM 0x454DB8
// (name, value): an unknown name registers a new string dvar with the value (Dvar_RegisterNew 0x4C9B98, type 7, flags
// 0x4000, at 0x4CF2D8).
#define T5_Dvar_SetStringByName 0x4CF170
#define T5_Dvar_SetStringByName_ZM 0x45BF70
#define T5_Dvar_SetInt 0x4CB970 // (dvar, value), formats "%i" and sets it; NetMsg_go sets playlist with it (0x1F5338)
#define T5_Dvar_SetInt_ZM 0x459348
#define T5_KeyboardInvalidChars_Patch 0x3FF264 // character check passed, original: bne cr1 (0x40860048)
#define T5_KeyboardInvalidChars_Target 0x3FF2AC

// Prestige (plevel) compares of the unlock checks, from a static analysis. Each is one branch on plevel < required, the
// rank compares stay. Items cover the FEATURE_PRESTIGE_CLASS_1..5 rows (create-a-class slots 6-10).
#define T5_PrestigeUnlock_ItemLocked 0x9A02C // IsItemLocked (0x99F88), original: blt (0x41800008)
#define T5_PrestigeUnlock_ItemParentLocked 0x9A180 // same check on the parent item (0x9A088), original: blt (0x41800008)
#define T5_PrestigeUnlock_ServerItemLocked 0x97F7C // BG_IsItemLocked (0x97EE8), GSC isItemLocked, original: bgt cr6 (0x41990008)
#define T5_PrestigeUnlock_WeaponOptionLocked 0x97EB8 // IsWeaponOptionLocked (0x97E28), camos etc., original: blt cr1 (0x41840008)
// GetWeaponOptionUnlockPLevel (0xBE530): the camo list compares it with PLEVEL itself (OPTION_LIST_ACTION in
// cac_weapon.menu). Takes the branch to its return 0 that private matches take, original: bne cr7 (0x409E01FC)
#define T5_PrestigeUnlock_WeaponOptionPlevel 0xBE554
// Items such as face paints: the purchase state and the purchase itself compare plevel again, IsItemLocked alone isn't enough.
#define T5_PrestigeUnlock_ItemPurchased 0x9D280 // IsItemPurchased (0x9D190), original: bgt cr7 (0x419DFF50)
#define T5_PrestigeUnlock_ItemPurchase 0xA26E4 // purchase (0xA25C8, purchaseItem / purchasecurrentitem), original: bgt cr7 (0x419D02A4)
// "Purchase N more ... to unlock this" (classified items such as face paints)
#define T5_PrestigeUnlock_ItemPurchaseClassified 0xA2970 // same function, purchased count of the group, original: bgt cr4 (0x41910018)
#define T5_PrestigeUnlock_ItemClassified 0x98678 // IsItemClassified (0x98620), original: ble cr1 (0x40850010)
#define T5_PrestigeUnlock_ClanTagLocked 0x9C484 // BG_IsClanTagFeatureLocked (0x9C310), original: ble cr6 (0x409900A4)
// Calling cards: emblem backgrounds and icons from the emblemset asset.
#define T5_PrestigeUnlock_EmblemBgLocked1 0x6DF3C // IsEmblemBackgroundLocked (0x6DC98), original: blt cr7 (0x419C0088)
#define T5_PrestigeUnlock_EmblemBgLocked2 0x6DF90 // same function, original: bgt cr6 (0x41990030)
#define T5_PrestigeUnlock_EmblemBgLockedUi 0x6D51C // background lock shown in the UI (0x6D280), original: bgt cr6 (0x4199FFB8)
#define T5_PrestigeUnlock_EmblemIconLocked 0x6CCC0 // IsEmblemIconLocked (0x6CC78), original: ble cr6 (0x40990080)
#define T5_PrestigeUnlock_EmblemIconPurchased 0x6E9F0 // IsEmblemIconPurchased (0x6E870), original: bge cr6 (0x40980038)
#define T5_PrestigeUnlock_EmblemIconPurchase 0x6EEE4 // PurchaseEmblemIcon (0x6EE88), original: bge cr6 (0x4098016C)
#define T5_PrestigeUnlock_EmblemSaveCheck 0x6EC18 // emblem check before it's saved (0x6EA70), original: bge cr1 (0x40840028)
#define T5_PrestigeUnlock_EmblemIconList1 0x6F42C // icon list flags (0x6F1A0), original: bge (0x40800054)
#define T5_PrestigeUnlock_EmblemIconList2 0x6F454 // same function, original: bge cr7 (0x409C008C)
#define T5_PrestigeUnlock_EmblemIconLockedUi 0x6F8E0 // icon lock shown in the UI (0x6F808), original: bgt cr6 (0x4199FFC4)

#define T5_PartyData 0x2023500
#define T5_CgClientInfoBase 0xC3DFB8 // pointer to cg_t, + i * 0x5D0 + 0x5DB50 = clan tag (team message popup at
                                     // 0x1727CC)
#define T5_CgClientInfoBase_ZM 0x1728220
#define T5_CgClientInfoSize 0x5D0
#define T5_CgClientInfoSize_ZM 0x47C
#define T5_CgClientNameOffset 0x5DB04 // char[], name of client 0 (clientinfo + 0xC)
#define T5_CgClientNameOffset_ZM 0xBCEB0 // char[0x20], clientinfo + 0x10, copied from clientState + 0x44 by
                                         // I_strncpyz at 0x555768 (static, unverified)
#define T5_CgClientClanSize 8 // clan tag at clientinfo + 0x5DB50: filled from the snapshot by I_strncpyz(.., 8) at
                              // 0x1698B0, copied to the scoreboard with size 8 at 0x13C738, another field at + 0x5DB58
#define T5_CgClientRankOffset 0x5DB30 // int, rankId (level - 1) at clientinfo + 0x38, copied from clientState + 0x64 at
                                      // 0x16982C, the server's gclient + 0x282C that setRank writes
#define T5_CgClientPrestigeOffset 0x5DB34 // int, clientinfo + 0x3C, from clientState + 0x68 (gclient + 0x2830)
#define T5_CgClientTeamOffset 0x5DB24 // int, clientinfo + 0x2C, compared with the local client's by the name color
                                      // 0xF95F8. 0 = free (FFA), 3 = spectator (values inferred, unverified)
#define T5_CgClientNumOffset 0x0 // cg_t.clientNum, the local player's server client slot. 0x116D30 compares it in each of the
                                 // 4 local cg_t (stride 0x6B100), 0x155F7C indexes the 0x5D0 client info array with it
#define T5_CgClientNumOffset_ZM 0x0
#define T5_CgSnapOffset 0x28 // cg_t.snap, pointer to the current snapshot_t (0 before the first one): 0x16B7C8 (likely
                            // CG_ProcessSnapshots, name guessed) reads snap->serverTime through it, nextSnap is at + 0x2C
#define T5_CgSnapOffset_ZM 0x30 // nextSnap at + 0x34, read by 0x557690
// The clients in a zombies snapshot_t: clientState_t[T5_SnapMaxClients_ZM], the client number at + 0x0. 0x554888 copies
// them to the clientinfo, where no clearing of a client who left was found (static, unverified).
#define T5_SnapClientCountOffset_ZM 0x1A34 // int
#define T5_SnapClientsOffset_ZM 0x44180
#define T5_SnapClientSize_ZM 0x80
#define T5_SnapMaxClients_ZM 32 // inferred from the next known field at + 0x45184
#define T5_SnapPingOffset 0x4 // int, snapshot_t.ping in ms, copied by CL_GetSnapshot (0x1A5A98) from the client snapshot
                              // + 0x18. Measured by the client per snapshot as in Q3 (unverified for T5)
#define T5_SnapPingOffset_ZM 0x4 // copied by CL_GetSnapshot (0x4D5058) from the client snapshot + 0x14
#define T5_LobbyParty 0xD53910 // party struct (id 0 at +0x57B8), checked by Party_IsHost (0x698490) (static, unverified),
                               // the pregame lobby (verified in game)
#define T5_LobbyParty_ZM 0x17218A8 // id at +0x19AC
#define T5_GameParty 0xD5A090 // second party struct Party_IsHost checks (id 1), set up at 0x1E8B38, the private party
                              // (verified in game)
#define T5_GameParty_ZM 0x1724228
#define T5_PartyHostIndexOffset 0x5668 // int, member index of the host. The start of a vote (0x2187F8, 0x2184F8) doesn't
                                       // write it (static)
#define T5_PartyHostIndexOffset_ZM 0x1878
#define T5_PartyMigratingOffset 0x8 // byte, a vote for a new host is running, no matter who started it. Set at 0x21856C, cleared
                                    // by the new host's partystate (0x20031C), the timeout (0x2196D0) and leaving
                                    // (0x1F9A70). The host checks it before it starts a vote (0x20F4C8). Same offset in
                                    // ZM (set at 0x523AB8). Traced statically
#define T5_PartyActiveOffset 0x5714
#define T5_PartyActiveOffset_ZM 0x1928
#define T5_PartyRunningOffset 0x5718 // int, 1 in the lobby, 0 during a match (static, unverified). A migration never
                                     // finishes while it is 0 (0x218CC4)
#define T5_PartyRunningOffset_ZM 0x192C // read by the migration frame (0x523FDC)
#define T5_PartyIsHostOffset 0x570C // int, local player is host
#define T5_PartyIsHostOffset_ZM 0x1920
#define T5_PartyWantsMigrationOffset 0x56EA // byte, the host asks for a better host before the next countdown. Set when a
                                            // lobby is created (0x20CFCC) and when a countdown is aborted (0x20F348).
                                            // Cleared when a migration ends: Party_BecomeHost (0x1EC280),
                                            // Party_MigrationFrame when the old host wins (0x219174), NetMsg_migrateto
                                            // (0x2199EC), also by 0x1E86C0. Traced statically.
#define T5_PartyWantsMigrationOffset_ZM 0x18FE // read by the host's lobby frame (0x51C3F4)
// (party) sends findbest to the members and starts the vote for a new host (0x2184F8). Callers: the host's lobby frame
// (0x20F4DC), instead of starting the countdown while T5_PartyWantsMigrationOffset is set, and the lobby start
// (0x1F1878). Each call clears all nominations (0x217188) and restarts the migration timer at +0x10 (0x218AA0).
// Traced statically, name inferred.
#define T5_Party_StartHostMigration 0x2187F8
#define T5_Party_StartHostMigration_ZM 0x523D18 // the vote start is 0x523A40
// (party, localClientNum, nominee, preferred, bandwidth, natType, flag) stores the local player's vote for a new host and
// sends it to all members ("nominee"). The receivers (0x21A3E8) take over a nominee that is better than their own,
// comparing preferred first, then natType (signed, lower wins), flag and bandwidth (signed, higher wins). The game always
// starts with preferred 0 (0x2184F8) and nominates -1 if it rates the console as a bad host (0x2185B4). natType is 1
// (open) to 3, or 0 without connection info (0x68FDA0). Traced statically, all names inferred.
#define T5_Party_SendNomination 0x2164C8
#define T5_Party_SendNomination_ZM 0x522C30 // receivers: 0x5249F0, same comparison
// (session, localClientNum, memberIndex, memberAddress, text) sends a party message ("<party id><name> <args>") to one
// member, memberAddress is its +0x74. findbest (0x218838) goes to every member with a status above 2 and an address type
// other than 2 this way. Traced statically, all names inferred.
#define T5_Party_SendMessage 0x1E13C8
#define T5_Party_SendMessage_ZM 0x4F72C8
// (party, name, localClientNum, netadr in 3 registers, msg) runs the handler of a migration message (findbest, nominee,
// ...), name includes the party id. The last of the party tables (0x1EBF08), so it gets every name the other two don't
// know, and returns 0 for one it doesn't know either. Traced statically, name inferred.
#define T5_Party_DispatchMigrationMessage 0x216368
#define T5_Party_DispatchMigrationMessage_ZM 0x522AD0 // the last of three tables (0x4FDBF0)
// (party, netadr in 3 registers) the index of the member with that address, negative if there is none. NetMsg_nominee
// finds the sender with it (0x21A5C8). Traced statically, name inferred.
#define T5_Party_FindMemberByAddress 0x1EF198
#define T5_Party_FindMemberByAddress_ZM 0x500098
// (party) the member path into a migration: run when the host is unreachable (no message for party_clientTimeout, or the
// connection to its game was lost). Only a LobbyParty in a public online game migrates, any other party ends. Kept as a
// fallback trigger for Force Host Migration if a member-initiated findbest is ignored. Traced statically, name inferred, MP-only.
#define T5_Party_HostUnreachable 0x1FA210
#define T5_PartyMembersOffset 0x11B0 // 18 members of 0x220: +0x00 status byte (slot used if > 2), +0x18 name, +0x5C clan tag
#define T5_PartyMembersOffset_ZM 0x1028 // 4 members of 0x108, the fields up to the prestige are where MP has them
#define T5_PartyMemberSize 0x220
#define T5_PartyMemberSize_ZM 0x108
#define T5_PartyMemberXuidOffset 0x10 // uint64, read by 0x208D84 and looked up in the linked party with 0x1E68E0
#define T5_PartyMaxMembers 18 // members of T5_PartyMemberSize at T5_PartyMembersOffset
#define T5_PartyMaxMembers_ZM 4
#define T5_PartyMemberNameOffset 0x18
#define T5_PartyMemberNameSize 0x20 // next field at +0x38
#define T5_PartyMemberClanOffset 0x5C // clan tag, read by the lobby list (0x222A90) and 0x21C130. T5_PartyMemberClanSize
                                      // bytes, the COD points follow at +0x64. I_strncpyz'd with 5 by NetMsg_clan
                                      // (0x212918), 4 bytes are sent
#define T5_PartyMemberClanSize 8
#define T5_PartyMemberAddressTypeOffset 0x68 // int, 2 for the local console's members (0x207D74), skipped when sending
                                             // (0x218864)
#define T5_PartyMemberAddressOffset 0x74 // uint32, passed to T5_Party_SendMessage
#define T5_PartyMemberClanFeatureOffset 0xF8 // int, clan tag feature index (mp/clantagfeatures.csv), read at 0x222AA4
// Set from the party message "rank <rankId> <prestige> <codpoints>" (sent at 0x1FB768, handled at 0x2122F0)
#define T5_PartyMemberRankOffset 0xC8 // int, rankId (level - 1)
#define T5_PartyMemberPrestigeOffset 0xCC // int
// byte, the member is ready. The host counts them against party_readyPercentRequired before the countdown (0x4F9B48 in
// ZM) and sends them in partystate. A member's console sends its own state again every 200 ms while the host's differs
// (0x50AFB4 in ZM). Traced statically.
#define T5_PartyMemberReadyOffset 0xE0
// (party, ready), body of the xpartyready command: sets the ready byte of all local members and sends it. Does nothing
// if party_readyPercentRequired is 0. Uses va(). Traced statically, name inferred.
#define T5_Party_SetLocalReady 0x1E9C10
#define T5_Party_SetLocalReady_ZM 0x4FC8C8
// (party, memberIndex), host only: marks the member as changed for everyone and sends partystate. Traced statically,
// name inferred.
#define T5_Party_SendMemberState 0x2069B8
#define T5_Party_SendMemberState_ZM 0x5131C0
// (party, ?, firstMember, targetMember, msg), writes the members from firstMember on into a partystate message until
// it's full: name with MSG_WriteString, clan tag with MSG_WriteData. Only called by the host's partystate sender
// (0x208DB0, "%ipartystate"), at 0x209404, 0x209538 and 0x2096FC.
#define T5_Party_WriteMembers 0x204820
#define T5_Party_WriteMembers_ZM 0x5128B8
// SceNpId of each local user, indexed by controller. The userinfo sends it as "npid" (online id first). Whether changing it
// while connected to a server breaks anything is untested on console.
#define T5_LocalUserNpIds 0x2000934
#define T5_LocalUserNpIds_ZM 0x1C33DB0
#define T5_LocalUserNpIdSize 0x24
// Sign-in info of each local user, indexed by controller: int state (0 signed out, 1 without PSN, 2 with PSN; checked at
// 0x68F228 before a user joins a party), name at +0x4. The userinfo builder (0x3A73C0, via 0x68BF48) sends that name as
// "name", the party copies it into the local member when it's added (0x207BD0). A guest gets the state and the name of
// the first user that has a name and isn't a guest, cut to 13 characters, with "(<controller + 1>)" behind it (0x68D5E8).
#define T5_LocalUsers 0x2000A10
#define T5_LocalUsers_ZM 0x1C33E88 // same stride and name offset (static, unverified)
#define T5_LocalUserSize 0x48
#define T5_LocalUserStatePsn 2
#define T5_LocalUserNameOffset 0x4
#define T5_LocalUserNameSize 0x24 // next field at +0x28
#define T5_LocalUserGuestOffset 0x41 // byte, set for a split screen guest (0x68D5E8), cleared by a PSN sign-in (0x693E08)
// dvar_modifiedFlags: Dvar_SetVariant ORs the flags of a changed dvar in (0x4C8788). While connected the client frame
// (0x1CDE70) sends its userinfo to the server when DVAR_USERINFO is set. It runs for all four local clients before the
// flag is cleared (0x3A44B8), so one flag covers every split screen player.
#define T5_DvarModifiedFlags 0x18F019C
#define T5_DvarModifiedFlags_ZM 0x13DF84C
#define T5_PlaylistEntries 0x18950B8 // 64 entries of 0x98: +0x00 rule string
// int, the playlist key "maxparty" (parser 0x445CD0): the largest party that may search for the playlist, read only
// through 0x43F398 (debug string "GetPlaylistMaxPartySize() = %d"). Not the lobby's player limit.
#define T5_PlaylistMaxPartyOffset 0x58
#define T5_PlaylistMax 64
// int, first rotation entry (T5_PlaylistRotationEntries) of the playlist. 0x440910 and 0x43F020 address the table
// from 0x18950A8, so these are +0x54 / +0x58 there.
#define T5_PlaylistRotationFirstOffset 0x44
// int, rotation entry count. A slot with a count is a playlist; the playlist dvar picks the n-th of them (0x43F020).
#define T5_PlaylistRotationCountOffset 0x48
// ints, the wager cost of a playlist (playlist 22, Gun Game: 10 + 0, seen on the console). Members check it when the
// partystate brings a playlist (0x200A20 -> 0x1EA320 -> 0x43F8D0) and at NetMsg_go: a cost above 0 is compared with the
// COD points of their entry (+0x64) in their own T5_GameParty (0x43CA30 -> 0x221900), reason 10 =
// MPUI_WAGERMATCH_NOT_ENOUGH_CP drops them (Com_Error). That party is not active for a member that joined through a
// normal playlist, so any cost drops them; a cost of 0 skips the check (0x43FAD8). Probably wagerentry / wagerbet
// (0x4433A0), names unverified.
#define T5_PlaylistWagerCostOffset1 0x68
#define T5_PlaylistWagerCostOffset2 0x6C
#define T5_DvarPtr_BBA19C 0xBBA19C // bool dvar, default true (probably jump_slowdownEnable)
#define T5_DvarPtr_BBA1A4 0xBBA1A4 // float dvar, default 300 (probably bg_fallDamageMaxHeight)

// Stats of the first local user. Each controller has a block of its own (0x6B1E98), which starts with the live buffer.
// A guest gets a copy of the first user's stats when they sign in (0x6ABCC0).
#define T5_LocalStatsSize 0x26694
#define T5_Stats_Base 0x208B600 // start of the live stats buffer (T5_StatsSize bytes), used 50x by the live stats code from 0x6AF784
// (controller, kind, check) -> stats buffer. Kind 0 is the live buffer, or the Combat Training one (+0x1CC47, same size
// and DDL) while xblive_basictraining is set; the menus and statWriteDDL use it. Kind 1 is always the live buffer and
// kind 5 always the Combat Training one. With check 0 it only reads that dvar and
// calls nothing, so it is safe on the module's threads; check 1 runs mismatch checks that log errors. The game fetches
// both at the sign-in (0x6BAF48) and not again for a Combat Training lobby. Static analysis only, unverified.
#define T5_LiveStats_GetStatsBuffer 0x6B1E98
// Fields as offsets from the start of a stats buffer
#define T5_Stats_CodPointsOffset 0x8CD1 // little endian
#define T5_Stats_RankXpOffset 0x90E5 // little endian, the rank follows from it
#define T5_Stats_PrestigeOffset 0x90DD
#define T5_Stats_RankOffset 0x90E1 // little endian, rank id (level - 1), what the menus show
#define T5_StatsSize 0x9968
#define T5_StatsSize_ZM 0x400 // static, unverified
#define T5_StatsDataOffset 0x28 // same in ZM
// The DDL data starts at T5_Stats_Base + 0x28, the layout is in data/mp/stats_ddl.txt
// in bo1-re. itemstats: 256 items of 671 bits from bit 4, the first 3 bits of an item
// are isproversionunlocked (then new, purchased), bits packed from the lowest one.
#define T5_Stats_ItemStatsOffset 0x2298
#define T5_Stats_ItemStatsBit 4
#define T5_Stats_ItemStatsCount 256
#define T5_Stats_ItemStatsBits 671
// Fields a menu script sets back to 0 when joining a lobby (bits from T5_Stats_Base + 0x28, see data/mp/stats_ddl.txt in bo1-re)
#define T5_Stats_CustomClassCamoBit 0x16AC // cacloadouts.customclass1.primarycamo (0x2D5 bit 4)
#define T5_Stats_PrestigeClassCamoBit 0x1C45 // cacloadouts.prestigeclass1.primarycamo (0x388 bit 5)
#define T5_Stats_ClassBits 280 // from one class to the next, 5 custom and 5 prestige classes
#define T5_Stats_SecondaryCamoBits 104 // from primarycamo to secondarycamo
#define T5_Stats_ClanTagSelectedBit 0x3B14 // clantagstats.selectedfeature (0x762 bit 4)
// (state, value string, buffer), *(int*)state = bit offset in the DDL. statWriteDDL (handler 0x6A36B8) writes with it, a
// menu script runs "statWriteDDL ... 0" for prestige camos and the clan tag color when joining a lobby.
#define T5_DDL_SetFromString 0x5E74E8
// Save/Load Stats: the buffer starts with a 0x28-byte header (bo1-re re-journal 33 and 44, static analysis only).
// +0 is a CRC-32 of the rest of the buffer, recalculated by the upload function 0x6B97D8 before every save and only
// checked on fetched buffers, so the stale one Load Stats leaves in the live header is harmless. +4 is the DDL version
// that DDL_ValidateBuffer checks, the same for every 1.13 buffer. +8 bit 0 is the dirty flag: DDL_SetInt sets it, the
// upload clears it. 0x6BC150 uploads the stats of a controller that is signed in to PSN, once both of its buffers are
// there (T5_StatsPresentOffset): the normal ones (0x6B9B70) and the Combat Training ones (0x6B9990), each only if dirty
// and with a valid CRC and DDL version (the two bytes below). That the game saves a buffer marked like this is unverified
// on the console. The other header bytes are unknown.
#define T5_StatsHeaderSize 0x28 // the DDL data follows
#define T5_Stats_DdlBit (T5_StatsHeaderSize * 8) // bit offset of the DDL data in the stats buffer
#define T5_StatsDirtyOffset 0x8
#define T5_StatsDirtyFlag 0x1
// Bytes behind each stats buffer (normal and Combat Training), the game only uploads a buffer with all of them set. The
// copy for a guest (0x6ABCC0) leaves them out, the game checks the first user's for them (0x69F128). Static analysis only.
// - CRC valid: result of the CRC check after the download (0x69F900), also set by a stats reset (0x6B2390).
// - DDL valid: set by 0x6B2640 once DDL_ValidateBuffer accepted the buffer, cleared when a download ended.
// - Present: set when a download ended (0x6B2810, 0x6BA498) or the server has no stats yet (0x6B2428, 0x6B2530, only
//   called for error 1000), where the game creates new ones. No other error was found to set it. A PSN sign-in clears
//   it (0x6B2780), so it stays 0 without one.
#define T5_StatsCrcValidOffset 0x9968
#define T5_StatsDdlValidOffset 0x996A
#define T5_StatsPresentOffset 0x996B
// Fields of the account, the console and the game's moderation, kept when stats are loaded (DDL bits from
// data/mp/stats_ddl.txt in bo1-re)
#define T5_Stats_ConnectionIdBit 0x3B1C // connectionid (0x763 bit 4), 64 bits
#define T5_Stats_ConsoleInfoBit 0x3B5C // consoleinfo (0x76B bit 4), 10 x 296 bits
#define T5_Stats_ConsoleInfoBits 2960
#define T5_Stats_FriendsListFingerprintBit 0xDBD8 // friendslistfingerprint (0x1B7B bit 0), 64 bits
#define T5_Stats_PlayerXuidBit 0x489E8 // playerxuid (0x913D bit 0), 64 bits
#define T5_Stats_StatResetNotificationBit 0x49B3C // statresetnotification (0x9367 bit 4), 64 bits
#define T5_Stats_WebTokenBit 0x4BF5E // webtoken (0x97EB bit 6), 128 bits
#define T5_Stats_IAmACheaterBit 0x1BCC // cacloadouts.iamacheater (0x379 bit 4), 1 bit
#define T5_Stats_ResetWarningDisplayedBit 0x215D // cacloadouts.resetwarningdislayed (0x42B bit 5), 1 bit
// lastconsolesave (0x7650 bit 4), 4 bits, likely the index into the 10 consoleinfo entries (unverified)
#define T5_Stats_LastConsoleSaveBit 0x3B284
#define T5_Stats_UploadBandwidthBit 0x49B7E // uploadbandwidth (0x936F bit 6), 32 bits
#define T5_Stats_PlayerStatsListBit 0x462E8 // playerstatslist (0x8C5D bit 0), 312 x 32 bits, enum globalstats_e
#define T5_Stats_PlayerStatBits 32
#define T5_Stats_PlayerStatBit(index) (T5_Stats_PlayerStatsListBit + (index) * T5_Stats_PlayerStatBits)
// globalstats_e indices of the ban, host and version entries (meaning inferred from the names, unverified)
#define T5_PlayerStat_BadHostCount 5
#define T5_PlayerStat_GametypeBan 50
#define T5_PlayerStat_MonthlyTimestamp 230
#define T5_PlayerStat_SessionBans 286
#define T5_PlayerStat_StatsVersion 287 // compared with the stats_version_check dvar
#define T5_PlayerStat_StatsBackupVersion 288
#define T5_PlayerStat_TimeWhenNextHost 300
#define T5_PlayerStat_Version 308
#define T5_PlayerStat_WeeklyTimestamp 309

// Import stubs of the game's sys_net functions (data/mp/imports.csv in bo1-re), for the webMAN notification, so the
// plugin doesn't import sys_net itself. Not called directly: notify_init resolves the functions from their import slots.
#define T5_Net_socket 0x8C62B8
#define T5_Net_socket_ZM 0x7DB1F8
#define T5_Net_connect 0x8C6130
#define T5_Net_connect_ZM 0x7DB070
#define T5_Net_send 0x8C63D0
#define T5_Net_send_ZM 0x7DB310
#define T5_Net_recv 0x8C7D68
#define T5_Net_recv_ZM 0x7DCC70
#define T5_Net_setsockopt 0x8C6210
#define T5_Net_setsockopt_ZM 0x7DB150
#define T5_Net_socketclose 0x8C6168
#define T5_Net_socketclose_ZM 0x7DB0A8

// Friends As Party (MP only)
// (localClientNum, clientNum), returns the client's byte in the party flag array at 0xD25EFC (localClientNum is not
// used). The compass (0xE9C68, compassping_squad_mp vs compassping_friendly_mp), the compass vehicles (0xE5F68) and the
// overhead / crosshair name colors (0xF7CF8, 0xF95F8) use it to pick the party color. The array is filled by 0x163418
// from the local xuids and the party members only, the friends list is not checked (static, unverified). The name
// colors only ask for teammates: 0xF95F8 after comparing the client's team with the local one (never for team 0),
// 0xF7CF8 only in its friendly-target branch (playerState flag 0x8, enemies are 0x10). The compass is not checked yet.
// 7 instructions up to its blr (addi, lis, extsw, addi, add, lbz), the first 4 are not PC-relative, so the 16 bytes
// the CTR hook replaces and its trampoline replays stay inside the function.
#define T5_CG_IsPartyMember 0x111D20
// The game's friends list of local client 0 (the next local client follows at + 0x6728), rebuilt by 0x673798 on the
// main thread from sceNpBasic and sorted. The friends menu feeders (0x674608, 0x674278) read it. It holds friends only
// (one entry per sceNpBasicGetFriendListEntryCount, no pending requests). Entry: +0x0 presence state from
// sceNpBasicGetFriendPresenceByIndex2 (0 offline, 1 out of context, 2 in context), +0x4 SceNpId, +0x28 xuid (0x673C28
// looks entries up by it for xshowgamercard), +0x30 online id. Static, unverified.
#define T5_FriendList 0x1F60AB0
// (localClientNum) Rebuilds T5_FriendList. The game calls it every frame from 0x695940 (Com_Frame) only while
// menu_friends, menu_players, menu_xboxLiveParty or menu_playercard is open (0x699750), otherwise only from one case of
// the state machine at 0x2002788, so the list may be empty in a match; Friends As Party rebuilds it at match start
// (name inferred, static, unverified).
#define T5_LiveFriends_Rebuild 0x673798
#define T5_FriendListCount 0x1F671D0 // uint32_t
#define T5_FriendListMax 100 // 0x6720 bytes of entries before the count
#define T5_FriendEntrySize 0x108
#define T5_FriendEntryXuidOffset 0x28 // uint64_t
// The session's client table, indexed by client number: +0x0 active byte, +0x8 xuid. 0x163418 fills the party flags
// that CG_IsPartyMember reads from it (static, unverified).
#define T5_SessionClients 0x2023558
#define T5_SessionClientSize 0x30
#define T5_SessionClientXuidOffset 0x8 // uint64_t

// Variable Zoom (MP only, see bo1-re). The zoom level of a variable zoom weapon lives in the playerState, which the
// spawn clears. PM_UpdateVariableZoom(pm) runs in Pmove (only caller 0xB7AC0, on the server and for the cgame
// prediction): ps = *(pm + 0), zoom button bit 0x20000000 in pm + 0x8, 40 ms debounce at ps + 0x5A0 / 0x5A4. With
// cg_useWeaponBasedVariableZoom (MP default 1) it cycles the current weapon's heldWeapons slot level (0..2), otherwise
// a counter at ps + 0x59C (not handled). 0xD2FC0 picks adsZoomFov1/2/3 by that level. Names inferred (unverified).
#define T5_PM_UpdateVariableZoom 0xAD7E0
// (ps, weaponIndex, ?, ?), called by PlayerCmd_giveweapon (0x2D3878), which the loadout GSC uses after each spawn,
// and by the item pickup paths (0x2E6F58, 0x2E9680)
#define T5_G_GivePlayerWeapon 0x377208
// (levelTime, randomSeed, restart, registerDvars, loadGame), likely per bo1-re (registerDvars != 0 calls G_RegisterDvars). The only caller (0x3E8AC0)
// passes a fifth argument in r7: != 0 branches to 0x300DC8, likely the savegame load (name inferred, unverified), so a
// hook must pass it through or the map start fails with "unable to read game data". That map_restart passes
// restart != 0 is unverified
#define T5_G_InitGame 0x2EEC80
#define T5_LevelClients 0x1213800 // level (confirmed), level.clients at +0x0 is a pointer to gclient_t[] (playerState at +0x0)
#define T5_GClientSize 0x2A38
#define T5_PsWeaponOffset 0x144 // unsigned short, current weapon index
#define T5_PsHeldWeaponsOffset 0x1D8
#define T5_HeldWeaponSize 0x1C
#define T5_HeldWeaponCount 15
#define T5_HeldWeaponIndexOffset 0x0 // int
#define T5_HeldWeaponZoomOffset 0x10 // int, 0..2
// bg_weaponDefs, WeaponVariantDef*[] by weapon index, BG_GetWeaponDef (0xC0A98) reads [i][2] (likely per bo1-re)
#define T5_BgWeaponDefs 0xBD877C

// Anti-Freeze. The addresses and facts in the comments are MP's; zombies has the same code and layouts where there is no
// _ZM value (static, unverified).
// (localClientNum, serverCommandNumber), tokenizes the reliable server command and returns 0 if CG_ServerCommand
// (0x164BB8) shouldn't run it. Called by CG_ExecuteNewServerCommands (0x166DF0) for each new command.
#define T5_CL_CGameNeedsServerCommand 0x1A6F00
#define T5_CL_CGameNeedsServerCommand_ZM 0x4D6048
#define T5_ClientConnection 0xD223C8 // pointer, + localClientNum * T5_ClientConnectionSize
#define T5_ClientConnection_ZM 0x16F0EEC
#define T5_ClientConnectionSize 0x35890
#define T5_ClientConnectionSize_ZM 0x31608
#define T5_ServerCommandSequenceOffset 0x4348 // int, last received reliable command
#define T5_ServerCommandSequenceOffset_ZM 0x10140
#define T5_LastExecutedServerCommandOffset 0x434C // int, set by CL_CGameNeedsServerCommand
#define T5_LastExecutedServerCommandOffset_ZM 0x10144
#define T5_ServerCommandsOffset 0x4350 // T5_MaxReliableCommands commands of T5_ServerCommandSize chars
#define T5_ServerCommandsOffset_ZM 0x10148
#define T5_MaxReliableCommands 128
#define T5_ServerCommandSize 0x400
#define T5_ServerCommandSize_ZM 0x200
#define T5_MaxConfigstrings 0xAC2 // "d <index> <value>": CL_CGameNeedsServerCommand calls Com_Error above 0xAC1
#define T5_MaxConfigstrings_ZM 0xC4D
// ZM's CG_ServerCommand is 0x12AEB8. Its "d" is a list of "<hex index> <hex length> <text>". Long ones come in pieces ("x",
// "y", "z"), so a server command there can't be shortened without breaking the lengths.
#define T5_BigConfigstring 0xCF7FD0 // char[T5_BigConfigstringSize], where "x", "y" and "z" put a long "d" together
#define T5_BigConfigstring_ZM 0x16EB148
#define T5_BigConfigstringSize 0x4000
// Limits of ZM server commands, from the code that handles them (static, unverified)
#define T5_CgMaxClients_ZM 4 // "?"
#define T5_MaxGentities_ZM 0x400 // "="
#define T5_LeaderboardCount_ZM 33 // "7", ids at 0x8492E0
#define T5_LeaderboardMaxValues_ZM 10 // "7", int array on the stack of 0x601630
#define T5_DvarPtr_com_maxclients_ZM 0x1210B08 // "^"
// (localClientNum?, msg_t* msg), OOB handler for "v" (0x1E1780), "vt" (0x1E04E8) and "relay", called by
// CL_ConnectionlessPacket (0x1CC320) at 0x1CC3C0 with the packet tokenized in T5_CmdArgsSlot. "relay <n>" uses
// strtol(argv1) unchecked as party member index (party + 0x1210 + n * 0x220, then 0x1E13C8 reads
// 0x2023500 + 0x3C0 + n * 0x38), "v" and "vt" check theirs (<= 0x11). Returns 1 if handled. Name and first parameter
// inferred.
#define T5_CL_RelayPacket 0x1CB160
#define T5_CL_RelayPacket_ZM 0x4E7540
// (netchan_t* chan, msg_t* msg), Netchan_Process (name inferred from CoD4): the server (0x3EFA24) and the client
// (0x1CD7B8) pass every sequenced packet through it, 0 drops the packet. It reads the sequence (4 bytes, the server's
// netchan, sock 4, then a 2 byte qport), from byte 0: MSG_BeginReading runs first (0x3C7CB0 / 0x3C7D94, confirmed).
// Bit 31 set and bit 29 (ack) clear is a fragment, bit 30 asks for an ack and still copies; the low 29 bits are the
// sequence. Then the index and the index of the last fragment (bytes, the completion loop at 0x3C7ED0 needs bits
// 0..last), fragment size and length (signed shorts). The bit for index is set in a 128-bit received mask (+0xD0, 4
// words) for any index 0..255, and 0x3C839C copies length bytes from msg data + readcount to fragmentBuffer +
// index * fragment size (the fragment's own index and size) without any check, a negative length copies ~4 GB and
// crashes the console.
// The total (+0x2C) only grows for a fragment whose bit was clear; a fragment older than +0x28 is copied into the newer
// message (no reset). Total and mask are reset together: for a sequence newer than +0x28 (0x3C7E78), after the
// reassembly (0x3C81CC) and by a fragmented Netchan_Transmit (0x3C8928), the mask also holds the acks of the own
// fragments. The ack path (bit 29, 0x3C80F4) ORs four mask words from the packet into +0xD0, no index. The reassembly
// (0x3C8188) checks total <= maxsize and writes the sequence and total bytes, 4 + total bytes.
// The game's sender (0x3C69D8) uses fragments of 0x4CE bytes and an outgoing buffer as big as the receiver's
// fragment buffer. Layouts inferred from Netchan_Setup (0x3C67D8) and the MSG_Read* functions (0x3AFEC8 reads a byte
// past cursize from splitData, until cursize + splitSize). The server's fragment buffer has 0x800 bytes, the client's
// 0x10000. The server's netchan is at +0x10 of its client_t (0x3EFA18).
#define T5_Netchan_Process 0x3C7C18
#define T5_Netchan_Process_ZM 0x56FCA0
#define T5_NetchanSockOffset 0x04
#define T5_NetchanSockServer 4
#define T5_NetchanSequenceMask 0x1FFFFFFF
#define T5_NetchanFragmentSequenceOffset 0x28
#define T5_NetchanFragmentTotalOffset 0x2C
#define T5_NetchanFragmentBufferSizeOffset 0x34
#define T5_NetchanFragmentMaskOffset 0xD0
#define T5_NetchanMaxFragments 128
#define T5_ClientNetchanOffset 0x10
#define T5_ClientNetchanOffset_ZM 0x14
#define T5_MsgDataOffset 0x08
#define T5_MsgSplitDataOffset 0x0C
#define T5_MsgMaxsizeOffset 0x10
#define T5_MsgCursizeOffset 0x14
#define T5_MsgSplitSizeOffset 0x18
// *(int*)0xBD8778 + 1. BG_GetWeaponDef (0xC0A98) indexes 0xBD877C unchecked, also for the server commands "C" (0x165A4C)
// and "a" (0x165C54, through 0x198330).
#define T5_BG_GetNumWeapons 0xC0A68
#define T5_BG_GetNumWeapons_ZM 0xA4938
// uint16_t[T5_DynEntDrawTypes], dynamic entities per draw type (0x293AD8 reads it). These belong to the client lists;
// two more counts, probably the server's, seem to follow (unverified, inferred from the gap to 0x1455C88). The server command
// "j <id> <drawType> <6 floats>" (0x165C5C) indexes the lists at 0x1455C88 and 0x1455C98 with both numbers unchecked in
// 0x28BCA8, the id as 16 bits, and writes to the entry. The floats (position, direction) reach the physics impulse in
// 0x542988 unchecked. Names inferred from the code.
#define T5_DynEntCounts 0x1455C7E
#define T5_DynEntCounts_ZM 0x11ED8FE
#define T5_DynEntDrawTypes 2
// The client side tokenizer. CL_CGameNeedsServerCommand tokenizes with Cmd_TokenizeString, "d" ends it and tokenizes
// again with Cmd_TokenizeStringWithLimit(text, 3). CG_ExecuteNewServerCommands ends it only when 1 was returned.
#define T5_Cmd_TokenizeString 0x39B538
#define T5_Cmd_TokenizeString_ZM 0x397418
#define T5_Cmd_TokenizeStringWithLimit 0x39B828
#define T5_Cmd_TokenizeStringWithLimit_ZM 0x397708
#define T5_Cmd_EndTokenizedString 0x39A150
#define T5_Cmd_EndTokenizedString_ZM 0x396F08
// CmdArgs layout of both tokenizers (T5_CmdArgsSlot, T5_SvCmdArgs): +0x00 nesting, argc[nesting] at
// T5_CmdArgsArgcOffset, argv[nesting] at T5_CmdArgsArgvOffset.
#define T5_CmdArgsArgcOffset 0x84
#define T5_CmdArgsArgvOffset 0xA4
// (index), thread local values. T5_CmdArgsSlot is the client side CmdArgs.
#define T5_Sys_GetValue 0x3D2C40
#define T5_Sys_GetValue_ZM 0x3B2C30
#define T5_CmdArgsSlot 4
#define T5_game_strtol 0x44824 // the game's strtol, CG_ServerCommand and "d" read argv1 with (argv1, NULL, 10)
#define T5_game_strtol_ZM 0x44850
#define T5_game_atof 0x43D48 // the game's atof, CG_ServerCommand reads the floats of "j" with (argv, NULL, 0)
#define T5_game_atof_ZM 0x43D74
// Every 2D text draw (R_AddCmdDrawText and the *WithEffects variants) copies its text into the render command here.
#define T5_AddBaseDrawTextCmd 0x7538E8
#define T5_AddBaseDrawTextCmd_ZM 0x693BB8
// (textPool, poolSize, firstChar, charCount, font, x, y, xScale, yScale, color, style), the other builder of the same
// draw-text command (id 16): copies charCount bytes of a ring buffer from firstChar on. Only called by three wrappers
// (0x753610, 0x753768, 0x753860) from the console's message windows. Name and prototype inferred from CoD4 and the
// register use.
#define T5_R_AddCmdDrawConsoleText 0x7533C0
#define T5_R_AddCmdDrawConsoleText_ZM 0x693690
// sv_cmd_args, the CmdArgs read by SV_Cmd_ArgvBuffer. SV_Cmd_Argc is inlined, there is no function to call.
#define T5_SvCmdArgs 0x1461F74
#define T5_SvCmdArgs_ZM 0x11F9FF4
// (client_t* cl), copies name and clanAbbrev from the userinfo at T5_ClientUserinfoOffset into the client_t. Called on
// connect and for each "userinfo" from the client.
#define T5_SV_UserinfoChanged 0x3E49D0
#define T5_SV_UserinfoChanged_ZM 0x4C03D8
// (index, buffer, size), the only way the game (ClientUserinfoChanged 0x2C2AE8, ClientConnect 0x2C2FB8) reads userinfo.
// 0x3E5EF8 calls ClientUserinfoChanged before SV_UserinfoChanged.
#define T5_SV_GetUserinfo 0x3EAB20
#define T5_SV_GetUserinfo_ZM 0x4C5060
#define T5_ClientUserinfoOffset 0x720 // char[], userinfo string in client_t
// client_t *, the client array (svs.clients, svs 0x1695280 + 0x1C) with stride T5_ClientSize. 0 while no server runs
// (zeroed at 0x3EAA0C on shutdown), yet set for a non-host in a match too (seen on the console, where is unknown).
#define T5_SvClients 0x169529C
#define T5_SvClients_ZM 0x15F221C
#define T5_ClientSize 0x651C8
#define T5_ClientSize_ZM 0x3DDC0
// (XZoneInfo* zones, count, sync), XZoneInfo = {name, allocFlags, freeFlags}. Every zone load and unload goes through it:
// Cmd_loadzone_f (0x266018) via 0x265F60, and the level / UI code (e.g. 0x3A3298 frees with {NULL, 0, 0x40}). The
// unload runs on the calling thread, before the load is handed off: a loop over the loaded zones calls the zone free
// 0x25E2C8 (no other caller) for each zone matching freeFlags, under critical section 68. Only then are the names
// queued and the DB thread signaled (0x3D4410, 0x3D3FD8, 0x3D6388, no other caller). sync only selects the wait at
// the end, the DB thread only loads. Names inferred from the code; quit exits the process.
#define T5_DB_LoadXAssets 0x2615C0
#define T5_DB_LoadXAssets_ZM 0x1B31B8
// DB_FindXAssetHeader (0x2601A0, not called): a miss waits while a zone loads, then links a default entry under the
// name (0x25E918), Com_Error once the entry pool is full. The anti-freeze reads the hash table itself instead.
#define T5_XAssetHashTable 0xF3E97C // uint16_t[T5_XAssetHashTableSize] entry indices, 0 ends a chain
#define T5_XAssetHashTable_ZM 0xCD737C
#define T5_XAssetHashTableSize 30000
#define T5_XAssetHashTableSize_ZM 25000
// 16-byte entries: type, header, zoneIndex (u8), inuse (u8), nextHash (u16), nextOverride (u16). Layout from the
// lookup code, field names inferred from the IW engine (unverified).
#define T5_XAssetEntryPool 0xEC8C74
#define T5_XAssetEntryPool_ZM 0xC74EF4
#define T5_XAssetEntrySize 0x10
#define T5_XAssetEntryPoolSize 30000 // entries, index 0 is never used (DB_LoadXAssets builds the free list from 1, 0x26183c)
#define T5_XAssetEntryPoolSize_ZM 25000
#define T5_XAssetEntryTypeOffset 0x0
#define T5_XAssetEntryHeaderOffset 0x4
#define T5_XAssetEntryNextHashOffset 0xA
#define T5_AssetTypeMaterial 6 // Material: +0 name
#define T5_AssetTypeLocalize 0x19 // LocalizeEntry: +0 value (read at 0x3FD4A8), +4 key (from the IW engine)
// (const dvar_t* dvar, DvarValue value), value by value in r4/r5. Dvar_ValueToString is likely per bo1-re. A string
// dvar (type 7, 0x4C4758) returns va("%s", value.string): a garbage pointer there crashed a host in strlen, reached
// from a menu expression function (0x49E280, dvarInt inferred from its code) via 0x4C4880 (a tail call,
// Dvar_DisplayableValue inferred). Which dvar it was and how it got the pointer is unknown, a saved register pointed to
// pool entry 1811 (bo1-re journal 67).
#define T5_Dvar_ValueToString 0x4C45D0
#define T5_Dvar_ValueToString_ZM 0x451D50
// (dvar_t* dvar, DvarValue value, source), value by value in r4/r5, likely per bo1-re. Every setter ends here.
// The first 4 instructions (cmpwi, mflr, stdu, std) are not PC-relative and no direct branch enters behind the first
// one, so the CTR hook can replace them and its trampoline replay them. Five small setters (0x4C9278, 0x4C98C0,
// 0x4C9950, 0x4CB6D0, 0x4CB760) reach it with a tail call: called from the module, directly, through a trampoline or at
// the end of a chain of tail calls, they would break r2 (see docs/code-style.md). Traced in the disassembly from the
// entry of every native and hooked function the module declares: none gets here that way, Dvar_SetInt and
// Dvar_SetStringByName use bl. The same was traced for ZM. Check that before adding another native or hook.
#define T5_Dvar_SetVariant 0x4C8570
#define T5_Dvar_SetVariant_ZM 0x455FB8
#define T5_DvarPtr_r_stereo3DOn 0x22A97F8 // bool dvar, the game's 3D option, archived; 0 until the renderer registered its dvars
#define T5_DvarPtr_r_stereo3DOn_ZM 0x1CA2468
#define T5_DvarPtr_sv_running_ZM 0x1210B64 // bool dvar, also set in the menus (map frontend); 0 until registered (0x39BED8)
#define T5_DvarPtr_r_stereo3DMode 0x22A97FC // int dvar, 0..1, 0 until the renderer registered its dvars
#define T5_DvarPtr_r_stereo3DMode_ZM 0x1CA246C
// int, height of the renderer's scene (name inferred), only written when the renderer starts (0x739274): 0x21C if
// r_stereo3DMode was 1 then, else 0x260
#define T5_RendererSceneHeight 0x22C7794
#define T5_RendererSceneHeight_ZM 0x1CC0414
#define T5_RendererSceneHeight2D 0x260
#define T5_RendererSceneHeight3D 0x21C
// int, connection state of local client 0 (the next one follows at + 0x1058): 7 from the server's connect response
// (0x1CCB30) while the gamestate is parsed, 8 while loading (0x1CD8B4), 10 in game, lower without a server (names
// inferred from usage)
#define T5_ClientConnectionState 0xD1E264
#define T5_ClientConnectionState_ZM 0x16F0988
#define T5_ClientConnectionStateConnected 7
#define T5_DvarPool 0x18F01B0 // s_dvarPool, dvar_s[T5_DvarPoolSize]
#define T5_DvarPool_ZM 0x13DF860
#define T5_DvarPoolSize 4096
#define T5_DvarSize 0x70

// Client stats on the host (MP only, see docs/mp/05-network.md in bo1-re). SV_ReceiveStats handles the OOB "stats"
// packets: chunk i of 0x4C6 bytes goes to client + T5_ClientStatsOffset + i * 0x4C6 (client_t at T5_SvClients) and
// sets bit i of the mask. getdstat reads the buffer only once the mask is complete.
#define T5_SV_ReceiveStats 0x3E2828
// int at client_t + 0: SV_DropClient stores 1 (0x3E4224) or 0 (0x3E45C4), SV_GetClientStatInt reads stats only
// above 1. The names of the individual states above 1 are unverified.
#define T5_ClientStateOffset 0x0
#define T5_ClientStateConnected 2 // lowest state of a connected client
// The ping calculation (Q3's SV_CalcPings, inlined in SV_Frame 0x3EFD68 at 0x3EFEC4): for clients in state 5 it averages
// the acked frame times into an int at T5_ClientPingOffset (ms, capped at 999), other clients get 999. The
// sv_maxHappyPingTime check right after it only counts clients whose address type (int at T5_ClientAddressTypeOffset)
// is 4. Names inferred from Q3 / CoD4: state 5 = CS_ACTIVE, type 4 = NA_IP (a remote client; unverified).
#define T5_ClientStateActive 5
#define T5_ClientPingOffset 0x49CD0
#define T5_ClientAddressTypeOffset 0x20
#define T5_ClientAddressTypeOffset_ZM 0x24
#define T5_NetAddressTypeLoopback_ZM 2 // the host's own client, clientkick (0x4BD848) refuses to kick it
#define T5_ClientNameOffset_ZM 0x11378 // char[], the name banClient (0x4C2948) bans
#define T5_NetAddressTypeIp 4
// 0x9968 bytes, 32 full chunks of 0x4C6 and a partial 33rd. Same layout as T5_Stats_Base, no checksum over the data.
#define T5_ClientStatsOffset 0x5A4F8
#define T5_ClientStatsMaskOffset 0x651B8 // uint64_t, received chunks
// 33 chunks. SV_GetClientStatInt (0x3E2700) requires the mask to equal this exactly (cmpd at 0x3E2754). The mask
// can't get more bits: SV_ReceiveStats drops a chunk index above 0x20 (cmplwi at 0x3E2A78) and sets only bit index.
#define T5_ClientStatsMaskComplete 0x1FFFFFFFFull
// Godmode classes (Sakura Class Editor) set cacloadouts.<class>.body to 0x72. The class script only asserts the
// range, and level.tbl_armor holds the statsTable rows of group body and head, so tbl_armor[0x72] is probably a
// head reference instead of a body, for which _armor.gsc has no functions (inferred from the PC _class.gsc, not
// confirmed which row 0x72 is). The head field is not checked: custom classes get the default head, and Sakura's
// primary writes leave it at 0x01.
#define T5_Stats_CustomClassBodyBit 0x164C // cacloadouts.customclass1.body (0x2C9 bit 4)
#define T5_Stats_PrestigeClassBodyBit 0x1BE5 // cacloadouts.prestigeclass1.body (0x37C bit 5)
#define T5_Stats_BodyItemBits 8
// Body item ids: the statsTable rows of group "body" (stock PC raw mp/statsTable.csv, assumed identical on PS3).
// 0x61 is armor_null, which _armor.gsc replaces with standard_mp, so only 0x62-0x66 are real bodies.
#define T5_BodyItemFirst 0x62 // standard_mp (Lightweight)
#define T5_BodyItemLast 0x66 // hardened_mp (Hardline)
#define T5_BodyItemDefault 0x62 // standard_mp, the body of every class in the 11 dumps
// Killing a player like the GSC builtin suicide() does (PlayerCmd_suicide 0x2CA338): it clears flags & 3, zeroes the
// health of the entity and the client, then calls player_die(ent, ent, ent, 100000, 13, 0, NULL, 0, 0). The field names
// are inferred from that function and the IW engines (unverified).
#define T5_player_die 0x2D85E0 // (self, inflictor, attacker, damage, meansOfDeath, weapon, dir, hitLoc, psTimeOffset)
#define T5_GEntityClientOffset 0x144 // gclient_t*, 0 for entities that aren't players
#define T5_GEntityFlagsOffset 0x174
#define T5_GEntityGodmodeFlags 0x3 // FL_GODMODE | FL_DEMI_GODMODE in the IW engines (unverified)
#define T5_GEntityHealthOffset 0x194
#define T5_GClientHealthOffset 0x1C4 // probably ps.stats[STAT_HEALTH] (unverified)
#define T5_ModSuicide 13 // meansOfDeath PlayerCmd_suicide passes
#define T5_SuicideDamage 100000
// player_die returns with health 1 instead of killing when the player has no server DObj (0x2D86C8 -> 0x2D8AA8). A
// godmode class never gets its setModel, so the player is invisible and can't die. Names from the IW engines (unverified).
#define T5_Com_GetServerDObj 0x3A55E8 // (entnum) -> DObj*, 0 without a model: 1024 shorts at 0x157D61C index a pool
                                      // of 3072 DObjs of 0x7C at 0x151C9F0 (cleared at 0x3A56B0)
// The DObj of a player is only built in a later server frame: setmodel's G_DObjUpdate (0x373DA0) returns for clients,
// the frame code copies the model name into the clientinfo (0x2B9810), frees the DObj when it changed (0x36F880) and
// BG_UpdatePlayerDObj (0x5A390) creates it again through the bgs callback 0x2EC160 (unverified).
#define T5_GEntityModelOffset 0x15C // uint16_t model index, G_SetModel (0x3701D8) stores G_ModelIndex(name) there
// _class.gsc cac_getdata() reads the classes from the stats only once per connection, guarded by self.cac_initialized,
// so a class fixed after the first spawn needs that field removed.
// Script variable functions (script_fields.h), names and argument order
// from CoD4's scr_variable with the T5 instance first (unverified): both hash (name + parentId) % 0xFFFD + 1 into the
// variable list *(0x1E8B100 + inst * 0x80) and walk the chain comparing status >> 8 with the name. The returned id
// indexes the server entries at list + (0x6000 + id) * 0x10.
#define T5_FindVariable 0x5BD240 // (inst, parentId, name) -> variable id, 0 if there is none; 62 callers
// (inst, parentId, name): no check whether the variable exists, a missing one goes on with index 0, so only call it
// after FindVariable found it. Makes the variable external (0x5BF060) and frees it with its value (tail call 0x5BE608).
#define T5_RemoveVariable 0x5BF908
// Variable entries as FindVariable and FreeValue (0x5BE608) read them: status at +8, its low 5 bits are the type
// (clrlwi at 0x5BE688), the value at +4. The child offset 0x6000 is the server instance's, the client instance uses
// another. Undefined is type 0, as isdefined (0x30AB20) treats it. FreeValue passes the value of types 2 and 3 to
// 0x5B7FD8 (probably SL_RemoveRefToString), so they hold a string id: VAR_STRING and VAR_ISTRING as in CoD4. Names
// from CoD4's scrVarGlob (unverified).
#define T5_ScrVarGlob 0x1E8B100 // VariableValueInternal* per instance
#define T5_ScrVarGlobStride 0x80
#define T5_VariableChildBegin 0x6000
#define T5_VariableSize 0x10
#define T5_VariableValueOffset 0x4
#define T5_VariableStatusOffset 0x8
#define T5_VariableTypeMask 0x1F
#define T5_VarString 2
// Object fields are keyed by canonical strings (as in CoD4), the 16-bit names VM_Execute reads from the bytecode.
// The compiler gets them from SL_TransferToCanonicalString(inst, sv) and stores the result in the bytecode (callers
// such as 0x5977D0, 0x5A30A8): it moves the string's ref to user 2 (0x5B7310), then returns the ushort
// canonicalStrings[sv] at 0x1BE8870 + 0x1C + 2 * (inst * 0x1081C + sv), or a new id from the counter at
// 0x1E8B200 + inst * 0x58 + 4. Scr_BeginLoadScripts clears the table (memset at 0x5A9628). The user 2 strings seem to
// be freed after the load (CoD4's SL_ShutdownSystem(2)), so a lookup by name afterwards (SL_GetCanonicalString
// 0x5A9700) creates a new id instead. Names from CoD4 (unverified).
#define T5_SL_TransferToCanonicalString 0x5A9178
#define T5_SL_ConvertToString 0x5B6D10 // (sv, inst) -> string

// Host performance
// MP only: import stub of sceNpBasicGetFriendPresenceByNpId (data/mp/imports.csv in bo1-re). Blocking, and the friends menu
// calls it per friend for every feeder query: count 0x674608, item 0x674278, item xuid 0x674050 (roles unverified),
// lookup by xuid 0x673C28, and twice per comparison in the sort comparator 0x674848 (qsort 0x41970 from 0x673798).
// Those only read the first 16 bytes of data (buffer offset 0x100); 0x684600 (friends news), 0x690D98 (game invite)
// and 0x691E90 (invite handling) call it too, through 0x673C28 (static).
#define T5_Np_GetFriendPresenceByNpId 0x8C7C18
// (unknown, msec) -> msec: copies r4 at 0x3F0744 and returns it unchanged while sv_running is off (0x3F0790). Com_Frame
// calls it once per frame (0x3A43E4) with r29, likely the frame time, and keeps the result; two client functions
// (0x1CEF40, 0x1D11A0) call it with msec 0. That it waits with SV_WaitServer for every due server tick (1000 / sv_fps) and
// starts the next one on the server thread (wake at 0x3D53D0) is unverified, as are the names (bo1-re, guess).
#define T5_SV_WakeServer 0x3F0708
#define T5_SV_WakeServer_ZM 0x4CD220 // called by Com_Frame (0x39F3E0)
// () waits until the server thread finished its frame. Also called before a server command runs on the main thread
// (Cmd_ExecuteSingleCommand 0x39C258).
#define T5_SV_WaitServer 0x3F0650
#define T5_SV_WaitServer_ZM 0x4CC698
// (localClientNum) -> the scoreboard entry of cg.clientNum (cg + clientNum * 0x5D0 + 0x5DB58, client info + 0x60), NULL
// while that client info isn't valid. Its first int is the ping the scoreboard's ping graph draws (0x140234). Name and
// layout inferred (bo1-re). The ping only updates while the scoreboard is open (stays 0 otherwise, seen on console).
#define T5_CG_GetLocalClientScore 0x13D1D8
#define T5_ScorePingOffset 0x0
// German region lock, ZM only. The boot function 0x372E68 (called from main at 0x37A34C) looks up the title ID in the
// table at 0xA36808 (stride 0x14), sets the protocol version to 0x440 and then to 0xC40 (0x37313C) if the entry's flag
// (+0x10) is set, which only BLES01033 has. Read by, among others, the session search (0x611DEC), the hosted session
// (0x613328, 0x6135E4), its refresh (0x603148, also called at the map start 0x4C7F38), NetMsg_joinParty (0x51F35C), the
// client's connect string (0x4E3CD8) and SV_DirectConnect (0x4C0CA4), which all use the live value. MP doesn't read the
// flag. Name inferred. The playlist version (0x139148C, name inferred) is a second join check, but doesn't keep the
// German version apart from the others (confirmed online on a console).
#define T5_NetProtocol_ZM 0xA5BEC8
// Voice chat and video recording removal. Call chains, the other flag writers, why recording looks unreachable and
// the measured module memory: bo1-re docs/re-journal.md, "Voice chat and runtime module loads" (51-54).
// Byte, voice off while set (no mic read, incoming voice dropped). The removal keeps it at 1: the mic read would
// otherwise call the stubbed cellVoiceReadFromOPort with its preset size of 0xFF and send uninitialized data.
#define T5_Voice_Disabled 0x1B29451
#define T5_Voice_Disabled_ZM 0x11E5E89
// (disabled) -> stores the byte to T5_Voice_Disabled, used by every writer but the init. Leaf of 4 words (lis, stb,
// blr, nop); the removal turns the lis into a blr.
#define T5_Voice_SetDisabled 0x56A450
#define T5_Voice_SetDisabled_ZM 0x37E888
// Byte, set to 1 as the last store of a successful voice init. Still 0 while the init has not run, which the removal
// checks. Name inferred.
#define T5_Voice_Initialized 0x1B29450
#define T5_Voice_Initialized_ZM 0x11E5E88
// beq cr6 to the return of the chat restriction check, taken while T5_Voice_Disabled is 0. Otherwise the check shows
// "chat is restricted by parental controls" once per session; the removal makes it an unconditional b to the return.
#define T5_Voice_RestrictedPopupCheck 0x56AC78
#define T5_Voice_RestrictedPopupCheck_ZM 0x37EFA0
#define T5_Voice_RestrictedPopupSkip 0x56AC1C
#define T5_Voice_RestrictedPopupSkip_ZM 0x37EF44
// bl to the sysmodule loader with id 0x46 (cellVoice) in the voice init. Becomes li r3,0, so the init runs on against
// the stubbed cellVoice and fills the game's voice state as on success.
#define T5_Voice_Init_LoadModule 0x56AE48
#define T5_Voice_Init_LoadModule_ZM 0x37F170
// stb r31 (0, the cellVoiceSetNotifyEventQueue result) to T5_Voice_Disabled in the voice init.
#define T5_Voice_Init_DisabledStore 0x56AEF8
#define T5_Voice_Init_DisabledStore_ZM 0x37F220
// The 12 cellVoice import stubs, contiguous in the order of bo1-re's imports.csv (cellVoiceStart first, cellVoiceEnd
// last), each li r12,0 / oris r12,r12,<slot high> / lwz r12,<slot low>(r12) / ...
#define T5_CellVoice_Stubs 0x8C4290
#define T5_CellVoice_Stubs_ZM 0x7D9978
#define T5_CellVoice_StubOris 0x658C00B4
#define T5_CellVoice_StubOris_ZM 0x658C00A4
#define T5_CellVoice_StubCount 12
// Video recording, MP only (ZM imports no cellRec). Rec_Init (0x567390) registers recordvid and tail-calls the
// sysmodule loader with 0x35 (cellRec, 128 kB); the removal makes it return 0 without the load. Recording looks
// unreachable in the retail game (unverified).
#define T5_Rec_Init_LoadId 0x5673C4     // li r3,0x35 before the tail call
#define T5_Rec_Init_LoadModule 0x5673D0 // b 0x565718
// The 5 cellRec import stubs (Open, Close, Stop, Start, QueryMemSize), contiguous, same form as the cellVoice ones.
#define T5_CellRec_Stubs 0x8C4530
#define T5_CellRec_StubOris 0x658C00B4
#define T5_CellRec_StubCount 5

// One-Shot Sniper Last Kill (MP only)
// GSC method self finishPlayerDamage(eInflictor, eAttacker, iDamage, iDFlags, sMeansOfDeath, sWeapon, vPoint, vDir,
// sHitLoc, psOffsetTime, boneName), which Callback_PlayerDamage calls with the final damage. It reads its parameters
// with Scr_GetInt(2), Scr_GetString(4 / 5) and, for a defined attacker, Scr_GetPointerType(1) == T5_VarEntity and
// Scr_GetEntity(1). The entref arrives in r3 with the entity number in bits 32 - 47 and the class in bits 16 - 31
// (sldi 16, lhz at 0x2D1380 / 0x2D1328, "not an entity" unless the class is 0; PlayerCmd_suicide does the same).
#define T5_PlayerCmd_finishPlayerDamage 0x2D1318
#define T5_Scr_GetPointerType 0x5D20F8   // (index, inst) -> object type, errors unless the type is T5_VarPointer
#define T5_Scr_GetEntity 0x354F68        // (index) -> gentity_t*, errors with "not an entity"
#define T5_VarPointer 1
#define T5_VarInteger 6                  // Scr_GetInt reads the value directly for this type
#define T5_VarEntity 0x13                // object type of an entity
// scrVmPub of the server instance (stride 0x4320 per instance) as Scr_GetInt reads it: top at +0x10, parameter
// count at +0x1C; parameter i is top[-i], an 8-byte VariableValue {value, type}. Names from CoD4 (unverified).
#define T5_ScrVmPubTop 0x1E97F44
#define T5_ScrVmPubOutparamcount 0x1E97F50
#define T5_VariableValueStackSize 8
// gclient_t fields. score and its offset come from the client script field table (0xB32A08), sessionState and
// sessionTeam from the setters of the sessionstate / sessionteam fields (0x2BFE10 / 0x2C0238): sessionState 0 =
// playing (checked first, the error message lists playing, dead, spectator, intermission); sessionTeam 1 / 2 for the
// two team constants getteamscore accepts, 0 none (team values as in the IW engines, unverified).
#define T5_GClientScoreOffset 0x2878
#define T5_GClientSessionStateOffset 0x26F8
#define T5_SessionStatePlaying 0
#define T5_GClientTeamOffset 0x27CC
#define T5_TeamAxis 1
#define T5_TeamAllies 2
// level.teamScores[team], int per sessionTeam value: getteamscore (0x30FCC0) returns 0x1216804 / 0x1216808 for the
// teams 1 / 2, setteamscore (0x30FB80) writes them.
#define T5_LevelTeamScores 0x1216800
// Last stand: when the damage takes the health to 0 or below, the internal C damage function at 0x2D1DF8 (not the
// builtin T5_PlayerCmd_finishPlayerDamage) only goes into Second Chance while this int is 0, the Second Chance perk
// bit is set (gclient + 0x52C, 64-bit, bit 26 from the MSB) and gclient + 0x590 is 0. It then sets it to 1 and calls
// 0x31DBE8, likely the last stand callback. Name inferred ("last stand used this life"), unverified.
#define T5_GClientLastStandOffset 0x2A30
// Disable Bomb (MP only)
// (gentity_t*): picks the entity a player can use and writes it to the playerState, called per player from 0x2BD710.
// The use button code (0x37A260) only takes over an entity while the hint isn't 0 and the entity isn't 0x3FF (checks at
// 0x37A6F8 / 0x37A710), then fires its "trigger" notify. Names from the IW engines (unverified).
#define T5_Player_UpdateCursorHints 0x37C340
#define T5_PsCursorHintOffset 0x49C    // 0 = nothing usable
#define T5_PsCursorHintEntOffset 0x4A4 // entity number
#define T5_PsCursorHintStringOffset 0x4A0 // index of the hint text, -1 = none
#define T5_EntityNumNone 0x3FF
#define T5_GEntityTargetnameOffset 0x168 // uint16_t string id, from the entity field table at 0xB34AA0

// No forfeit (MP only)
#define T5_GScr_announcement 0x317740 // GSC builtin announcement(message, ..., duration), no return value
// Type of the script stack entry that ends the parameters of a notify, checked by VM_Notify at 0x5CD7A8. Name from CoD4.
#define T5_VarPrecodePos 8

// Player visuals in the DEBUG tab (MP only). Traced statically, then confirmed on a console at 720p and 1080p by what the
// visuals draw, except where noted. Names from the IW engines or inferred from usage.
#define T5_Com_GetClientDObj 0x3A5650 // (entnum, localClientNum) -> DObj*, 0 without a model: the client's half of the
                                      // tables Com_GetServerDObj uses
// (cent, dobj, tag, float* out) -> 0 for a missing tag. Its wrapper 0x118958 calls Com_Error for one.
#define T5_CG_DObjGetWorldTagPos 0xFD7F0
// (x, y, w, h, s0, t0, s1, t1, angle, color, material): R_AddCmdDrawStretchPic turned about its center by angle degrees,
// clockwise on the screen. The backend (command 11, 0x796068) turns it in square pixels: it divides x and w by 2/3
// while the buffer is 1080 lines high (1280x1080) and by 1 otherwise (480p and 576p unverified on a console).
#define T5_R_AddCmdDrawStretchPicRotateXY 0x754B48
#define T5_BG_GetWeaponDef 0xC0A98 // (weapon) -> WeaponDef*, doesn't check the index, see BG_GetNumWeapons
#define T5_WeaponDefKillIconOffset 0x578 // Material*, killIcon: 0x65C in the weapon field table, which counts from the
                                         // variant def (0xE4 bytes) in front of it
#define T5_WeaponDefKillIconRatioOffset 0x57C // int, killIconRatio, read by the kill feed at 0x109B88
// hudIcon and hudIconRatio, 0x404 and 0x408 in the weapon field table (unverified on the console).
#define T5_WeaponDefHudIconOffset 0x320 // Material*
#define T5_WeaponDefHudIconRatioOffset 0x324 // int
// Of the explosion, 0x694 and 0x6A0 in the weapon field table.
#define T5_WeaponDefExplosionRadiusOffset 0x5B0 // int, world units
// The damage falls linearly from the inner one at the center to the outer one at the radius (0x2DA7C4).
#define T5_WeaponDefExplosionDamageOffset 0x5BC // int, explosionInnerDamage
#define T5_WeaponDefExplosionOuterDamageOffset 0x5C0 // int
#define T5_WeaponDefDamageConeAngleOffset 0x5C4 // float, degrees to each side (0x2F88C4), 180 = all around
#define T5_WeaponIconRatio1To1 0
#define T5_WeaponIconRatio2To1 1
#define T5_WeaponIconRatio4To1 2
// (results, start, end, passEntityNum, contentMask, 0, 0), name from the IW engines. The game's overhead names check the
// line of sight with it while they are drawn (0xF5E78), with the mask 0x280B001. The bits 0x2008000 are the players, which
// the script's bullettrace adds to hit characters (0x1565A8).
#define T5_CG_LocationalTrace 0x1A1C98
#define T5_TraceSightMask 0x803001
#define T5_TraceResultsSize 0x48 // at most, by the stack of 0x156530; aligned to 16 bytes
#define T5_TraceFractionOffset 0x10 // float, 1 if nothing was hit
#define T5_AngleVectors 0x4BB998 // (angles, forward, right, up), right and up may be NULL
// Split screen: the cg_t of all local clients lie behind each other, and T5_CgEntities holds one pointer per local client.
#define T5_CgSize 0x6B100 // stride of the cg_t at *T5_CgClientInfoBase
#define T5_CgEntities 0xC3DFC0 // centity_t*[4], indexed like that at 0x116DC0
// One ScreenPlacement per local client (name from CoD4), written by 0x228A70 with the client's viewport (0x17A8CC).
// 2D positions count from the corner of that viewport: the 2D projection is built from its size alone (0x7705B0), and the
// renderer sets it for each view (0x76F1C0).
#define T5_ScreenPlacements 0xD69D04
#define T5_ScreenPlacementSize 0x78
#define T5_ScreenPlacementViewSizeOffset 0x40 // float[2], width and height in pixels of the buffer
#define T5_CEntitySize 0x31C
#define T5_CEntityOriginOffset 0x30  // vec3, the interpolated position
#define T5_CEntityAnglesOffset 0x3C  // vec3, 0x100104 turns it into the axis of the model
#define T5_CEntityTypeOffset 0x29A   // uint16_t eType
#define T5_CEntityWeaponOffset 0x2A6 // uint16_t weapon index
#define T5_EntityTypePlayer 1
// Equipment and killstreaks of the visuals. Traced statically, then confirmed on a console by what they draw. The
// entityState lies at centity + 0x1DC and has the layout of the start of gentity_t (eType +0xBE, weapon +0xCA), so the
// server's writes give the meaning of its fields. The entity types are the cases of the switch at 0x101A34.
#define T5_EntityTypeMissile 4     // thrown grenades, projectiles and planted equipment
#define T5_EntityTypeScriptMover 6 // script_model (0x33771C)
#define T5_EntityTypeTurret 11     // G_SpawnTurret (0x380498)
#define T5_EntityTypeHelicopter 12 // spawnhelicopter (0x307EB8), a vehicle otherwise
#define T5_EntityTypePlane 13      // spawnplane (0x318074), the bombers (unverified on the console)
#define T5_EntityTypeVehicle 14    // 0x3401C4, 16 is a wreck
#define T5_EntityTypeActor 17      // 0x5FB234, 19 is a corpse
#define T5_CEntityFlagsOffset 0x1E0       // int eFlags
#define T5_EntityFlagNoDraw 0x20          // missiles with it aren't drawn (0x10216C)
#define T5_CEntityClientFlagsOffset 0x1E4 // int, bits 0 - 15 are the script's setclientflag (0x31F008)
#define T5_CEntityTrajectoryTypeOffset 0x1E8 // uint8_t pos.trType, how it moves (unverified on the console)
#define T5_TrajectoryStationary 0         // G_SetOrigin (0x36F4E8), also for a landed missile (0x2F708C)
#define T5_CEntityOwnerTeamOffset 0x2B3   // uint8_t, owner's client number << 2 | team: setowner (0x322300), setteam
                                          // (0x321F34) and the launch of a missile (0x2F9000), which sets owner 0 with the
                                          // team if no player fired it. setowner keeps the team bits as they are.
#define T5_CEntityVehicleOffset 0x264     // uint8_t index of the vehicle def (0x340218), the compass reads it at 0xE5614
#define T5_ClientFlagTacticalInsertion 2  // level.const_flag_tactical_insertion in the PC _clientflags.gsc
#define T5_ClientFlagCounterUav 11        // level.const_flag_counteruav there (unverified on the console)
// WeaponVariantDef (T5_BgWeaponDefs), 0xE4 bytes: the name like "radar_mp" (0xA8FA0) and the icon of the d-pad slot
// (weapon field table).
#define T5_WeaponVariantNameOffset 0x0      // const char*
#define T5_WeaponVariantDpadIconOffset 0x94 // Material*
// int, dpadIconRatio: T5_WeaponIconRatio*, all icon ratios share the names at 0xB59E9C (1:1, 2:1, 4:1)
#define T5_WeaponVariantDpadIconRatioOffset 0x98
// Vehicle defs by index (0x3380D0), filled on every console. The compass icon is registered at 0x111B28.
#define T5_VehicleDefs 0x13D0DE4
#define T5_VehicleDefSize 0x1DD8
#define T5_VehicleDefCount 0x140C8E4 // int
#define T5_VehicleDefNameOffset 0x0           // char[64], the vehicle file (0x111434)
#define T5_VehicleDefCompassIconOffset 0x1C60 // Material*
// XModel* of a script_model: *T5_CgsArray + localClientNum * T5_CgsSize + T5_CgsModelsOffset + index * 4 (0x100D40). The
// index comes from G_ModelIndex, which knows 512 models (0x37011C).
#define T5_CEntityModelOffset 0x29E // uint16_t, the model for the enemies follows at 0x2A4 (setenemymodel)
#define T5_CgsArray 0xC3DFBC
#define T5_CgsSize 0x32D0
#define T5_CgsModelsOffset 0x2AC
#define T5_CgsModelCount 512
#define T5_XModelNameOffset 0x0 // const char*, as in the IW engines
// self.pers is no script variable of the player object: the client field table (0xB32AB0) has it as an object field in
// the gclient, uint16_t id of the array, 0 if there is none (getter at 0x356378). ClientConnect (0x2C3094) sets it.
#define T5_GClientPersOffset 0x270C
// Array elements are variables of the array object: a string key is its string id, an integer key i is
// (i + 0x800000) & 0xFFFFFF (0x5BD37C).
#define T5_ArrayIndexBase 0x800000
#define T5_CgNextSnapOffset 0x2C // pointer, see T5_CgSnapOffset
// Entities of a snapshot: count and array, each starts with its entity number (loop at 0xF5684).
#define T5_SnapNumEntitiesOffset 0x2704
#define T5_SnapEntitiesOffset 0x270C
#define T5_SnapEntitySize 0xE0
#define T5_CgHealthOffset 0x254 // int, health of the local player, not above 0 while dead
// refdef_t in cg_t, as CG_DrawOverheadNames projects with it (0xF3D84)
#define T5_CgTanHalfFovXOffset 0x41A24
#define T5_CgTanHalfFovYOffset 0x41A28
#define T5_CgViewOriginOffset 0x41A30 // vec3
// Predicted playerState of the local player (cg_t + 0x3EF9C, copied from snap + 0x10 at 0x136268). The normal view origin
// is its origin plus the view height (0x179800), a steered rocket or vehicle moves only the view.
#define T5_CgPlayerOriginOffset 0x3EFC0     // vec3, ps + 0x24
#define T5_CgPlayerViewHeightOffset 0x3F12C // float, ps + 0x190
#define T5_CgViewAxisOffset 0x41A40   // vec3[3]: forward, left, up
#define T5_CgClientSkipOffset 0x5DB88 // int, clientinfo + 0x90, not 0 for a dead player, other cases unknown
#define T5_CgClientViewAnglesOffset 0x5DF48 // vec3, clientinfo + 0x450, passed to AngleVectors at 0x190ECC

// Snipers Wallbang Any Wall (MP only), names inferred, from static analysis of the EBOOT.
// Server bullet fire with penetration (attacker, float spread, weaponParms*, weaponEnt, gameTime); the player's shots,
// magicbullet and the helicopter go through it. Every wall takes thickness / depth off a multiplier that starts at 1,
// the bullet stops at 0 or after penetrationCount (dvar, 0 - 5) surfaces, read on every shot.
// penetrationCount_axis / _allies are not read here, nor was a direct read found elsewhere in the EBOOT.
// The damage is the weapon's damage times the multiplier, truncated (0x2B7880).
#define T5_Bullet_FirePenetrate 0x2B83F8
// (weapDef, surfaceType) -> float depth from the table 0xBD0908 (penetrateType * 31 floats), 0 for surface type 0,
// which the trace also sets for surfaces with the flag 0x100 (likely nopenetrate). The client's drawn bullets call it too.
// Hits on players are looked up as well, as type 7 (flesh) if the trace returns no surface flags. Only that boosted shots
// pass through players is confirmed on the console, not the type.
#define T5_BG_GetPenetrationDepth 0xA8A28
// lis / lfs pairs in Bullet_FirePenetrate that load 100.0f (0x8F8C20) as the depth of surfaces with the flag 0x4 (meaning
// unknown), replacing the looked-up one: for the front and the back side of a wall.
// The lis may be patched too, no path reads its register again before it is overwritten: r9 (front) at 0x2B88E8, r30 (back)
// at 0x2B8930 (next surface), 0x2B855C (next bullet) or 0x2B8BE0 (return).
#define T5_FlaggedSurfaceDepthFront_Patch 0x2B88E0
#define T5_FlaggedSurfaceDepthBack_Patch 0x2B8C8C
#define T5_WeaponParmsVariantDefOffset 0x3C // WeaponVariantDef*

// Precam Animations (MP only, see bo1-re). (localClientNum, forceRestart), likely CoD4's WeaponRunXModelAnims (name
// inferred): picks the viewmodel and its animation from the predicted playerState, the only cgame code that reads
// weapAnim. An animation only starts when weapAnim differs from the last one played. cg_nopredict and the killcam fill
// the predicted playerState from the snapshots (0x1361C8, called by 0x136D00) and so miss what changes within one
// server frame. The first 4 instructions (mfcr, lis, stdu, ori) are not PC-relative. Works on a console, the
// names are inferred.
#define T5_CG_RunViewmodelAnims 0x19D120
#define T5_CgPredictedPsOffset 0x3EF9C // cg_t.predictedPlayerState
#define T5_SnapPsOffset 0x10 // snapshot_t.ps, 0x1361C8 copies 0x26F4 bytes from it
// playerState fields, names inferred from Pmove's weapon code (0xB7AC0) and 0xAD250 (index of the weapon in view)
#define T5_PsWeapFlagsOffset 0x10 // int, 0x2: an offhand weapon is used
#define T5_PsWeaponTimeOffset 0x3C // int, ms
#define T5_PsOffhandWeaponOffset 0x134 // int, in view in the weaponstates 0x15 - 0x1A
#define T5_PsSwitchWeaponOffset 0x154 // int, in view in the weaponstates 0x12 / 0x13
#define T5_PsWeaponStateOffset 0x158 // int
// 15 pairs of ints (clip index of the weapon variant, rounds in the clip), 0x19D120 picks the empty animations by them
#define T5_PsAmmoClipsOffset 0x3F4
#define T5_PsAmmoClipsSize 0x78
#define T5_PsWeapAnimOffset 0x558 // int, 0x400 flips with every start, so the same animation can start again
#define T5_PsWeapAnimLeftOffset 0x55C // int, the left hand of dual wield weapons

// Online WAD (MP only), the game's downloaded data. 0x6BCCF0 inflates each entry into a 0x40000-byte buffer and passes it
// to a parser by its name (contracts.info, playlists_mp.info, motd-mp.txt, ...), once per download. Traced statically: the
// only writer found is the download itself (target set at 0x6BC8F8), and refetchWAD (0x6BC2C0) clears the done flag before
// a new one. That the compressed data really stays in the buffer until then is unverified. Names inferred.
// A WAD in the other byte order (magic 0xAB773354) is accepted too: 0x6BCEF4 swaps the header (0x10 bytes, not the
// entries) in the buffer before the done flag is set, so an intact WAD always has T5_OnlineWadMagic once it is set.
#define T5_OnlineWad 0x2141908
#define T5_OnlineWadSize 0x10000 // the done flag follows
#define T5_OnlineWadDone 0x2151908 // bool, also set if the magic is wrong
#define T5_OnlineWadMagic 0x543377AB
#define T5_OnlineWadCountOffset 0x8
#define T5_OnlineWadEntriesOffset 0x10
#define T5_OnlineWadEntrySize 0x2C
#define T5_OnlineWadEntryDataSizeOffset 0x20 // compressed, the name is at 0x0
#define T5_OnlineWadEntryDataOffset 0x28 // from the start of the WAD
#define T5_OnlineWadEntryInflatedMax 0x40000
// The game's zlib 1.2.3, names inferred from the calls in 0x6BCCF0
#define T5_inflateInit2_ 0x50B630
#define T5_inflate 0x508D30
#define T5_inflateEnd 0x508A20

#define PPC_NOP 0x60000000
#define PPC_BLR 0x4E800020
#define PPC_LI_R3_0 0x38600000
#define PPC_B(from, to) (0x48000000 | (((to) - (from)) & 0x03FFFFFC)) // b to (relative, no link)

// Structs / Pointers
#define T5_TOC 0x00B576E8
#define T5_TOC_ZM 0x00A544B0

// clang-format on

#endif
