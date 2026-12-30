/**
 * @file host_menu_players.c
 * @brief The PLAYERS tab.
 *
 * Which slots are shown (client nums in game, party members in the lobby), the player
 * modal with Kick / Ban, which only queue the kick for host_menu.c, and the drawing of
 * the player rows with clan tag, rank icon and level. In zombies the rows only hold
 * names.
 */

#include <ppu_intrinsics.h>
#include <stdio.h>
#include <string.h>

#include "host_menu_internal.h"
#include "t5.h"
#include "utils.h"

/**
 * Only the host can act on players: in game the host runs the listen server, in the lobby
 * it hosts the lobby's party.
 */
static bool can_manage_players(bool inGame) {
    return inGame ? host_menu_server_running() : host_menu_lobby_party() != 0;
}

/**
 * Address of client i in the server's client table, 0 without a server. Reads the table
 * pointer only once: the game clears it on shutdown while the menu thread runs this.
 */
static int server_client(int i) {
    int clients = SV_CLIENTS;
    return clients ? clients + i * t5o(ClientSize) : 0;
}

/**
 * Whether client i is in the current snapshot, zombies only. The client info may keep the
 * name of whoever left, so it can't tell.
 *
 * @param base the CG_CLIENTINFO_BASE to read from, not 0
 */
static bool snapshot_has_client(int base, int i) {
    int snap = CG_SNAP_AT(base);
    if (!snap) {
        return false;
    }
    int count = SNAP_CLIENT_COUNT(snap);
    for (int c = 0; c < count && c < T5_SnapMaxClients_ZM; c++) {
        if (SNAP_CLIENTNUM(snap, c) == i) {
            return true;
        }
    }
    return false;
}

/** Name of client i in the match, "" for an empty slot. */
static const char* game_client_name(int i) {
    if (!isMultiplayer && host_menu_server_running()) {
        // The host acts on the server's clients, so it lists those.
        int client = server_client(i);
        if (!client || !CLIENT_IN_USE(client)) {
            return "";
        }
        return CLIENT_NAME(client);
    }
    // Read only once, the game may change it while the menu thread runs this.
    int base = CG_CLIENTINFO_BASE;
    if (!base || (!isMultiplayer && !snapshot_has_client(base, i))) {
        return "";
    }
    return CG_CLIENT_NAME_AT(base, i);
}

/** The local player's own client in the match, which can't be kicked. */
static bool is_own_client(int i) {
    if (isMultiplayer) {
        return CG_CLIENTINFO_BASE && CG_CLIENTNUM == i;
    }
    int client = server_client(i);
    return client && CLIENT_LOOPBACK(client);
}

/**
 * Whether slot i holds someone: a client num in game, a member index of party in the
 * lobby.
 */
static bool player_slot_used(int party, bool inGame, int i) {
    if (inGame) {
        return *game_client_name(i) != 0;
    }
    return party && PARTY_MEMBER_USED(party, i);
}

/** The player list only shows occupied slots. The option index is the slot. */
static bool player_slot_visible(const HostMenuOption* option, bool inGame) {
    int party = inGame ? 0 : host_menu_lobby_view_party();
    return player_slot_used(party, inGame, option - hostMenu.options[HOST_MENU_PLAYERS]);
}

/** Only on a slot that holds someone, the modal acts on whoever is in it. */
static void open_player_modal() {
    int member = hostMenu.cursor[HOST_MENU_PLAYERS];
    bool inGame = host_menu_in_game();
    if (!can_manage_players(inGame)) {
        return;
    }
    if (inGame) {
        if (!player_slot_used(0, true, member) || is_own_client(member)) {
            return;
        }
        hostMenu.playerModalParty = 0;
    } else {
        int party = host_menu_lobby_party();
        if (!player_slot_used(party, false, member)) {
            return;
        }
        // The kick removes every slot at the member's netadr, so a split-screen player on
        // this console can't be kicked without the host.
        if (Live_IsLocalXuid(PARTY_MEMBER_XUID(party, member))) {
            return;
        }
        hostMenu.playerModalParty = party;
    }
    hostMenu.cursor[HOST_MENU_PLAYER] = 0;
    hostMenu.playerModalInGame = inGame;
    hostMenu.current = HOST_MENU_PLAYER;
}

/**
 * The modal's slot is a member index in the lobby and a client num in game, so it can't
 * survive the switch. The same slot in the other party is someone else, so it also closes
 * when the shown party changes (one of the two went away), when host rights are lost and
 * when the player leaves (the row it was drawn at is gone).
 */
static bool player_modal_stale(bool inGame) {
    return inGame != hostMenu.playerModalInGame || !can_manage_players(inGame) ||
           (!inGame && host_menu_lobby_view_party() != hostMenu.playerModalParty) ||
           !player_slot_used(hostMenu.playerModalParty, inGame,
                             hostMenu.cursor[HOST_MENU_PLAYERS]);
}

static void queue_kick(bool ban) {
    int member = hostMenu.cursor[HOST_MENU_PLAYERS];
    bool inGame = host_menu_in_game();
    if (!can_manage_players(inGame)) {
        return;
    }
    if (inGame) {
        if (!player_slot_used(0, true, member) || is_own_client(member)) {
            return;
        }
        // Slot and ban flag share one value, so the game thread never sees one without
        // the other.
        hostMenu.kickClient = (signed char)(member | (ban ? HOST_MENU_KICK_BAN : 0));
        return;
    }

    // Remember who was picked, so the kick doesn't hit whoever is in the slot by the time
    // it runs.
    int party = hostMenu.playerModalParty;
    if (!party || host_menu_lobby_party() != party || hostMenu.lobbyKickMember != -1 ||
        !PARTY_MEMBER_USED(party, member)) {
        return;
    }
    hostMenu.lobbyKickParty = party;
    strncpy(hostMenu.lobbyKickName, PARTY_MEMBER_NAME(party, member),
            sizeof(hostMenu.lobbyKickName) - 1);
    hostMenu.lobbyKickName[sizeof(hostMenu.lobbyKickName) - 1] = 0;
    // Party and name have to be visible before the member that marks the request ready.
    // The ban flag goes in the member itself, like in game, so the UI thread never sees
    // one without the other.
    __lwsync();
    hostMenu.lobbyKickMember = (signed char)(member | (ban ? HOST_MENU_KICK_BAN : 0));
}

static void kick_selected() {
    queue_kick(false);
    hostMenu.current = HOST_MENU_PLAYERS;
}

static void ban_selected() {
    queue_kick(true);
    hostMenu.current = HOST_MENU_PLAYERS;
}

/** Only for slots player_slot_used accepts, the list doesn't show the others. */
static const char* player_name(int party, bool inGame, int i) {
    if (inGame) {
        return game_client_name(i);
    }
    return PARTY_MEMBER_NAME(party, i);
}

/** Size of the buffer ClanTag_Format writes to, like the lobby list's. */
#define CLAN_TAG_MAX 0x80

// The player list's tags and their widths (scaled to ROW_SCALE), built once per frame by
// build_player_rows.
static char playerTags[HOST_MENU_MAX_CLIENTS][CLAN_TAG_MAX];
/** The tags without color codes, drawn in the row color under the selection bar. */
static char playerPlainTags[HOST_MENU_MAX_CLIENTS][CLAN_TAG_MAX];
static float playerTagWidths[HOST_MENU_MAX_CLIENTS];
// Each row's rank icon (0 when the game has none) and level text ("" for an empty slot).
static void* playerRankIcons[HOST_MENU_MAX_CLIENTS];
static char playerLevels[HOST_MENU_MAX_CLIENTS][4];
/**
 * Width of the icon and level column (scaled to ROW_SCALE). Rows with a level are
 * indented by it, so the tags and names all start at one x; rows without one start at the
 * left edge.
 */
static float playerRankColumn;
// The rank + 1 and prestige playerRankIcons[i] was looked up for, rank 0 before the
// first lookup, so the rank icon table is only searched when they change. Reset to 0 by
// build_player_rows when cl_ingame or mapname changes.
static int playerIconRanks[HOST_MENU_MAX_CLIENTS];
static int playerIconPrestiges[HOST_MENU_MAX_CLIENTS];
// cl_ingame and mapname the cached icons were looked up under. The lobby and the match
// may load the icons from different zones and the UI zone can be unloaded on map load,
// so the cache is dropped when either changes.
static bool playerIconsInGame;
static char playerIconsMap[64];
/**
 * The panel's widest width in the player list since the list was entered or its party
 * changed, 0 outside the list. Only the draw code touches these.
 */
static int playerListWidth;
/**
 * The party the list showed last frame (0 in game), so the width is refit on a change.
 */
static int playerListParty;

// Rank icon size and the gap after the icon and after the level.
#define RANK_ICON_SIZE 15.0f
#define RANK_GAP 4.0f
// Range of mp/rankIconTable.csv: rankId rows 0-49, prestige columns 0-15.
#define RANK_ICON_MAX_RANK 49
#define RANK_ICON_MAX_PRESTIGE 15

/**
 * Copies text without its ^0-^9 and ^F color codes and embedded icons into out (outSize
 * bytes, NUL-terminated). Reads at most size bytes of text, so it is safe on fixed-size
 * fields without a NUL.
 */
static void strip_color_codes(const char* text, int size, char* out, int outSize) {
    int length = 0;
    for (int c = 0; c < size && text[c] && length < outSize - 1; c++) {
        bool caret = text[c] == '^' && c + 1 < size;
        if (caret && is_color_char(text[c + 1])) {
            c++;
            continue;
        }
        // Embedded icon (^\x01 / ^\x02, width, height, name length, name) is dropped
        // as a whole.
        if (caret && (text[c + 1] == 1 || text[c + 1] == 2)) {
            if (c + 4 >= size) {
                break;
            }
            c += 4 + (unsigned char)text[c + 4];
            continue;
        }
        // A '^' left in front of something removed would join this character to a new
        // color code or icon.
        bool joins = is_color_char(text[c]) || text[c] == 1 || text[c] == 2;
        while (joins && length > 0 && out[length - 1] == '^') {
            length--;
        }
        out[length++] = text[c];
    }
    out[length] = 0;
}

/**
 * "[tag]", "" without a tag. In the lobby colored like in the lobby list (the clan tag
 * feature of the party member), in game without any color like on the scoreboard, so the
 * player's own color codes are dropped too. out must hold CLAN_TAG_MAX bytes.
 */
static void player_clan_tag(int party, bool inGame, int i, char* out) {
    out[0] = 0;
    if (!isMultiplayer) {
        return;
    }
    if (inGame) {
        // An empty slot may still hold the tag of whoever left.
        if (!CG_CLIENTINFO_BASE || !*CG_CLIENT_NAME(i)) {
            return;
        }
        // Reads stay within the tag field. The field is 8 bytes like the lobby's, so in
        // game the tag only loses its color codes and icons, not visible characters.
        char clan[T5_CgClientClanSize];
        strip_color_codes(CG_CLIENT_CLAN(i), T5_CgClientClanSize, clan, sizeof(clan));
        if (*clan) {
            sprintf(out, "[%s]", clan);
        }
        return;
    }

    if (!party || !PARTY_MEMBER_USED(party, i)) {
        return;
    }
    const char* clan = PARTY_MEMBER_CLAN(party, i);
    if (!*clan) {
        return;
    }
    // The clan field is 8 bytes, so at most 7 characters are read: the read stays within
    // the field even if a peer left no NUL in it. "[^%i" + cut + "^7]" + NUL fit in out.
    char cut[T5_PartyMemberClanSize];
    snprintf(cut, sizeof(cut), "%.*s", (int)sizeof(cut) - 1, clan);
    char plain[CLAN_TAG_MAX];
    snprintf(plain, sizeof(plain), "[%s]", cut);
    strcpy(out, plain);
    ClanTag_Format(PARTY_MEMBER_CLAN_FEATURE(party, i), cut, "", plain, out);
}

/**
 * The rankId (level - 1) and prestige like the lobby list and the scoreboard show them,
 * false for an empty slot and in zombies. Both are clamped, a modded peer can send any
 * value. The clamp keeps the level in 3 digits; the rank icon lookup clamps further to
 * the table's range.
 */
static bool player_rank(int party, bool inGame, int i, int* rank, int* prestige) {
    if (!isMultiplayer) {
        return false;
    }
    if (inGame) {
        if (!CG_CLIENTINFO_BASE || !*CG_CLIENT_NAME(i)) {
            return false;
        }
        *rank = CG_CLIENT_RANK(i);
        *prestige = CG_CLIENT_PRESTIGE(i);
    } else {
        if (!party || !PARTY_MEMBER_USED(party, i)) {
            return false;
        }
        *rank = PARTY_MEMBER_RANK(party, i);
        *prestige = PARTY_MEMBER_PRESTIGE(party, i);
    }
    if (*rank < 0) {
        *rank = 0;
    }
    if (*rank > 254) {
        *rank = 254;  // level fits in 3 digits
    }
    if (*prestige < 0) {
        *prestige = 0;
    }
    if (*prestige > 255) {
        *prestige = 255;
    }
    return true;
}

/** Fills row i's rank icon and level text. */
static void build_player_rank(int party, bool inGame, int i) {
    int rank, prestige;
    if (!player_rank(party, inGame, i, &rank, &prestige)) {
        playerLevels[i][0] = 0;
        return;
    }
    // Whether the game's lookup handles values outside the table is unverified.
    int iconRank = rank > RANK_ICON_MAX_RANK ? RANK_ICON_MAX_RANK : rank;
    int iconPrestige =
        prestige > RANK_ICON_MAX_PRESTIGE ? RANK_ICON_MAX_PRESTIGE : prestige;
    if (iconRank + 1 != playerIconRanks[i] || iconPrestige != playerIconPrestiges[i]) {
        playerRankIcons[i] = 0;
        RankIcon_Lookup(iconRank, iconPrestige, &playerRankIcons[i]);
        playerIconRanks[i] = iconRank + 1;
        playerIconPrestiges[i] = iconPrestige;
    }
    sprintf(playerLevels[i], "%i", rank + 1);
}

/**
 * Builds every row's rank, tag and their widths for the draw loop.
 *
 * @return the panel width: wide enough for the longest "icon level [tag]name" row plus
 *         padding, within the panel limits, so a long tag from a modded peer can't push
 *         the panel off screen (its row overflows instead)
 */
static int build_player_rows(int party, bool inGame) {
    // Compared with the last build, so a switch while the menu was closed is caught too.
    char map[sizeof(playerIconsMap)];
    snprintf(map, sizeof(map), "%s", dvar_string("mapname"));
    if (inGame != playerIconsInGame || strcmp(map, playerIconsMap)) {
        memset(playerIconRanks, 0, sizeof(playerIconRanks));
        playerIconsInGame = inGame;
        strcpy(playerIconsMap, map);
    }
    // The level column fits at least "50" (the highest level), so it doesn't shrink when
    // the last player with a two digit level leaves.
    float levelWidth = text_width("50", ROW_SCALE);
    for (int i = 0; i < HOST_MENU_CLIENTS; i++) {
        char* tag = playerTags[i];
        player_clan_tag(party, inGame, i, tag);
        strip_color_codes(tag, CLAN_TAG_MAX, playerPlainTags[i], CLAN_TAG_MAX);
        playerTagWidths[i] = *tag ? text_width(tag, ROW_SCALE) : 0;
        build_player_rank(party, inGame, i);
        if (*playerLevels[i]) {
            float w = text_width(playerLevels[i], ROW_SCALE);
            if (w > levelWidth) {
                levelWidth = w;
            }
        }
    }
    playerRankColumn = RANK_ICON_SIZE + RANK_GAP + levelWidth + RANK_GAP;

    float widest = 0;
    for (int i = 0; i < HOST_MENU_CLIENTS; i++) {
        if (!player_slot_used(party, inGame, i)) {
            continue;
        }
        float w = (*playerLevels[i] ? playerRankColumn : 0) + playerTagWidths[i] +
                  text_width(player_name(party, inGame, i), ROW_SCALE);
        if (w > widest) {
            widest = w;
        }
    }
    return panel_width(widest + PANEL_PADDING * 2);
}

/**
 * The player rows, or a line that says why there are none.
 * The selection bar, the row limit, scroll, shift and fades work like in draw_options.
 */
static void draw_player_list(const PanelLayout* layout, float shift, int party,
                             bool inGame, bool notHost, float scroll, float barRow,
                             RowFade* fades) {
    float bottom = layout->footerTop - LIST_PADDING;
    float left = layout->left + shift;
    const char* empty = 0;
    if (notHost) {
        empty = "Not in a lobby";
    } else if (!visible_option_count(HOST_MENU_PLAYERS, inGame)) {
        empty = "No players";
    }
    if (empty) {
        draw_text(empty, left + PANEL_PADDING,
                  text_baseline(layout->listTop, ROW_HEIGHT, ROW_SCALE), ROW_SCALE,
                  white);
        row_fades_hide_from(fades, 0);
        return;
    }
    float bandBottom = clip_reveal_bottom(bottom + 0.5f);
    draw_shader(layout->left, layout->listTop + (barRow - scroll) * ROW_HEIGHT,
                layout->width, ROW_HEIGHT, selection, whiteMaterial);
    // Tag and name are drawn apart, so the ^7 that ends a colored tag doesn't turn the
    // selected name white. The colored tag crossfades to its plain copy as the bar covers
    // the row: its color codes override the row color, so it wouldn't go dark otherwise.
    // Only occupied slots get a row.
    int row = 0;
    for (int i = 0; i < HOST_MENU_CLIENTS; i++) {
        if (!player_slot_used(party, inGame, i)) {
            continue;
        }
        float rowTop = layout->listTop + (row - scroll) * ROW_HEIGHT;
        if (row_above(rowTop, layout->listTop)) {
            row++;
            continue;
        }
        if (row_hidden(rowTop, bottom)) {
            break;
        }
        float y = text_baseline(rowTop, ROW_HEIGHT, ROW_SCALE);
        float listAlpha = drawAlpha;
        drawAlpha *= row_opacity(HOST_MENU_PLAYERS, row - (int)scroll, rowTop,
                                 layout->listTop, bottom, fades);
        float overlap = bar_overlap(barRow, row++);
        float color[4];
        mix_color(color, white, selectedText, overlap);
        float x = left + PANEL_PADDING;
        // On player rows icon, level and tag/name each start at a fixed x, also without
        // an icon, so the names form one straight column. Players without a level start
        // at the left edge.
        if (*playerLevels[i]) {
            if (playerRankIcons[i]) {
                draw_shader(x, rowTop + (ROW_HEIGHT - RANK_ICON_SIZE) / 2, RANK_ICON_SIZE,
                            RANK_ICON_SIZE, white, playerRankIcons[i]);
            }
            draw_text(playerLevels[i], x + RANK_ICON_SIZE + RANK_GAP, y, ROW_SCALE,
                      color);
            x += playerRankColumn;
        }
        if (*playerTags[i]) {
            float faded[4] = {color[0], color[1], color[2], color[3]};
            if (overlap < 1) {
                faded[3] = color[3] * (1 - overlap);
                draw_text(playerTags[i], x, y, ROW_SCALE, faded);
            }
            if (overlap > 0) {
                faded[3] = color[3] * overlap;
                draw_text(playerPlainTags[i], x, y, ROW_SCALE, faded);
            }
            x += playerTagWidths[i];
        }
        draw_text(player_name(party, inGame, i), x, y, ROW_SCALE, color);
        drawAlpha = listAlpha;
    }
    row_fades_hide_from(fades, row - (int)scroll);
    revealBottom = bandBottom;
}
