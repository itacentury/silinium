#include "host_menu_ui.h"

#include <cell/atomic.h>
#include <ppu_intrinsics.h>
#include <stdio.h>
#include <string.h>
#include <sys/synchronization.h>
#include <sys/sys_time.h>
#include <sys/timer.h>
#include <sysutil/sysutil_sysparam.h>

#include "anti_god_class.h"
#include "host_menu.h"
#include "last_kill_damage.h"
#include "notify.h"
#include "performance.h"
#include "t5.h"
#include "utils.h"

#define FONT "fonts/normalFont"
// Small text (overlay bar, info line, footers): reads better on a 720p TV than normalFont
// scaled down (font test on a console: smallfont is 27 high, normalFont 33).
#define SMALL_FONT "fonts/smallfont"

HostMenu hostMenu;

// The .mod file in the folder when the menu was last opened in the lobby or returned to
// it from a match, where the mod of the last load may be outdated.
static char lobbyModName[256];
// cl_ingame on the previous input poll while the menu was open.
static bool wasInGame;

// Scans into a local buffer, so the info line drawn meanwhile doesn't see the name
// cleared or a candidate the scan later replaces.
static void rescan_lobby_mod() {
    char name[sizeof(lobbyModName)];
    find_mod_file(name, NULL);
    strcpy(lobbyModName, name);
}

static const char* savedPlaylistRules[64];
static int savedPlaylistMax[64];
static char playlistRuleBuffer[64][0x100];

static const float white[4] = {1, 1, 1, 1};
static const float border[4] = {0.4549f, 0.7765f, 0.9882f, 0.2f};
static const float modalBackground[4] = {0, 0, 0, 0.85f};
// Over the panel behind an open modal, so the focus is on the modal (tune on a console).
static const float modalDim[4] = {0, 0, 0, 0.6f};
static const float textBoxBackground[4] = {0, 0, 0, 0.2f};
static const float panelBackground[4] = {0, 0, 0, 0.86f};
// Selection bar, tab underline, toggle on, modal border.
static const float selection[4] = {0.4549f, 0.7765f, 0.9882f, 1};
static const float selectedText[4] = {0.043f, 0.051f, 0.059f, 1};
// Info line and values on the right.
static const float valueColor[4] = {0.788f, 0.820f, 0.839f, 1};
// Inactive tabs and footer.
static const float mutedColor[4] = {0.667f, 0.706f, 0.729f, 1};
static const float toggleOff[4] = {0.545f, 0.588f, 0.616f, 1};
static const float divider[4] = {1, 1, 1, 0.18f};
// Overlay bar at the top left (performance values and open hint).
static const float barBackground[4] = {0.031f, 0.039f, 0.047f, 0.86f};
static const float barDivider[4] = {1, 1, 1, 0.2f};

// Panel layout in 1280x720 layout units, scaled to the display in draw_shader and
// draw_text_font. Derived from a 1280x720 mockup (factor ~0.55); start values, only
// verifiable on a console.
#define LAYOUT_WIDTH 1280.0f
#define LAYOUT_HEIGHT 720.0f
#define PANEL_CENTER_X 650.0f
#define PANEL_TOP 200.0f
// panel_width doesn't measure the option rows (text plus value or toggle), this minimum
// covers them. Before lowering it, check long stats file names and map value texts.
#define PANEL_MIN_WIDTH 300
#define PANEL_MAX_WIDTH 600
#define PANEL_PADDING 9.0f
#define TITLE_HEIGHT 24.0f
#define TITLE_SCALE 0.55f
#define TITLE_SPACING 2.0f
#define INFO_HEIGHT 14.0f
#define TAB_HEIGHT 19.0f
#define TAB_SCALE 0.42f
#define TAB_GAP 12.0f
#define TAB_UNDERLINE 2.0f
#define LIST_PADDING 3.5f
#define ROW_HEIGHT 16.5f
#define ROW_SCALE 0.5f
#define FOOTER_HEIGHT 19.0f
// Info line, page name and footers, in SMALL_FONT.
#define SMALL_TEXT_PX 13.0f
#define TOGGLE_SIZE 12.0f
#define TOGGLE_BORDER 2.0f
#define ARROW_SIZE 15.0f
#define MODAL_WIDTH 180.0f
#define MODAL_TITLE_HEIGHT 20.0f
#define MODAL_TITLE_SCALE 0.45f
#define MODAL_CONTROLS "\x14\x15 Scroll  \x01 Select  \x02 Back"
// Overlay bar in screen units, from a 1280x720 mockup, slightly enlarged for SMALL_FONT
// after a test on a console (720p); start values. Text heights are SMALL_FONT px.
#define BAR_X 16.0f
#define BAR_Y 16.0f
#define BAR_HEIGHT 28.0f  // with the accent line
#define BAR_ACCENT 2.0f
#define BAR_PADDING 9.0f
#define BAR_GROUP_GAP 11.0f     // between a group and the divider
#define BAR_DIVIDER_INSET 5.0f  // free above and below the divider
#define BAR_STATUS_GAP 8.0f     // between the bar and the status below it
#define BAR_LABEL_PX 11.0f      // labels and units
#define BAR_VALUE_PX 14.0f
#define BAR_LABEL_GAP 3.0f  // between label, value and unit
#define BAR_SEGMENT_GAP 12.0f
#define BAR_CONTROLS_PX 13.0f
#define BAR_CONTROLS_GAP 4.0f
#define BAR_TITLE_SPACING 1.0f
// Share of R_TextHeight above the baseline, used to center text vertically (unverified,
// tune on a console).
#define TEXT_CAP_RATIO 0.7f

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

// For the Select Gametype row: the internal name uppercased, except koth and hlnd, which
// don't read as their modes.
static const DisplayName gametypeShortNames[] = {
    {"koth", "HQ"},
    {"hlnd", "S&S"},
};

static const char16 keyboardTitle[] = {'C', 'h', 'a', 'n', 'g', 'e',
                                       ' ', 'N', 'a', 'm', 'e', 0};
static const char16 keyboardPreset[] = {0};
static const char16 statsKeyboardTitle[] = {'S', 'a', 'v', 'e', ' ', 'S',
                                            't', 'a', 't', 's', 0};

// Registered once on the first draw.
static void* font;
// R_TextHeight(font), measured once per frame.
static float fontHeight;
// Falls back to font if the game doesn't have it.
static void* smallFont;
// R_TextHeight(smallFont), measured once per frame.
static float smallFontHeight;
static void* whiteMaterial;
static void* arrowMaterial;

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

// Animation durations in µs and slide distances in screen units, start values to tune on
// a console.
#define ANIM_OPEN_US 240000
#define ANIM_CLOSE_US 180000
#define ANIM_SCROLL_US 100000   // below the 150 ms scroll repeat, so it settles in time
#define ANIM_PAGE_US 140000     // tab switch, submenu in/out, tab underline
#define ANIM_RESIZE_US 200000   // panel width and height
#define ANIM_PAGE_OUT_US 60000  // the previous page fades out early in a page switch
#define ANIM_TOGGLE_US 100000
#define ANIM_STATUS_IN_US 150000
#define ANIM_STATUS_OUT_US 300000
#define ANIM_ROW_FADE_US 220000  // a row the resizing panel uncovers after a page switch
#define ANIM_BAR_FADE_US 150000  // the overlay bar as a whole
#define ANIM_BAR_GROUP_FADE_US 120000  // a group of the overlay bar
// Share of the open animation in which the center line grows sideways; in the rest the
// panel opens up and down from it.
#define ANIM_OPEN_LINE_SHARE 0.35f
#define ANIM_OPEN_LINE_HEIGHT 2.0f
// A new page's rows come in from this far left or right; no farther than the padding, so
// they stay inside the panel.
#define ANIM_PAGE_SLIDE PANEL_PADDING

// Time of the frame being drawn, read once per frame so all animations agree.
static system_time_t frameTime;
// Multiplied into the alpha of everything draw_shader and draw_text draw.
static float drawAlpha = 1;

// 0..1 over duration µs from start.
static float anim_progress(system_time_t start, int duration) {
    system_time_t elapsed = frameTime - start;
    if (elapsed >= (system_time_t)duration) {
        return 1;
    }
    return elapsed > 0 ? (float)elapsed / duration : 0;
}

// Fast start, soft landing.
static float ease_out(float t) {
    float inverse = 1 - t;
    return 1 - inverse * inverse * inverse;
}

// Soft start and landing, so a resize doesn't jump in the first frames.
static float ease_in_out(float t) {
    if (t < 0.5f) {
        return 4 * t * t * t;
    }
    float inverse = 2 - 2 * t;
    return 1 - inverse * inverse * inverse / 2;
}

static float clamp01(float value) {
    if (value < 0) {
        return 0;
    }
    if (value > 1) {
        return 1;
    }
    return value;
}

// A value easing from `from` to `to`, started at `start`.
typedef struct Tween {
    float from;
    float to;
    system_time_t start;
    bool easeInOut;  // ease_in_out instead of ease_out
    bool linear;     // no easing at all
} Tween;

static float tween_value(const Tween* tween, int duration) {
    float progress = anim_progress(tween->start, duration);
    float t = tween->linear      ? progress
              : tween->easeInOut ? ease_in_out(progress)
                                 : ease_out(progress);
    return tween->from + (tween->to - tween->from) * t;
}

// Eases to target from wherever the tween is now, so a new target mid-way doesn't jump.
static void tween_to(Tween* tween, float target, int duration) {
    if (tween->to == target) {
        return;
    }
    tween->from = tween_value(tween, duration);
    tween->to = target;
    tween->start = frameTime;
}

static void tween_snap(Tween* tween, float value) {
    tween->from = value;
    tween->to = value;
    tween->start = 0;
}

// Set for the first frame after the menu opened: everything starts where it is instead of
// sliding over from where it was when the menu closed.
static bool snapAnimations;

static float tween_follow(Tween* tween, float target, int duration) {
    if (snapAnimations) {
        tween_snap(tween, target);
    } else {
        tween_to(tween, target, duration);
    }
    return tween_value(tween, duration);
}

static void mix_color(float* out, const float* a, const float* b, float t) {
    for (int i = 0; i < 4; i++) {
        out[i] = a[i] + (b[i] - a[i]) * t;
    }
}

// Vertical band draw_shader and draw_text are limited to, unbounded by default.
#define REVEAL_UNBOUNDED 100000.0f
static float revealTop = -REVEAL_UNBOUNDED;
static float revealBottom = REVEAL_UNBOUNDED;

static void reset_reveal_band() {
    revealTop = -REVEAL_UNBOUNDED;
    revealBottom = REVEAL_UNBOUNDED;
}

// Layout units to display pixels, 1 until init_display_scale() succeeds.
static float displayScaleX = 1;
static float displayScaleY = 1;
static bool displayScaleQueried = false;

// The video out resolution is the size of the game's buffer, not of the output: at 1080p
// it is 1280x1080 and the hardware scaler stretches it horizontally, hence separate X
// and Y factors (checked on a console at 720p and 1080p).
static void init_display_scale() {
    CellVideoOutState state;
    int result = cellVideoOutGetState(CELL_VIDEO_OUT_PRIMARY, 0, &state);
    if (result != CELL_OK) {
        printf(T5WARNING "Host menu: cellVideoOutGetState failed (0x%x).", result);
        return;
    }
    CellVideoOutResolution resolution;
    result = cellVideoOutGetResolution(state.displayMode.resolutionId, &resolution);
    if (result != CELL_OK || !resolution.width || !resolution.height) {
        printf(T5WARNING "Host menu: cellVideoOutGetResolution failed (0x%x).", result);
        return;
    }
    displayScaleX = resolution.width / LAYOUT_WIDTH;
    displayScaleY = resolution.height / LAYOUT_HEIGHT;
    printf(T5INFO "Host menu: display %ux%u.", resolution.width, resolution.height);
}

// Cut to the reveal band; a texture is cropped with it instead of squashed.
static void draw_shader(float x, float y, float w, float h, const float* color,
                        void* material) {
    float top = y > revealTop ? y : revealTop;
    float bottom = y + h < revealBottom ? y + h : revealBottom;
    if (h <= 0 || bottom <= top) {
        return;
    }
    float t0 = (top - y) / h;
    float t1 = (bottom - y) / h;
    float faded[4] = {color[0], color[1], color[2], color[3] * drawAlpha};
    R_AddCmdDrawStretchPic(x * displayScaleX, top * displayScaleY, w * displayScaleX,
                           (bottom - top) * displayScaleY, 0, t0, 1, t1, faded, material);
}

// Text can't be clipped, so it fades by the share of its line inside the reveal band.
// Whether the ^ color codes in a text keep the alpha passed here is unverified.
static void draw_text_font(const char* text, void* textFont, float x, float y,
                           float scale, const float* color) {
    float height = R_TextHeight(textFont) * scale;
    float top = y - height > revealTop ? y - height : revealTop;
    float bottom = y < revealBottom ? y : revealBottom;
    float reveal = height > 0 ? clamp01((bottom - top) / height) : 1;
    if (reveal <= 0) {
        return;
    }
    float faded[4] = {color[0], color[1], color[2], color[3] * drawAlpha * reveal};
    R_AddCmdDrawText(text, 0x7FFFFFFF, textFont, x * displayScaleX, y * displayScaleY,
                     scale * displayScaleX, scale * displayScaleY, 0, faded, 0);
}

static void draw_text(const char* text, float x, float y, float scale,
                      const float* color) {
    draw_text_font(text, font, x, y, scale, color);
}

// Rectangle border, drawn inside x, y, w, h.
static void draw_outline(float x, float y, float w, float h, float thickness,
                         const float* color) {
    draw_shader(x, y, w, thickness, color, whiteMaterial);                  // top
    draw_shader(x, y + h - thickness, w, thickness, color, whiteMaterial);  // bottom
    draw_shader(x, y, thickness, h, color, whiteMaterial);                  // left
    draw_shader(x + w - thickness, y, thickness, h, color, whiteMaterial);  // right
}

// Text with a 2px border and a translucent black background.
static void draw_text_box(const char* text, float x, float y, float scale) {
    float h = fontHeight * scale;
    float w = R_TextWidth(text, 0x7FFFFFFF, font) * scale;
    float top = y - h;

    draw_outline(x - 1, top - 3, w + 8, h + 6, 2, border);
    draw_shader(x + 1, top - 1, w + 4, h + 2, textBoxBackground, whiteMaterial);

    draw_text(text, x + 3, y, scale, white);
}

static float text_width_font(const char* text, void* textFont, float scale) {
    return R_TextWidth(text, 0x7FFFFFFF, textFont) * scale;
}

static float text_width(const char* text, float scale) {
    return text_width_font(text, font, scale);
}

// Baseline that centers text of the given scale in the band top..top + height.
static float text_baseline(float top, float height, float scale) {
    return top + (height + fontHeight * scale * TEXT_CAP_RATIO) / 2;
}

// Small text is sized by its text height in screen units (px) instead of a scale.
static float small_scale(float px) {
    return smallFontHeight > 0 ? px / smallFontHeight : 0;
}

static void draw_small_text(const char* text, float x, float y, float px,
                            const float* color) {
    draw_text_font(text, smallFont, x, y, small_scale(px), color);
}

static float small_text_width(const char* text, float px) {
    return text_width_font(text, smallFont, small_scale(px));
}

// Like text_baseline, for small text of the given height.
static float small_baseline(float top, float height, float px) {
    return top + (height + px * TEXT_CAP_RATIO) / 2;
}

static const char* dvar_string(const char* name) {
    dvar_s* dvar = Dvar_FindVar(name);
    return dvar && dvar->current.string ? dvar->current.string : "";
}

// Unknown names are shown as they are.
static const char* lookup_name(const DisplayName* names, int count,
                               const char* internal) {
    for (int i = 0; i < count; i++) {
        if (!strcmp(names[i].internal, internal)) {
            return names[i].display;
        }
    }
    return internal;
}

// The map and gametype picked in the lobby for the next match.
static const char* lobby_map() {
    const char* map = dvar_string("ui_mapname");
    return *map ? map : dvar_string("mapname");
}

static const char* lobby_gametype() {
    const char* gametype = dvar_string("ui_gametype");
    return *gametype ? gametype : dvar_string("g_gametype");
}

// ---------------------------------------------------------------------------
// Option callbacks
// ---------------------------------------------------------------------------

void host_menu_set_party_dvars(bool connectToOthers, int minPlayers, int pregameTimer,
                               int connectTimeout, int maxTeamDiff) {
    dvar_s* dvar;
    if ((dvar = Dvar_FindVar("party_connectToOthers"))) {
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
    static const InstructionPatch patch = {T5_ForceHost_Patch, 0x4182FD0C, PPC_NOP};
    if (hostMenu.forceHost) {
        host_menu_set_party_dvars(false, hostMenu.playersToStart, 1, 1, 9);
    } else {
        host_menu_set_party_dvars(true, 4, 10, 8000, 1);
    }
    apply_instruction_patch(&patch, hostMenu.forceHost);
}

// The hook only forces values when the game writes them, so apply a new player count
// right away.
static void set_players_to_start() {
    if (hostMenu.forceHost) {
        host_menu_set_party_dvars(false, hostMenu.playersToStart, 1, 1, 9);
    }
}

// Appends "party_maxplayers N" to every playlist rule string.
static void set_max_players() {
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
    // Only let the TDM scorelimit follow Max Players when some playlist actually got it.
    hostMenu.maxPlayersSet = applied;
    // Dvar and partystate on the UI thread, where the party code runs.
    if (applied) {
        hostMenu.maxPlayersPending = true;
    }
}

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

// The Ghost checks are client-side, so this also works in matches the console doesn't
// host.
static void uav_shows_ghost() {
    static const InstructionPatch patches[] = {
        {T5_GhostRadar_UavPatch, 0x4086FB84, PPC_NOP},
        {T5_GhostRadar_UavClientsPatch, 0x409EFF48, PPC_NOP},
    };
    for (int i = 0; i < sizeof(patches) / sizeof(*patches); i++) {
        apply_instruction_patch(&patches[i], hostMenu.uavShowsGhost);
    }
}

// The plevel branches either become a nop (branch to locked) or an unconditional b
// (branch past the lock).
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

// Lets everything locked by prestige be bought and used at any prestige (rank locks and
// costs stay), turning it off restores the checks. What was bought or picked meanwhile is
// in the stats and stays.
static void prestige_unlocks() {
    for (int i = 0; i < sizeof(prestigeUnlockPatches) / sizeof(*prestigeUnlockPatches);
         i++) {
        apply_instruction_patch(&prestigeUnlockPatches[i], hostMenu.prestigeUnlocks);
    }
}

// Starts the close fade right away and keeps the buttons hidden from the game for a fixed
// 200 ms, a little longer than the fade (ANIM_CLOSE_US), so the pressed one doesn't reach
// the game while the panel is still on screen.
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

static void end_game() {
    close_menu();
    hostMenu.endGamePending = true;
}

static const char* dlcDvars[] = {"ui_showDLCMaps", "dlc2", "dlc3", "dlc4", "dlc5"};
#define DLC_DVAR_COUNT (sizeof(dlcDvars) / sizeof(*dlcDvars))
static bool dlcOriginal[DLC_DVAR_COUNT];

// Clears the DLC map dvars. One that is set again was (re)set by the game, so that's what
// to restore later.
void host_menu_hide_dlc_maps() {
    for (int i = 0; i < DLC_DVAR_COUNT; i++) {
        dvar_s* dvar = Dvar_FindVar(dlcDvars[i]);
        if (dvar && dvar->current.enabled) {
            dlcOriginal[i] = true;
            dvar->current.enabled = false;
        }
    }
}

// Hides the DLC maps by clearing their dvars, turning it off restores what they were
// before.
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

// The check writes the clients' stats, so it runs on the server thread.
static void anti_god_classes() {
    hostMenu.antiGodClassCheckPending = hostMenu.antiGodClasses;
}

// Without its hooks the check would run on stats that were never fixed.
static bool anti_god_classes_visible(const HostMenuOption* option, bool inGame) {
    return anti_god_class_available();
}

static bool last_kill_damage_visible(const HostMenuOption* option, bool inGame) {
    return last_kill_damage_available();
}

static void set_prestige() { host_menu_write_prestige(hostMenu.prestige); }

// The keyboard only works while the menu is closed, so it is opened by Menu_PaintAll.
static void change_name() {
    if (!hostMenu.originalName[0]) {
        strcpy(hostMenu.originalName, (char*)T5_PlayerName2);
    }
    close_menu();
    hostMenu.changeNamePending = true;
}

static void reset_name() { hostMenu.resetNamePending = true; }

// Both options are lobby only, so these show the picks for the next match.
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

// Only the host can act on players: in game the host runs the listen server, in the lobby
// it hosts the lobby's party.
static bool can_manage_players(bool inGame) {
    return inGame ? Dvar_GetBool("sv_running") : host_menu_lobby_party() != 0;
}

// Whether slot i holds someone: a client num in game, a member index of party in the
// lobby.
static bool player_slot_used(int party, bool inGame, int i) {
    if (inGame) {
        return CG_CLIENTINFO_BASE && *CG_CLIENT_NAME(i);
    }
    return party && PARTY_MEMBER_USED(party, i);
}

// The player list only shows occupied slots. The option index is the slot.
static bool player_slot_visible(const HostMenuOption* option, bool inGame) {
    int party = inGame ? 0 : host_menu_lobby_view_party();
    return player_slot_used(party, inGame, option - hostMenu.options[HOST_MENU_PLAYERS]);
}

// Only on a slot that holds someone, the modal acts on whoever is in it.
static void open_player_modal() {
    int member = hostMenu.cursor[HOST_MENU_PLAYERS];
    bool inGame = Dvar_GetBool("cl_ingame");
    if (!can_manage_players(inGame)) {
        return;
    }
    if (inGame) {
        if (!player_slot_used(0, true, member)) {
            return;
        }
        if (member == CG_CLIENTNUM) {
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

// The modal's slot is a member index in the lobby and a client num in game, so it can't
// survive the switch. The same slot in the other party is someone else, so it also closes
// when the shown party changes (one of the two went away), when host rights are lost and
// when the player leaves (the row it was drawn at is gone).
static bool player_modal_stale(bool inGame) {
    return inGame != hostMenu.playerModalInGame || !can_manage_players(inGame) ||
           (!inGame && host_menu_lobby_view_party() != hostMenu.playerModalParty) ||
           !player_slot_used(hostMenu.playerModalParty, inGame,
                             hostMenu.cursor[HOST_MENU_PLAYERS]);
}

static void queue_kick(bool ban) {
    int member = hostMenu.cursor[HOST_MENU_PLAYERS];
    bool inGame = Dvar_GetBool("cl_ingame");
    if (!can_manage_players(inGame)) {
        return;
    }
    if (inGame) {
        if (!CG_CLIENTINFO_BASE || member == CG_CLIENTNUM) {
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

// ---------------------------------------------------------------------------
// Save / Load Stats
// ---------------------------------------------------------------------------

#define STATUS_DURATION_US (4 * 1000 * 1000)

// The last status, shown in the top left for a few seconds. Written by the menu thread
// (stats results) and the UI thread (party map hints), read by the draw, all under
// statusMutex.
static char statusText[64];
static system_time_t statusTime;
static sys_lwmutex_t statusMutex;

static void show_status(const char* text) {
    sys_lwmutex_lock(&statusMutex, 0);
    snprintf(statusText, sizeof(statusText), "%s", text);
    statusTime = sys_time_get_system_time();
    sys_lwmutex_unlock(&statusMutex);
}

void host_menu_ui_show_status(const char* text) { show_status(text); }

// As a PS3 notification, or in the menu if webMAN didn't take it. Blocks while webMAN is
// asked, so only the menu thread reports.
static void report_result(const char* text, bool success) {
    char popup[96];
    snprintf(popup, sizeof(popup), "Silinium: %s", text);
    bool shown = success ? notify_popup(popup, NOTIFY_ICON_INFO, NOTIFY_SOUND_OK)
                         : notify_popup(popup, NOTIFY_ICON_CAUTION, NOTIFY_SOUND_ERROR);
    if (!shown) {
        show_status(text);
    }
}

// Set by the keyboard callback on the UI thread, reported by the menu thread.
static volatile bool saveSkippedPending;

// The list of HOST_MENU_STATS_LIST, rebuilt each time it is opened and after a delete
// while the UI thread draws it. The directory is read into the buffer the options don't
// point to, then the options are switched over row by row, so each drawn row is a
// complete old or new name. The buffer written was last shown two rebuilds ago.
#define STATS_LIST_MAX 20
static char statsNames[2][STATS_LIST_MAX][STATS_FILE_NAME_MAX + 1];
static int statsNamesActive;  // buffer the options of HOST_MENU_STATS_LIST point into
static int statsCount;

static void open_stats_modal();

// In place instead of add_option, so the drawn option count never drops to 0 meanwhile.
static void set_stats_option(int i, const char* text, void (*func)(void)) {
    HostMenuOption* option = &hostMenu.options[HOST_MENU_STATS_LIST][i];
    option->text = text;
    option->type = HOST_MENU_TYPE_ACTION;
    option->value = 0;
    option->min = 0;
    option->max = 0;
    option->func = func;
}

static void build_stats_list() {
    int next = !statsNamesActive;
    int count = stats_file_list(statsNames[next], STATS_LIST_MAX);
    // The names have to be visible before the options pointing to them.
    __lwsync();
    for (int i = 0; i < count; i++) {
        set_stats_option(i, statsNames[next][i], open_stats_modal);
    }
    if (!count) {
        set_stats_option(0, "No Saved Stats", nothing);
    }
    __lwsync();
    hostMenu.optionCount[HOST_MENU_STATS_LIST] = count ? count : 1;
    statsNamesActive = next;
    statsCount = count;
    int last = hostMenu.optionCount[HOST_MENU_STATS_LIST] - 1;
    if (hostMenu.cursor[HOST_MENU_STATS_LIST] > last) {
        hostMenu.cursor[HOST_MENU_STATS_LIST] = last;
    }
}

// The keyboard only works while the menu is closed, so it is opened by Menu_PaintAll.
static void save_stats() {
    close_menu();
    hostMenu.saveStatsKeyboardPending = true;
}

static void open_stats_menu() {
    build_stats_list();
    hostMenu.current = HOST_MENU_STATS_LIST;
}

static void open_stats_modal() {
    if (hostMenu.cursor[HOST_MENU_STATS_LIST] >= statsCount) {
        return;
    }
    hostMenu.cursor[HOST_MENU_STATS_FILE] = 0;
    hostMenu.current = HOST_MENU_STATS_FILE;
}

// The name is copied, so a list rebuilt meanwhile doesn't change the file acted on.
static void queue_stats_action(HostMenuStatsAction action) {
    int i = hostMenu.cursor[HOST_MENU_STATS_LIST];
    if (i >= statsCount) {
        return;
    }
    if (hostMenu.statsAction != HOST_MENU_STATS_NONE) {
        report_result("Busy: another stats action is pending", false);
        return;
    }
    strcpy(hostMenu.statsActionName, statsNames[statsNamesActive][i]);
    hostMenu.statsAction = action;
}

static void load_selected_stats() {
    queue_stats_action(HOST_MENU_STATS_LOAD);
    hostMenu.current = HOST_MENU_ACCOUNT;
}

static void delete_selected_stats() {
    queue_stats_action(HOST_MENU_STATS_DELETE);
    hostMenu.current = HOST_MENU_STATS_LIST;
}

// Menu current, or where it goes back to when it went stale. Only the menu thread writes
// the result to hostMenu.current; the draw only shows it, so the two never both write it.
static int fresh_menu(int current, bool inGame) {
    if (current == HOST_MENU_PLAYER && player_modal_stale(inGame)) {
        return HOST_MENU_PLAYERS;
    }
    // The stats list and its modal are lobby only like the option that opens them.
    if (inGame && (current == HOST_MENU_STATS_LIST || current == HOST_MENU_STATS_FILE)) {
        return HOST_MENU_ACCOUNT;
    }
    // So is the mod list: a match loads its mod when it starts.
    if (inGame && current == HOST_MENU_MOD_LIST) {
        return HOST_MENU_SETTINGS;
    }
    return current;
}

static void run_save_stats() {
    char text[64];
    uint32_t flags = hostMenu.prestigeUnlocks ? STATS_FILE_PRESTIGE_UNLOCKS : 0;
    int err = stats_file_save(hostMenu.saveStatsName, &hostMenu.saveStatsProfile, flags);
    if (err) {
        snprintf(text, sizeof(text), "Save failed: %s", stats_file_error_text(err));
    } else {
        snprintf(text, sizeof(text), "Stats '%s' saved", hostMenu.saveStatsName);
    }
    report_result(text, !err);
}

// Prestige Unlocks is taken over as saved: stats with prestige items picked through it
// lose them on the next lobby join without it (see DDL_SetFromString_Hook). An Inphect
// file doesn't hold it, so it stays as it is.
static void run_load_stats() {
    char text[64];
    uint32_t flags;
    int err = stats_file_load(hostMenu.statsActionName, &hostMenu.loadedProfile, &flags);
    if (err) {
        snprintf(text, sizeof(text), "Load failed: %s", stats_file_error_text(err));
        report_result(text, false);
        return;
    }
    hostMenu.loadedHasProfile = !(flags & STATS_FILE_NO_PROFILE);
    // Stats and clan tag have to be visible before the flag that marks them ready.
    __lwsync();
    hostMenu.statsLoadPending = true;
    if (hostMenu.loadedHasProfile) {
        hostMenu.prestigeUnlocks = flags & STATS_FILE_PRESTIGE_UNLOCKS;
        prestige_unlocks();
    }
    snprintf(text, sizeof(text), "Stats '%s' loaded", hostMenu.statsActionName);
    report_result(text, true);
}

static void run_delete_stats() {
    char text[64];
    int err = stats_file_delete(hostMenu.statsActionName);
    if (err) {
        snprintf(text, sizeof(text), "Delete failed: %s", stats_file_error_text(err));
    } else {
        snprintf(text, sizeof(text), "Stats '%s' deleted", hostMenu.statsActionName);
    }
    report_result(text, !err);
    build_stats_list();
}

void host_menu_ui_run_stats_actions(bool inGame) {
    if (saveSkippedPending) {
        saveSkippedPending = false;
        report_result("Save skipped: previous save still pending", false);
    }
    // Queued actions stay queued until Menu_PaintAll took the loaded stats over.
    if (hostMenu.statsLoadPending) {
        return;
    }
    if (hostMenu.saveStatsPending) {
        // Pairs with the one in the keyboard callback: name and clan tag are ready.
        __lwsync();
        run_save_stats();
        hostMenu.saveStatsPending = false;
    }
    // Only the menu thread queues and runs these, so no barrier is needed.
    HostMenuStatsAction action = hostMenu.statsAction;
    if (action == HOST_MENU_STATS_LOAD && !inGame) {
        run_load_stats();
    } else if (action == HOST_MENU_STATS_LOAD) {
        report_result("Load skipped: stats can only be loaded in the lobby", false);
    } else if (action == HOST_MENU_STATS_DELETE) {
        run_delete_stats();
    }
    hostMenu.statsAction = HOST_MENU_STATS_NONE;
}

// ---------------------------------------------------------------------------
// Change Mod
// ---------------------------------------------------------------------------

// As many as a menu holds, None included; the modal scrolls past MODAL_MAX_ROWS.
#define MOD_LIST_MAX HOST_MENU_MAX_OPTIONS
// The mod folders of HOST_MENU_MOD_LIST after its first row (None), double-buffered like
// statsNames, so each drawn row is a complete old or new name.
static char modNames[2][MOD_LIST_MAX][MOD_NAME_MAX + 1];
static int modNamesActive;  // buffer the options of HOST_MENU_MOD_LIST point into
static int modCount;

static void select_mod();

// In place instead of add_option, so the drawn option count never drops meanwhile.
static void set_mod_option(int i, const char* text) {
    HostMenuOption* option = &hostMenu.options[HOST_MENU_MOD_LIST][i];
    option->text = text;
    option->type = HOST_MENU_TYPE_ACTION;
    option->value = 0;
    option->min = 0;
    option->max = 0;
    option->func = select_mod;
}

// Row of the enabled mod in HOST_MENU_MOD_LIST, 0 (None) if it isn't listed.
static int active_mod_row() {
    size_t len = strlen(lobbyModName);
    if (len <= 4) {
        return 0;
    }
    for (int i = 0; i < modCount; i++) {
        const char* name = modNames[modNamesActive][i];
        if (strlen(name) == len - 4 && !strncmp(name, lobbyModName, len - 4)) {
            return i + 1;
        }
    }
    return 0;
}

static void build_mod_list() {
    int next = !modNamesActive;
    int count = mod_folder_list(modNames[next], MOD_LIST_MAX - 1);
    // The names have to be visible before the options pointing to them.
    __lwsync();
    set_mod_option(0, "None");
    for (int i = 0; i < count; i++) {
        set_mod_option(i + 1, modNames[next][i]);
    }
    __lwsync();
    hostMenu.optionCount[HOST_MENU_MOD_LIST] = count + 1;
    modNamesActive = next;
    modCount = count;
}

static void open_mod_modal() {
    rescan_lobby_mod();
    build_mod_list();
    hostMenu.cursor[HOST_MENU_MOD_LIST] = active_mod_row();
    hostMenu.current = HOST_MENU_MOD_LIST;
}

// The info line shows the rescan, so a partly failed switch shows
// what is really enabled. The next match loads it, Scr_LoadRawFile_FastFile_Hook resolves
// the mod on every load.
static void select_mod() {
    int i = hostMenu.cursor[HOST_MENU_MOD_LIST];
    hostMenu.current = HOST_MENU_SETTINGS;
    if (i > modCount || Dvar_GetBool("cl_ingame")) {
        return;
    }
    char folder[MOD_NAME_MAX + 1] = "";
    if (i > 0) {
        strcpy(folder, modNames[modNamesActive][i - 1]);
    }
    int err = mod_file_select(folder);
    // Also after a failure, the folder may have changed partly. Without it a script load
    // after the last match could keep the old mod for the next one. Queued, a load may
    // already run (cl_ingame is still false while the host compiles the server scripts).
    hostMenu.modReloadPending = true;
    rescan_lobby_mod();

    char text[64];
    if (err) {
        snprintf(text, sizeof(text), "Mod change failed (0x%08X)", err);
    } else if (*folder) {
        // Fits the status line with the longest folder name.
        snprintf(text, sizeof(text), "Mod '%s' set for the next match", folder);
    } else {
        snprintf(text, sizeof(text), "Mod disabled");
    }
    report_result(text, !err);
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------

static void keyboard_callback(int localClientNum, const char16* text, int length) {
    host_menu_name_keyboard_closed();
    char name[17];
    int i;
    for (i = 0; i < length && i < (int)sizeof(name) - 1 && text[i]; i++) {
        name[i] = text[i] > 0x7F ? '?' : (char)text[i];
    }
    name[i] = 0;

    if (!*name) {
        return;
    }

    host_menu_set_local_name(name);
}

void host_menu_ui_open_name_keyboard() {
    UI_OpenKeyboard(0, keyboardTitle, keyboardPreset, 16, keyboard_callback);
}

// Runs on the UI thread, so the clan tag and class names are read here rather than in the
// menu thread.
static void stats_keyboard_callback(int localClientNum, const char16* text, int length) {
    if (hostMenu.saveStatsPending) {
        saveSkippedPending = true;
        return;
    }
    char entered[STATS_FILE_NAME_MAX + 1];
    int i;
    for (i = 0; i < length && i < (int)sizeof(entered) - 1 && text[i]; i++) {
        entered[i] = text[i] > 0x7F ? '_' : (char)text[i];
    }
    entered[i] = 0;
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

// ---------------------------------------------------------------------------
// Menu structure
// ---------------------------------------------------------------------------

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

static bool option_visible(const HostMenuOption* option, bool inGame) {
    return !(option->lobbyOnly && inGame) && !(option->inGameOnly && !inGame) &&
           (!option->visible || option->visible(option, inGame));
}

static int visible_option_count(int m, bool inGame) {
    int count = 0;
    for (int i = 0; i < hostMenu.optionCount[m]; i++) {
        if (option_visible(&hostMenu.options[m][i], inGame)) {
            count++;
        }
    }
    return count;
}

// Moves the cursor by step (+1/-1) until it lands on a visible option, wrapping around.
static void move_cursor(int m, int step, bool inGame) {
    for (int n = 0; n < hostMenu.optionCount[m]; n++) {
        hostMenu.cursor[m] += step;
        if (hostMenu.cursor[m] < 0) {
            hostMenu.cursor[m] = hostMenu.optionCount[m] - 1;
        } else if (hostMenu.cursor[m] > hostMenu.optionCount[m] - 1) {
            hostMenu.cursor[m] = 0;
        }
        if (option_visible(&hostMenu.options[m][hostMenu.cursor[m]], inGame)) {
            return;
        }
    }
}

// Moves the cursor off an option that got hidden: to the next visible one below, or the
// last one above when there is none below. No wrap, so a player leaving from the last row
// doesn't send the cursor to the top. Stays put when nothing is visible.
static void move_cursor_off_hidden(int m, bool inGame) {
    for (int i = hostMenu.cursor[m] + 1; i < hostMenu.optionCount[m]; i++) {
        if (option_visible(&hostMenu.options[m][i], inGame)) {
            hostMenu.cursor[m] = i;
            return;
        }
    }
    for (int i = hostMenu.cursor[m] - 1; i >= 0; i--) {
        if (option_visible(&hostMenu.options[m][i], inGame)) {
            hostMenu.cursor[m] = i;
            return;
        }
    }
}

// The tabs in the order of the tab bar, menus without a parent.
static const HostMenuId tabs[] = {HOST_MENU_MAIN, HOST_MENU_PATCHES, HOST_MENU_ACCOUNT,
                                  HOST_MENU_SETTINGS, HOST_MENU_PLAYERS};
#define TAB_COUNT ((int)(sizeof(tabs) / sizeof(*tabs)))

static bool is_tab(int m) { return hostMenu.parent[m] == -1; }

// Menus drawn as a modal over the list they were opened from.
static bool is_modal(int m) {
    return m == HOST_MENU_PLAYER || m == HOST_MENU_STATS_FILE || m == HOST_MENU_MOD_LIST;
}

// Index in tabs of the tab menu m belongs to.
static int tab_index(int m) {
    while (!is_tab(m)) {
        m = hostMenu.parent[m];
    }
    for (int i = 0; i < TAB_COUNT; i++) {
        if (tabs[i] == m) {
            return i;
        }
    }
    return 0;
}

static void init_tab(HostMenuId m, const char* label) {
    hostMenu.title[m] = label;
    hostMenu.parent[m] = -1;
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
    hostMenu.current = HOST_MENU_MAIN;
    hostMenu.kickClient = -1;
    hostMenu.lobbyKickMember = -1;
    hostMenu.showControls = true;
    hostMenu.antiGodClasses = true;
    hostMenu.friendsAsParty = true;
    hostMenu.playersToStart = 4;
    hostMenu.maxPlayers = 12;

    init_tab(HOST_MENU_MAIN, "MAIN");
    add_option(HOST_MENU_MAIN, "Force Host", HOST_MENU_TYPE_BOOL, &hostMenu.forceHost, 0,
               0, force_host);
    add_option(HOST_MENU_MAIN, "Players to Start", HOST_MENU_TYPE_INT,
               &hostMenu.playersToStart, 1, HOST_MENU_MAX_CLIENTS, set_players_to_start);
    add_option(HOST_MENU_MAIN, "Max Players", HOST_MENU_TYPE_INT, &hostMenu.maxPlayers, 1,
               HOST_MENU_MAX_CLIENTS, set_max_players)
        ->applyOnChange = true;
    HostMenuOption* option = add_option(HOST_MENU_MAIN, "Select Map",
                                        HOST_MENU_TYPE_ACTION, 0, 0, 0, select_map);
    option->lobbyOnly = true;
    option->valueText = map_value_text;
    option = add_option(HOST_MENU_MAIN, "Select Gametype", HOST_MENU_TYPE_ACTION, 0, 0, 0,
                        select_gametype);
    option->lobbyOnly = true;
    option->valueText = gametype_value_text;
    add_option(HOST_MENU_MAIN, "End Game", HOST_MENU_TYPE_ACTION, 0, 0, 0, end_game)
        ->inGameOnly = true;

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
    add_option(HOST_MENU_PATCHES, "Friends As Party", HOST_MENU_TYPE_BOOL,
               &hostMenu.friendsAsParty, 0, 0, nothing);

    init_tab(HOST_MENU_ACCOUNT, "ACCOUNT");
    add_option(HOST_MENU_ACCOUNT, "Quick Recovery", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               host_menu_write_recovery)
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
    add_option(HOST_MENU_ACCOUNT, "Change Name", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               change_name);
    add_option(HOST_MENU_ACCOUNT, "Reset Name", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               reset_name);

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

    init_tab(HOST_MENU_PLAYERS, "PLAYERS");
    for (int i = 0; i < HOST_MENU_MAX_CLIENTS; i++) {
        add_option(HOST_MENU_PLAYERS, "", HOST_MENU_TYPE_ACTION, 0, 0, 0,
                   open_player_modal)  // names are drawn live
            ->visible = player_slot_visible;
    }

    hostMenu.parent[HOST_MENU_PLAYER] = HOST_MENU_PLAYERS;
    add_option(HOST_MENU_PLAYER, "Kick", HOST_MENU_TYPE_ACTION, 0, 0, 0, kick_selected);
    add_option(HOST_MENU_PLAYER, "Ban", HOST_MENU_TYPE_ACTION, 0, 0, 0, ban_selected);

    hostMenu.title[HOST_MENU_STATS_LIST] = "LOAD STATS";
    hostMenu.parent[HOST_MENU_STATS_LIST] =
        HOST_MENU_ACCOUNT;  // filled by open_stats_menu

    hostMenu.parent[HOST_MENU_STATS_FILE] = HOST_MENU_STATS_LIST;
    add_option(HOST_MENU_STATS_FILE, "Load", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               load_selected_stats);
    add_option(HOST_MENU_STATS_FILE, "Delete", HOST_MENU_TYPE_ACTION, 0, 0, 0,
               delete_selected_stats);
    return 0;
}

// ---------------------------------------------------------------------------
// Input (runs in the menu thread)
// ---------------------------------------------------------------------------

// Triangle switches between the lobby's two parties, only in the list itself (the modal
// acts on a member of the shown one).
static bool can_switch_lists(int m, bool inGame) {
    return m == HOST_MENU_PLAYERS && !inGame && host_menu_lobby_parties_both_active();
}

// Square clears the ban list, only in the list itself and only while it holds a name. Not
// limited to the host: in game the list is still the one the lobby checks afterwards.
static bool can_unban_all(int m, bool inGame) {
    return m == HOST_MENU_PLAYERS && (inGame || host_menu_lobby_view_party()) &&
           host_menu_ban_count() > 0;
}

// Set when the menu opens, cleared once every button is up.
static bool waitRelease;

// Next (+1) or previous (-1) tab, wrapping around.
static void switch_tab(int m, int step) {
    int i = (tab_index(m) + step + TAB_COUNT) % TAB_COUNT;
    hostMenu.current = tabs[i];
}

// R1 goes to the next tab, L1 to the previous one. Both in one poll cancel out.
static int shoulder_tab_step(uint32_t pressed) {
    int step = 0;
    if (pressed & CELL_PAD_CTRL_R1) {
        step++;
    }
    if (pressed & CELL_PAD_CTRL_L1) {
        step--;
    }
    return step;
}

void host_menu_ui_handle_input() {
    uint16_t digital1 = hostMenu.pad.button[CELL_PAD_BTN_OFFSET_DIGITAL1];
    uint16_t digital2 = hostMenu.pad.button[CELL_PAD_BTN_OFFSET_DIGITAL2];

    if (!hostMenu.open) {
        if (host_menu_open_combo(digital1, digital2)) {
            // Back on the tab that was open last.
            hostMenu.current = tabs[tab_index(hostMenu.current)];
            cellAtomicStore32(&hostMenu.shoulderTaps, 0);
            hostMenu.open = true;
            waitRelease = true;
            wasInGame = Dvar_GetBool("cl_ingame");
            if (!wasInGame) {
                rescan_lobby_mod();
            }
            sys_timer_usleep(200000);
        }
        return;
    }

    // Consumed on every poll, so a tap while the menu waits for a release doesn't switch
    // tabs later.
    uint32_t shouldersPressed = cellAtomicStore32(&hostMenu.shoulderTaps, 0);
    int tabStep = shoulder_tab_step(shouldersPressed);

    // The open combo includes D-pad left, which would decrement an INT option while held.
    if (waitRelease) {
        if (digital1 == 0 && digital2 == 0) {
            waitRelease = false;
        }
        return;
    }

    bool inGame = Dvar_GetBool("cl_ingame");
    // The menu stays open when a match ends, so the lobby line needs a fresh scan.
    if (wasInGame && !inGame) {
        rescan_lobby_mod();
    }
    wasInGame = inGame;
    hostMenu.current = fresh_menu(hostMenu.current, inGame);
    int m = hostMenu.current;
    HostMenuOption* option = &hostMenu.options[m][hostMenu.cursor[m]];

    // The cursor may sit on an option that got hidden since (e.g. the match started, or
    // the selected player left).
    if (!option_visible(option, inGame)) {
        move_cursor_off_hidden(m, inGame);
        option = &hostMenu.options[m][hostMenu.cursor[m]];
    }

    // Also from a submenu, as the tab bar stays visible there, but not from a modal.
    if (tabStep && !is_modal(m)) {
        switch_tab(m, tabStep);
    } else if (digital1 & CELL_PAD_CTRL_UP) {
        move_cursor(m, -1, inGame);
        sys_timer_usleep(150000);
    } else if (digital1 & CELL_PAD_CTRL_DOWN) {
        move_cursor(m, 1, inGame);
        sys_timer_usleep(150000);
    } else if (digital2 & CELL_PAD_CTRL_CROSS) {
        if (option_visible(option, inGame)) {
            if (option->type == HOST_MENU_TYPE_BOOL) {
                *(bool*)option->value ^= 1;
            }
            option->func();
        }
        sys_timer_usleep(200000);
    } else if (digital2 & CELL_PAD_CTRL_CIRCLE) {
        if (is_tab(m)) {
            close_menu();
        } else {
            hostMenu.current = hostMenu.parent[m];
            sys_timer_usleep(150000);
        }
    } else if (digital2 & CELL_PAD_CTRL_TRIANGLE) {
        if (can_switch_lists(m, inGame)) {
            hostMenu.lobbyShowGameParty ^= 1;
        }
        sys_timer_usleep(200000);
    } else if (digital2 & CELL_PAD_CTRL_SQUARE) {
        if (can_unban_all(m, inGame)) {
            hostMenu.unbanAllPending = true;
        }
        sys_timer_usleep(200000);
    } else if (digital1 & CELL_PAD_CTRL_LEFT) {
        if (option->type == HOST_MENU_TYPE_INT) {
            signed char* value = (signed char*)option->value;
            if (--*value < option->min) {
                *value = option->max;
            }
            if (option->applyOnChange) {
                option->func();
            }
        }
        sys_timer_usleep(125000);
    } else if (digital1 & CELL_PAD_CTRL_RIGHT) {
        if (option->type == HOST_MENU_TYPE_INT) {
            signed char* value = (signed char*)option->value;
            if (++*value > option->max) {
                *value = option->min;
            }
            if (option->applyOnChange) {
                option->func();
            }
        }
        sys_timer_usleep(125000);
    }
}

// ---------------------------------------------------------------------------
// Drawing (called from the Menu_PaintAll hook)
// ---------------------------------------------------------------------------

// Only for slots player_slot_used accepts, the list doesn't show the others.
static const char* player_name(int party, bool inGame, int i) {
    if (inGame) {
        return CG_CLIENTINFO_BASE ? CG_CLIENT_NAME(i) : "";
    }
    return PARTY_MEMBER_NAME(party, i);
}

// Size of the buffer ClanTag_Format writes to, like the lobby list's.
#define CLAN_TAG_MAX 0x80

// The player list's tags and their widths (scaled to ROW_SCALE), built once per frame by
// build_player_rows.
static char playerTags[HOST_MENU_MAX_CLIENTS][CLAN_TAG_MAX];
// The tags without color codes, drawn in the row color under the selection bar.
static char playerPlainTags[HOST_MENU_MAX_CLIENTS][CLAN_TAG_MAX];
static float playerTagWidths[HOST_MENU_MAX_CLIENTS];
// Each row's rank icon (0 when the game has none) and level text ("" for an empty slot).
static void* playerRankIcons[HOST_MENU_MAX_CLIENTS];
static char playerLevels[HOST_MENU_MAX_CLIENTS][4];
// Width of the icon and level column (scaled to ROW_SCALE). Rows with a level are
// indented by it, so the tags and names all start at one x; rows without one start at the
// left edge.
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
// The panel's widest width in the player list since the list was entered or its party
// changed, 0 outside the list. Only the draw code touches these.
static int playerListWidth;
// The party the list showed last frame (0 in game), so the width is refit on a change.
static int playerListParty;

// Rank icon size and the gap after the icon and after the level.
#define RANK_ICON_SIZE 15.0f
#define RANK_GAP 4.0f
// Range of mp/rankIconTable.csv: rankId rows 0-49, prestige columns 0-15.
#define RANK_ICON_MAX_RANK 49
#define RANK_ICON_MAX_PRESTIGE 15

// Copies text without its ^0-^9 color codes and embedded icons into out (outSize bytes,
// NUL-terminated). Reads at most size bytes of text, so it is safe on fixed-size fields
// without a NUL.
static void strip_color_codes(const char* text, int size, char* out, int outSize) {
    int length = 0;
    for (int c = 0; c < size && text[c] && length < outSize - 1; c++) {
        bool caret = text[c] == '^' && c + 1 < size;
        if (caret && text[c + 1] >= '0' && text[c + 1] <= '9') {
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
        out[length++] = text[c];
    }
    out[length] = 0;
}

// "[tag]", "" without a tag. In the lobby colored like in the lobby list (the clan tag
// feature of the party member), in game without any color like on the scoreboard, so the
// player's own color codes are dropped too. out must hold CLAN_TAG_MAX bytes.
static void player_clan_tag(int party, bool inGame, int i, char* out) {
    out[0] = 0;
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

// The info line "Mod: <name>" into line. Returns its width.
static float build_info_line(bool inGame, char* line, int size) {
    // In game the mod of the current match, in the lobby the one the next match will
    // load. Shown without the ".mod" extension. A non-host only knows its own mod, not
    // the server's.
    const char* mod = inGame ? loader.currentModName : lobbyModName;
    const char* label = can_manage_players(inGame) ? "Mod" : "Local mod";
    size_t len = strlen(mod);
    if (len > 4) {
        snprintf(line, size, "%s: %.*s", label, (int)(len - 4), mod);
    } else {
        snprintf(line, size, "%s: None", label);
    }
    return small_text_width(line, SMALL_TEXT_PX);
}

// The rankId (level - 1) and prestige like the lobby list and the scoreboard show them,
// false for an empty slot. Both are clamped, a modded peer can send any value. The clamp
// keeps the level in 3 digits; the rank icon lookup clamps further to the table's range.
static bool player_rank(int party, bool inGame, int i, int* rank, int* prestige) {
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

// Fills row i's rank icon and level text.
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

// Panel sections from top to bottom: title, info line, tabs, list, footer.
typedef struct PanelLayout {
    float left;
    float width;
    float top;
    float tabsTop;    // the 1px divider sits at tabsTop + TAB_HEIGHT
    float listTop;    // top of the first row
    float footerTop;  // the 1px divider above the footer
    float bottom;
} PanelLayout;

// rows may be fractional while the panel resizes.
static PanelLayout panel_layout(float width, float rows) {
    PanelLayout layout;
    layout.width = width;
    layout.left = PANEL_CENTER_X - width / 2;
    layout.top = PANEL_TOP;
    layout.tabsTop = layout.top + TITLE_HEIGHT + INFO_HEIGHT;
    layout.listTop = layout.tabsTop + TAB_HEIGHT + 1 + LIST_PADDING;
    layout.footerTop = layout.listTop + rows * ROW_HEIGHT + LIST_PADDING;
    layout.bottom = layout.footerTop + 1 + FOOTER_HEIGHT;
    return layout;
}

// Rounded up to an even whole number within the panel limits, so the panel centered at
// PANEL_CENTER_X stays pixel aligned.
static int panel_width(float content) {
    int width = (int)content;
    if (width < content) {
        width++;  // ceil (content >= 0)
    }
    width = (width + 1) & ~1;  // round up to even
    if (width < PANEL_MIN_WIDTH) {
        width = PANEL_MIN_WIDTH;
    }
    if (width > PANEL_MAX_WIDTH) {
        width = PANEL_MAX_WIDTH;
    }
    return width;
}

// Text with extra space between the characters.
static void draw_spaced_text(const char* text, void* textFont, float x, float y,
                             float scale, float spacing, const float* color) {
    char c[2] = {0, 0};
    for (; *text; text++) {
        c[0] = *text;
        draw_text_font(c, textFont, x, y, scale, color);
        x += text_width_font(c, textFont, scale) + spacing;
    }
}

// The tab labels with the gaps between them, as draw_header lays them out.
static float tab_bar_width() {
    float width = (TAB_COUNT - 1) * TAB_GAP;
    for (int i = 0; i < TAB_COUNT; i++) {
        width += text_width(hostMenu.title[tabs[i]], TAB_SCALE);
    }
    return width;
}

// Title, info line and the tab bar with activeTab (index in tabs) highlighted.
static void draw_header(const PanelLayout* layout, const char* info, int activeTab) {
    float x = layout->left + PANEL_PADDING;
    draw_spaced_text("SILINIUM", font, x,
                     text_baseline(layout->top, TITLE_HEIGHT, TITLE_SCALE), TITLE_SCALE,
                     TITLE_SPACING, white);

    float infoY = small_baseline(layout->top + TITLE_HEIGHT, INFO_HEIGHT, SMALL_TEXT_PX);
    draw_small_text(info, x, infoY, SMALL_TEXT_PX, valueColor);

    // Tab positions relative to the panel's left edge, so a resizing panel doesn't make
    // the underline lag behind.
    float tabX[TAB_COUNT];
    float tabWidth[TAB_COUNT];
    for (int i = 0; i < TAB_COUNT; i++) {
        tabX[i] = x - layout->left;
        tabWidth[i] = text_width(hostMenu.title[tabs[i]], TAB_SCALE);
        x += tabWidth[i] + TAB_GAP;
    }
    static Tween underlineX;
    static Tween underlineWidth;
    float lineX = layout->left + tween_follow(&underlineX, tabX[activeTab], ANIM_PAGE_US);
    float lineWidth = tween_follow(&underlineWidth, tabWidth[activeTab], ANIM_PAGE_US);

    // Only the normal font is registered, so the active tab is white instead of bold. A
    // label turns white as far as the gliding underline covers it.
    float tabY = text_baseline(layout->tabsTop, TAB_HEIGHT, TAB_SCALE);
    float dividerY = layout->tabsTop + TAB_HEIGHT;
    for (int i = 0; i < TAB_COUNT; i++) {
        float labelX = layout->left + tabX[i];
        float coveredLeft = labelX > lineX ? labelX : lineX;
        float labelRight = labelX + tabWidth[i];
        float lineRight = lineX + lineWidth;
        float coveredRight = labelRight < lineRight ? labelRight : lineRight;
        float coverage = 0;
        if (tabWidth[i] > 0) {
            coverage = clamp01((coveredRight - coveredLeft) / tabWidth[i]);
        }
        float color[4];
        mix_color(color, mutedColor, white, coverage);
        draw_text(hostMenu.title[tabs[i]], labelX, tabY, TAB_SCALE, color);
    }
    draw_shader(lineX, dividerY - TAB_UNDERLINE, lineWidth, TAB_UNDERLINE, selection,
                whiteMaterial);
    draw_shader(layout->left, dividerY, layout->width, 1, divider, whiteMaterial);
}

// The title of a submenu page, right in the title row, as the tab bar only names tabs.
static void draw_page_label(const PanelLayout* layout, int page) {
    const char* title = hostMenu.title[page];
    if (is_tab(page) || !title) {
        return;
    }
    float right = layout->left + layout->width - PANEL_PADDING;
    draw_small_text(title, right - small_text_width(title, SMALL_TEXT_PX),
                    small_baseline(layout->top, TITLE_HEIGHT, SMALL_TEXT_PX),
                    SMALL_TEXT_PX, mutedColor);
}

// Controls on the left, position on the right.
static void draw_footer(const PanelLayout* layout, const char* controls,
                        const char* position) {
    draw_shader(layout->left, layout->footerTop, layout->width, 1, divider,
                whiteMaterial);
    float y = small_baseline(layout->footerTop + 1, FOOTER_HEIGHT, SMALL_TEXT_PX);
    draw_small_text(controls, layout->left + PANEL_PADDING, y, SMALL_TEXT_PX, mutedColor);
    float right = layout->left + layout->width - PANEL_PADDING;
    draw_small_text(position, right - small_text_width(position, SMALL_TEXT_PX), y,
                    SMALL_TEXT_PX, mutedColor);
}

// The value each toggle showed last frame and when it last flipped, so a flip eases the
// core in or out.
static bool shownToggle[HOST_MENU_MAX_MENUS][HOST_MENU_MAX_OPTIONS];
static system_time_t toggleTime[HOST_MENU_MAX_MENUS][HOST_MENU_MAX_OPTIONS];

// Takes the current values as shown, so a toggle changed while its page was hidden
// (for example by Load Stats) does not animate when the page appears.
static void sync_toggles() {
    for (int menu = 0; menu < HOST_MENU_MAX_MENUS; menu++) {
        for (int option = 0; option < hostMenu.optionCount[menu]; option++) {
            HostMenuOption* o = &hostMenu.options[menu][option];
            if (o->type == HOST_MENU_TYPE_BOOL) {
                shownToggle[menu][option] = *(bool*)o->value;
            }
        }
    }
}

// 0 (off) .. 1 (on), easing after a flip.
static float toggle_amount(int m, int i, bool on) {
    if (on != shownToggle[m][i]) {
        shownToggle[m][i] = on;
        toggleTime[m][i] = frameTime;
    }
    float t = ease_out(anim_progress(toggleTime[m][i], ANIM_TOGGLE_US));
    return on ? t : 1 - t;
}

// On: border, gap and a filled core. Off: only the border. Dark on the selection bar,
// where blue would vanish. on and selected are 0..1 while they animate; the core grows
// from the center.
static void draw_toggle(float x, float y, float on, float selected) {
    float color[4];
    mix_color(color, toggleOff, selection, on);
    mix_color(color, color, selectedText, selected);
    draw_outline(x, y, TOGGLE_SIZE, TOGGLE_SIZE, TOGGLE_BORDER, color);
    if (on > 0) {
        float inset = TOGGLE_BORDER * 2;
        float core = (TOGGLE_SIZE - inset * 2) * on;
        float offset = (TOGGLE_SIZE - core) / 2;
        draw_shader(x + offset, y + offset, core, core, color, whiteMaterial);
    }
}

// How much the selection bar at barRow covers row: 1 when it sits on it, 0 a row away.
static float bar_overlap(float barRow, int row) {
    float distance = barRow - row;
    return clamp01(1 - (distance < 0 ? -distance : distance));
}

// Whether the row at rowTop starts at or below bottom, so it and every later row
// are cut off while the panel grows or shrinks past them.
static bool row_hidden(float rowTop, float bottom) { return rowTop >= bottom + 0.5f; }

// Opacity of a row's text with its baseline at y: 1 while the row is above bottom, 0 once
// the baseline reaches it, so text, which can't be clipped, never reaches the footer
// divider LIST_PADDING below (that descenders fit in that gap is unverified).
static float row_text_reveal(float y, float bottom) {
    float fade = (ROW_HEIGHT - fontHeight * ROW_SCALE * TEXT_CAP_RATIO) / 2;
    return fade > 0 ? clamp01((bottom + 0.5f - y) / fade) : 1;
}

// Ends the reveal band at bottom if it reaches further; returns its previous end.
static float clip_reveal_bottom(float bottom) {
    float previous = revealBottom;
    if (bottom < revealBottom) {
        revealBottom = bottom;
    }
    return previous;
}

// When each row of the shown list page came into view. The rows in view right at a page
// switch come in with the page; rows the growing panel uncovers later fade in on their
// own, so they don't pop up at full opacity. Rows first drawn while the menu opens also
// come in with the page: the switch frame of an open draws only the line, no rows.
#define LIST_MAX_ROWS                                                      \
    (HOST_MENU_MAX_OPTIONS > HOST_MENU_MAX_CLIENTS ? HOST_MENU_MAX_OPTIONS \
                                                   : HOST_MENU_MAX_CLIENTS)
typedef struct RowFade {
    bool shown;
    system_time_t since;
} RowFade;
static RowFade rowFades[LIST_MAX_ROWS];
static system_time_t rowFadesPageTime;
// Set while the open animation runs.
static bool panelOpening;

static void row_fades_reset() {
    for (int i = 0; i < LIST_MAX_ROWS; i++) {
        rowFades[i].shown = false;
    }
    rowFadesPageTime = frameTime;
}

// Opacity of row as it fades in; 1 without fades (the page leaving after a switch).
static float row_fade_in(RowFade* fades, int row) {
    if (!fades || row >= LIST_MAX_ROWS) {
        return 1;
    }
    RowFade* fade = &fades[row];
    if (!fade->shown) {
        fade->shown = true;
        bool withPage = snapAnimations || panelOpening || frameTime == rowFadesPageTime;
        fade->since = withPage ? 0 : frameTime;
    }
    // Soft start, so the row doesn't jump to half opacity in its first frames.
    return ease_in_out(anim_progress(fade->since, ANIM_ROW_FADE_US));
}

// Rows from row on are out of view, so they fade in again when they come back.
static void row_fades_hide_from(RowFade* fades, int row) {
    if (!fades) {
        return;
    }
    for (int i = row; i < LIST_MAX_ROWS; i++) {
        fades[i].shown = false;
    }
}

// Row of the cursor among the visible options of menu m.
static int cursor_row(int m, bool inGame) {
    int row = 0;
    for (int i = 0; i < hostMenu.cursor[m]; i++) {
        if (option_visible(&hostMenu.options[m][i], inGame)) {
            row++;
        }
    }
    return row;
}

// The visible options of menu m as rows of a list spanning left..left + width, the first
// row's top at top. The selection bar sits at barRow (fractional while it slides). Rows
// reaching below bottom (the panel is resizing) are clipped there, their text fades out
// before it. The row content is moved sideways by shift, the selection bar is not, so it
// never leaves the list. fades (0 for none) fades rows in as they come into view.
static void draw_options(int m, bool inGame, float left, float width, float shift,
                         float top, float barRow, float bottom, RowFade* fades) {
    float bandBottom = clip_reveal_bottom(bottom + 0.5f);
    if (visible_option_count(m, inGame)) {
        draw_shader(left, top + barRow * ROW_HEIGHT, width, ROW_HEIGHT, selection,
                    whiteMaterial);
    }
    left += shift;
    float right = left + width - PANEL_PADDING;
    int row = 0;
    for (int i = 0; i < hostMenu.optionCount[m]; i++) {
        HostMenuOption* option = &hostMenu.options[m][i];
        if (!option_visible(option, inGame)) {
            continue;
        }

        float rowTop = top + row * ROW_HEIGHT;
        if (row_hidden(rowTop, bottom)) {
            break;
        }
        float y = text_baseline(rowTop, ROW_HEIGHT, ROW_SCALE);
        float listAlpha = drawAlpha;
        drawAlpha *= row_text_reveal(y, bottom) * row_fade_in(fades, row);
        bool selected = hostMenu.cursor[m] == i;
        // Text darkens as far as the bar slides under it, so it never goes dark on dark.
        float covered = bar_overlap(barRow, row);
        float textColor[4];
        mix_color(textColor, white, selectedText, covered);
        draw_text(option->text, left + PANEL_PADDING, y, ROW_SCALE, textColor);

        char value[32] = "";
        switch (option->type) {
            case HOST_MENU_TYPE_SUBMENU:
                draw_shader(right - ARROW_SIZE, rowTop + (ROW_HEIGHT - ARROW_SIZE) / 2,
                            ARROW_SIZE, ARROW_SIZE, textColor, arrowMaterial);
                break;
            case HOST_MENU_TYPE_INT:
                snprintf(value, sizeof(value), selected ? "< %i >" : "%i",
                         *(signed char*)option->value);
                break;
            case HOST_MENU_TYPE_BOOL:
                draw_toggle(right - TOGGLE_SIZE, rowTop + (ROW_HEIGHT - TOGGLE_SIZE) / 2,
                            toggle_amount(m, i, *(bool*)option->value), covered);
                break;
            default:
                break;
        }
        if (option->valueText) {
            option->valueText(value, sizeof(value));
        }

        if (*value) {
            float color[4];
            mix_color(color, valueColor, selectedText, covered);
            draw_text(value, right - text_width(value, ROW_SCALE), y, ROW_SCALE, color);
        }
        drawAlpha = listAlpha;
        row++;
    }
    row_fades_hide_from(fades, row);
    revealBottom = bandBottom;
}

// The phases of the open and close animation at progress (0..1, linear): first a line
// grows sideways by lineGrow, then the box opens up and down from it by expand.
static void open_phases(float progress, float* lineGrow, float* expand) {
    *lineGrow = ease_in_out(clamp01(progress / ANIM_OPEN_LINE_SHARE));
    *expand = ease_in_out(
        clamp01((progress - ANIM_OPEN_LINE_SHARE) / (1 - ANIM_OPEN_LINE_SHARE)));
}

// The line of the open animation, centered at centerY in a box width wide. Fades as the
// box opens, so it doesn't sit on top of the content.
static void draw_open_line(float centerY, float width, float lineGrow, float expand) {
    if (expand >= 1) {
        return;
    }
    float lineWidth = width * lineGrow;
    float outerAlpha = drawAlpha;
    drawAlpha *= 1 - expand;
    draw_shader(PANEL_CENTER_X - lineWidth / 2, centerY - ANIM_OPEN_LINE_HEIGHT / 2,
                lineWidth, ANIM_OPEN_LINE_HEIGHT, selection, whiteMaterial);
    drawAlpha = outerAlpha;
}

// The modal's own controls below its options, inside its border.
static void draw_modal_footer(float left, float width, float footerTop) {
    draw_shader(left, footerTop, width, 1, divider, whiteMaterial);
    draw_small_text(MODAL_CONTROLS, left + PANEL_PADDING,
                    small_baseline(footerTop + 1, FOOTER_HEIGHT, SMALL_TEXT_PX),
                    SMALL_TEXT_PX, mutedColor);
}

// Rows a modal shows at most, so it fits on screen; a longer list scrolls.
#define MODAL_MAX_ROWS 11

// The options of modalMenu centered on centerY, with its controls in a footer of its own.
// lineGrow and expand open and close it like the panel, barRow is its selection bar and
// scroll the first row shown (both fractional while they slide).
static void draw_modal(float centerY, int modalMenu, const char* title, bool inGame,
                       float lineGrow, float expand, float barRow, float scroll) {
    int rows = visible_option_count(modalMenu, inGame);
    if (rows > MODAL_MAX_ROWS) {
        rows = MODAL_MAX_ROWS;
    }
    float listHeight = rows * ROW_HEIGHT + LIST_PADDING;
    float height = TOGGLE_BORDER + MODAL_TITLE_HEIGHT + listHeight + 1 + FOOTER_HEIGHT +
                   TOGGLE_BORDER;
    // Wide enough for the controls, their glyph widths are only known at runtime.
    float width = small_text_width(MODAL_CONTROLS, SMALL_TEXT_PX) + PANEL_PADDING * 2 +
                  TOGGLE_BORDER * 2;
    if (width < MODAL_WIDTH) {
        width = MODAL_WIDTH;
    }
    // And for its longest option, the mod list holds folder names of any width.
    for (int i = 0; i < hostMenu.optionCount[modalMenu]; i++) {
        float optionWidth = text_width(hostMenu.options[modalMenu][i].text, ROW_SCALE) +
                            PANEL_PADDING * 2 + TOGGLE_BORDER * 2;
        if (width < optionWidth) {
            width = optionWidth;
        }
    }
    float y = centerY - height / 2;
    float left = PANEL_CENTER_X - width / 2;
    float listTop = y + TOGGLE_BORDER + MODAL_TITLE_HEIGHT;
    float footerTop = listTop + listHeight;

    draw_open_line(centerY, width, lineGrow, expand);
    if (expand <= 0) {
        return;
    }
    // Within the band it is already limited to, as the panel may still be opening.
    float outerTop = revealTop;
    float outerBottom = revealBottom;
    float halfHeight = height / 2 * expand;
    if (centerY - halfHeight > revealTop) {
        revealTop = centerY - halfHeight;
    }
    if (centerY + halfHeight < revealBottom) {
        revealBottom = centerY + halfHeight;
    }
    draw_shader(left, y, width, height, modalBackground, whiteMaterial);
    draw_outline(left, y, width, height, TOGGLE_BORDER, selection);
    draw_text(title, PANEL_CENTER_X - text_width(title, MODAL_TITLE_SCALE) / 2,
              text_baseline(y + TOGGLE_BORDER, MODAL_TITLE_HEIGHT, MODAL_TITLE_SCALE),
              MODAL_TITLE_SCALE, white);
    // Inside the border, so the selection bar doesn't cover it.
    float innerLeft = left + TOGGLE_BORDER;
    float innerWidth = width - TOGGLE_BORDER * 2;
    // Rows scrolled above the list are cut at its top, the rest by draw_options.
    if (listTop > revealTop) {
        revealTop = listTop;
    }
    draw_options(modalMenu, inGame, innerLeft, innerWidth, 0,
                 listTop - scroll * ROW_HEIGHT, barRow, footerTop - LIST_PADDING, 0);
    draw_modal_footer(innerLeft, innerWidth, footerTop);
    revealTop = outerTop;
    revealBottom = outerBottom;
}

// The modal over the list it was opened from: opens like the panel, and closes like it
// when it is left, also when its list is left with it (Load goes to ACCOUNT). Its
// selection bar slides like the list's. The duration is that of the running animation,
// as for the panel.
static int shownModal = -1;
static bool modalClosing;
static Tween modalOpen = {.linear = true};
static int modalOpenDuration = ANIM_OPEN_US;
static Tween modalBar;
// The first row the modal shows; it only moves when the cursor leaves the window.
static int modalFirstRow;
static Tween modalScroll;
// Frozen while the modal closes: by then a delete may have rebuilt the stats list (and
// clamped its cursor) or a kick emptied the slot, so the live title would switch to
// someone or something else.
static char modalTitle[32];
// The center of the panel, frozen like the title: after Load the panel resizes to ACCOUNT
// while the modal closes, so a center that follows the panel's bottom would move the
// collapsing modal with it (a kick can shrink the list too).
static float modalCenterY;

// Keeps the cursor of modal m inside the MODAL_MAX_ROWS rows from modalFirstRow.
static void update_modal_first_row(int m, bool inGame) {
    int row = cursor_row(m, inGame);
    if (row < modalFirstRow) {
        modalFirstRow = row;
    } else if (row >= modalFirstRow + MODAL_MAX_ROWS) {
        modalFirstRow = row - MODAL_MAX_ROWS + 1;
    }
    int last = visible_option_count(m, inGame) - MODAL_MAX_ROWS;
    if (modalFirstRow > last) {
        modalFirstRow = last;
    }
    if (modalFirstRow < 0) {
        modalFirstRow = 0;
    }
}

// Darkens the panel behind the modal by amount (0..1).
static void draw_modal_dim(const PanelLayout* layout, float amount) {
    float outerAlpha = drawAlpha;
    drawAlpha *= amount;
    draw_shader(layout->left, layout->top, layout->width, layout->bottom - layout->top,
                modalDim, whiteMaterial);
    drawAlpha = outerAlpha;
}

static void draw_modal_animated(const PanelLayout* layout, int m, int party,
                                bool inGame) {
    bool modal = is_modal(m);
    if (modal && (m != shownModal || modalClosing)) {
        // A reopen during the close continues from the state on screen.
        if (m != shownModal) {
            tween_snap(&modalOpen, 0);
        }
        shownModal = m;
        modalClosing = false;
        tween_to(&modalOpen, 1, modalOpenDuration);
        modalOpenDuration = ANIM_OPEN_US;
        tween_snap(&modalBar, cursor_row(m, inGame));
        modalFirstRow = 0;
        update_modal_first_row(m, inGame);
        tween_snap(&modalScroll, modalFirstRow);
    } else if (!modal && shownModal != -1 && !modalClosing) {
        modalClosing = true;
        tween_to(&modalOpen, 0, modalOpenDuration);
        modalOpenDuration = ANIM_CLOSE_US;
    }
    if (shownModal == -1) {
        return;
    }
    float progress = tween_value(&modalOpen, modalOpenDuration);
    if (modalClosing && progress <= 0) {
        shownModal = -1;
        return;
    }

    float barRow =
        tween_follow(&modalBar, cursor_row(shownModal, inGame), ANIM_SCROLL_US);
    if (!modalClosing) {
        update_modal_first_row(shownModal, inGame);
        const char* title =
            shownModal == HOST_MENU_PLAYER
                ? player_name(party, inGame, hostMenu.cursor[HOST_MENU_PLAYERS])
            : shownModal == HOST_MENU_MOD_LIST
                ? "SELECT MOD"
                : hostMenu
                      .options[HOST_MENU_STATS_LIST]
                              [hostMenu.cursor[HOST_MENU_STATS_LIST]]
                      .text;
        snprintf(modalTitle, sizeof(modalTitle), "%s", title);
        modalCenterY = (layout->top + layout->bottom) / 2;
    }
    draw_modal_dim(layout, ease_in_out(progress));
    float lineGrow;
    float expand;
    open_phases(progress, &lineGrow, &expand);
    float scroll = tween_follow(&modalScroll, modalFirstRow, ANIM_SCROLL_US);
    draw_modal(modalCenterY, shownModal, modalTitle, inGame, lineGrow, expand, barRow,
               scroll);
}

#define STATUS_SCALE 0.5f

// Baseline of the status at the top left: at the top, or below the overlay bar.
static float status_baseline(bool belowBar) {
    if (!belowBar) {
        return 20;
    }
    // draw_text_box's border reaches 3 above the text.
    return BAR_Y + BAR_HEIGHT + BAR_STATUS_GAP + 3 + fontHeight * STATUS_SCALE;
}

// Drawn at the top left, below the overlay bar while it is shown (Save Stats closes the
// menu for the keyboard, so the bar may change under it). A status on screen eases to a
// new place, a new one appears directly in its place.
static Tween statusY;

static void draw_status(bool belowBar) {
    float y = status_baseline(belowBar);
    char text[sizeof(statusText)];
    sys_lwmutex_lock(&statusMutex, 0);
    system_time_t time = statusTime;
    memcpy(text, statusText, sizeof(text));
    sys_lwmutex_unlock(&statusMutex);
    system_time_t age = frameTime - time;
    if (!time || age > STATUS_DURATION_US) {
        tween_snap(&statusY, y);
        return;
    }
    // Not tween_follow: the frame the menu opens snaps, and the move up should ease.
    tween_to(&statusY, y, ANIM_PAGE_US);
    float fadeIn = clamp01((float)age / ANIM_STATUS_IN_US);
    float fadeOut = clamp01((float)(STATUS_DURATION_US - age) / ANIM_STATUS_OUT_US);
    drawAlpha = fadeIn < fadeOut ? fadeIn : fadeOut;
    draw_text_box(text, 10, tween_value(&statusY, ANIM_PAGE_US), STATUS_SCALE);
    drawAlpha = 1;
}

// Builds every row's rank, tag and their widths for the draw loop and returns the panel
// width: wide enough for the longest "icon level [tag]name" row plus padding, within the
// panel limits, so a long tag from a modded peer can't push the panel off screen (its row
// overflows instead).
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
    for (int i = 0; i < HOST_MENU_MAX_CLIENTS; i++) {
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
    for (int i = 0; i < HOST_MENU_MAX_CLIENTS; i++) {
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

// The player rows, "Not in a lobby" outside a lobby or "No players" for an empty list.
// The selection bar, the row limit, shift and fades work like in draw_options.
static void draw_player_list(const PanelLayout* layout, float shift, int party,
                             bool inGame, bool notHost, float barRow, RowFade* fades) {
    float bottom = layout->footerTop - LIST_PADDING;
    float left = layout->left + shift;
    const char* empty = notHost ? "Not in a lobby"
                        : !visible_option_count(HOST_MENU_PLAYERS, inGame) ? "No players"
                                                                           : 0;
    if (empty) {
        draw_text(empty, left + PANEL_PADDING,
                  text_baseline(layout->listTop, ROW_HEIGHT, ROW_SCALE), ROW_SCALE,
                  white);
        row_fades_hide_from(fades, 0);
        return;
    }
    float bandBottom = clip_reveal_bottom(bottom + 0.5f);
    draw_shader(layout->left, layout->listTop + barRow * ROW_HEIGHT, layout->width,
                ROW_HEIGHT, selection, whiteMaterial);
    // Tag and name are drawn apart, so the ^7 that ends a colored tag doesn't turn the
    // selected name white. The colored tag crossfades to its plain copy as the bar covers
    // the row: its color codes override the row color, so it wouldn't go dark otherwise.
    // Only occupied slots get a row.
    int row = 0;
    for (int i = 0; i < HOST_MENU_MAX_CLIENTS; i++) {
        if (!player_slot_used(party, inGame, i)) {
            continue;
        }
        float rowTop = layout->listTop + row * ROW_HEIGHT;
        if (row_hidden(rowTop, bottom)) {
            break;
        }
        float y = text_baseline(rowTop, ROW_HEIGHT, ROW_SCALE);
        float listAlpha = drawAlpha;
        drawAlpha *= row_text_reveal(y, bottom) * row_fade_in(fades, row);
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
    row_fades_hide_from(fades, row);
    revealBottom = bandBottom;
}

// \x05 is L1, \x06 is R1.
#define TAB_HINT "\x05\x06 Tab"

// The footer's controls for menu m.
static void build_controls(int m, bool inGame, bool notHost, bool viewOnly, char* out,
                           int size) {
    if (!is_tab(m)) {
        snprintf(out, size, "\x14\x15 Scroll  \x01 Select  \x02 Back  " TAB_HINT);
        return;
    }
    const char* exitHint = "\x02 Exit  " TAB_HINT;
    if (m != HOST_MENU_PLAYERS) {
        snprintf(out, size, "\x14\x15\x16\x17 Scroll/Rotate  \x01 Select  %s", exitHint);
        return;
    }
    if (notHost) {
        snprintf(out, size, "%s", exitHint);
        return;
    }
    const char* switchHint = can_switch_lists(m, inGame) ? "  \x04 Switch List" : "";
    // \x03 as the Square glyph is inferred from \x01 Cross, \x02 Circle and \x04 Triangle
    // (unverified).
    char unbanHint[32] = "";
    if (can_unban_all(m, inGame)) {
        snprintf(unbanHint, sizeof(unbanHint), "  \x03 Unban All (%i)",
                 host_menu_ban_count());
    }
    snprintf(out, size, "\x14\x15 Scroll%s%s%s  %s", viewOnly ? "" : "  \x01 Select",
             switchHint, unbanHint, exitHint);
}

// The list page the panel shows (a tab or the Load Stats list), and how it came in:
// from the right (+1) when going to the next tab or into a submenu, from the left (-1)
// otherwise.
static int shownPage = -1;
static int pageDirection;
static system_time_t pageTime;
static Tween panelWidth = {.easeInOut = true};
static Tween panelRows = {.easeInOut = true};
static Tween listBar;

// A list page as drawn, kept so the previous one can fade out after a switch. menu is -1
// when there is none.
typedef struct ListPage {
    int menu;
    int party;
    bool notHost;
    float barRow;
} ListPage;
static ListPage lastPage = {.menu = -1};
static ListPage leavingPage = {.menu = -1};

static void draw_list(const PanelLayout* layout, const ListPage* page, float shift,
                      bool inGame, RowFade* fades) {
    if (page->menu == HOST_MENU_PLAYERS) {
        draw_player_list(layout, shift, page->party, inGame, page->notHost, page->barRow,
                         fades);
        return;
    }
    draw_options(page->menu, inGame, layout->left, layout->width, shift, layout->listTop,
                 page->barRow, layout->footerTop - LIST_PADDING, fades);
}

static int page_direction(int from, int to) {
    // Between tabs, also from a submenu, the page follows the tab order.
    if (tab_index(from) != tab_index(to)) {
        int step = (tab_index(to) - tab_index(from) + TAB_COUNT) % TAB_COUNT;
        return step == 1 ? 1 : -1;
    }
    return hostMenu.parent[from] == to ? -1 : 1;
}

// The open panel while it opens or closes: first a line in its vertical center grows
// sideways by lineGrow, then the panel opens up and down from it by expand (both 0..1).
static void draw_panel(float lineGrow, float expand) {
    bool inGame = Dvar_GetBool("cl_ingame");
    int m = fresh_menu(hostMenu.current, inGame);
    // The player modal is drawn over the player list, so the panel keeps showing the
    // list.
    bool players = m == HOST_MENU_PLAYERS || m == HOST_MENU_PLAYER;
    // The stats modal is drawn over the stats list the same way.
    bool stats = m == HOST_MENU_STATS_LIST || m == HOST_MENU_STATS_FILE;
    // And the mod modal over the settings tab.
    int boxMenu = players                   ? HOST_MENU_PLAYERS
                  : stats                   ? HOST_MENU_STATS_LIST
                  : m == HOST_MENU_MOD_LIST ? HOST_MENU_SETTINGS
                                            : m;
    // Clients see the list too, only the host can open the player modal.
    int party = (players && !inGame) ? host_menu_lobby_view_party() : 0;
    bool notHost = players && !inGame && !party;  // not in a lobby
    bool viewOnly = players && !notHost && !can_manage_players(inGame);

    char controls[128];
    // The list's controls also under a modal, which shows its own.
    build_controls(boxMenu, inGame, notHost, viewOnly, controls, sizeof(controls));
    // With both parties active the position names the list shown.
    char position[32] = "";
    if (!notHost && visible_option_count(boxMenu, inGame)) {
        bool bothLists = players && !inGame && host_menu_lobby_parties_both_active();
        const char* list = !bothLists                    ? ""
                           : hostMenu.lobbyShowGameParty ? "Party  "
                                                         : "Lobby  ";
        snprintf(position, sizeof(position), "%s%i / %i", list,
                 cursor_row(boxMenu, inGame) + 1, visible_option_count(boxMenu, inGame));
    }
    char info[80];
    float infoWidth = build_info_line(inGame, info, sizeof(info));
    float footerWidth = small_text_width(controls, SMALL_TEXT_PX) + PANEL_PADDING +
                        small_text_width(position, SMALL_TEXT_PX);
    float contentWidth = infoWidth > footerWidth ? infoWidth : footerWidth;
    float tabsWidth = tab_bar_width();
    if (tabsWidth > contentWidth) {
        contentWidth = tabsWidth;
    }
    int width = panel_width(contentWidth + PANEL_PADDING * 2);

    // The player list grows around the center, so the tabs and the modal stay centered.
    // It keeps its widest width until the list is left, so names don't shift sideways
    // when a long-named player leaves.
    if (players && !notHost) {
        if (party != playerListParty) {
            playerListParty = party;
            playerListWidth = 0;  // fit the panel to the new list
        }
        int w = build_player_rows(party, inGame);
        if (w > playerListWidth) {
            playerListWidth = w;
        }
        if (playerListWidth > width) {
            width = playerListWidth;
        }
    } else {
        playerListWidth = 0;
    }

    if (snapAnimations || boxMenu != shownPage) {
        sync_toggles();
    }
    if (boxMenu != shownPage) {
        bool slideIn = shownPage != -1 && !snapAnimations;
        pageDirection = slideIn ? page_direction(shownPage, boxMenu) : 0;
        pageTime = slideIn ? frameTime : 0;
        leavingPage = lastPage;
        if (!slideIn) {
            leavingPage.menu = -1;
        }
        shownPage = boxMenu;
        tween_snap(&listBar, cursor_row(boxMenu, inGame));
        row_fades_reset();
    }
    int rows = visible_option_count(boxMenu, inGame);
    if (notHost || !rows) {
        rows = 1;  // "Not in a lobby" / "No players"
    }
    float barRow = tween_follow(&listBar, cursor_row(boxMenu, inGame), ANIM_SCROLL_US);
    PanelLayout layout = panel_layout(tween_follow(&panelWidth, width, ANIM_RESIZE_US),
                                      tween_follow(&panelRows, rows, ANIM_RESIZE_US));
    // Also while only the line shows, so a page switch then doesn't fade out a stale one.
    lastPage = (ListPage){boxMenu, party, notHost, barRow};

    float centerY = (layout.top + layout.bottom) / 2;
    draw_open_line(centerY, layout.width, lineGrow, expand);
    if (expand <= 0) {
        drawAlpha = 1;
        return;
    }
    float halfHeight = (layout.bottom - layout.top) / 2 * expand;
    revealTop = centerY - halfHeight;
    revealBottom = centerY + halfHeight;

    drawAlpha = 1;
    draw_shader(layout.left, layout.top, layout.width, layout.bottom - layout.top,
                panelBackground, whiteMaterial);
    draw_header(&layout, info, tab_index(m));
    draw_footer(&layout, controls, position);

    // The previous page's rows fade out quickly, sliding the other way, so the panel
    // doesn't sit empty while it resizes.
    float fadeOut = ease_out(anim_progress(pageTime, ANIM_PAGE_OUT_US));
    if (leavingPage.menu != -1 && fadeOut < 1) {
        drawAlpha = 1 - fadeOut;
        draw_list(&layout, &leavingPage, -pageDirection * fadeOut * ANIM_PAGE_SLIDE,
                  inGame, 0);
    }

    // A new page's rows fade in while their content slides into place. The selection bar
    // only fades, so it stays inside the panel.
    float page = ease_out(anim_progress(pageTime, ANIM_PAGE_US));
    float shift = pageDirection * (1 - page) * ANIM_PAGE_SLIDE;
    drawAlpha = page;
    draw_page_label(&layout, boxMenu);
    draw_list(&layout, &lastPage, shift, inGame, rowFades);
    // Once the panel is fully open the modal isn't clipped to the band; while it opens or
    // closes, the modal is clipped with it.
    if (expand >= 1) {
        reset_reveal_band();
    }
    drawAlpha = expand;
    draw_modal_animated(&layout, m, party, inGame);
    drawAlpha = 1;
    reset_reveal_band();
}

// Last state of hostMenu.open and how far the panel is open (0..1), for the open and
// close animation. The duration is that of the running animation (open and close
// differ). Linear, each phase of draw_panel eases on its own.
static bool shownOpen;
static Tween menuOpen = {.linear = true};
static int menuOpenDuration = ANIM_OPEN_US;

static void draw_panel_animated(float progress) {
    float lineGrow;
    float expand;
    open_phases(progress, &lineGrow, &expand);
    panelOpening = shownOpen && progress < 1;
    draw_panel(lineGrow, expand);
}

// Width of a value with every digit as "0", so a value keeps its place while its digits
// change (the font's digits aren't all equally wide).
static float value_slot_width(const char* value, float px) {
    char zeros[16];
    snprintf(zeros, sizeof(zeros), "%s", value);
    for (char* c = zeros; *c; c++) {
        if (*c >= '0' && *c <= '9') {
            *c = '0';
        }
    }
    return small_text_width(zeros, px);
}

// One performance segment ("FRAME 17/18 ms") at x, unit may be empty. Returns its width,
// draws it only with draw.
static float bar_segment(const char* label, const char* value, const char* unit, float x,
                         float baseline, bool draw) {
    float labelWidth = small_text_width(label, BAR_LABEL_PX);
    float slot = value_slot_width(value, BAR_VALUE_PX);
    float valueWidth = small_text_width(value, BAR_VALUE_PX);
    if (slot < valueWidth) {
        slot = valueWidth;
    }
    float width = labelWidth + BAR_LABEL_GAP + slot;
    if (draw) {
        draw_small_text(label, x, baseline, BAR_LABEL_PX, mutedColor);
        // Right-aligned in its slot, so the digits stay put.
        draw_small_text(value, x + width - valueWidth, baseline, BAR_VALUE_PX, white);
    }
    if (*unit) {
        if (draw) {
            draw_small_text(unit, x + width + BAR_LABEL_GAP, baseline, BAR_LABEL_PX,
                            mutedColor);
        }
        width += BAR_LABEL_GAP + small_text_width(unit, BAR_LABEL_PX);
    }
    return width;
}

// A row of performance segments being measured or drawn.
typedef struct BarRow {
    float x;
    float baseline;
    bool draw;
    float width;  // so far
} BarRow;

static void bar_add_segment(BarRow* row, const char* label, const char* value,
                            const char* unit) {
    if (row->width > 0) {
        row->width += BAR_SEGMENT_GAP;
    }
    row->width +=
        bar_segment(label, value, unit, row->x + row->width, row->baseline, row->draw);
}

// The degree sign as one Latin-1 byte: the game draws western text one byte per
// character and its fonts carry Latin-1 for the localizations (both unverified). Make it
// "" if the console shows a box or a gap.
#define BAR_DEGREE "\xB0"

// The performance group at x; returns its width, draws it only with draw.
static float bar_performance(const PerformanceValues* values, float x, float baseline,
                             bool draw) {
    BarRow row = {x, baseline, draw, 0};
    // Color codes stripped, they would recolor the segments after it.
    const char* hostName = dvar_string("party_hostname");
    char host[64];
    strip_color_codes(hostName, (int)strlen(hostName), host, sizeof(host));
    if (*host) {
        bar_add_segment(&row, "HOST", host, "");
    }
    char value[16];
    snprintf(value, sizeof(value), "%d", values->fps);
    bar_add_segment(&row, "FPS", value, "");
    snprintf(value, sizeof(value), "%d/%d", values->frameMs, values->frameMsMax);
    bar_add_segment(&row, "FRAME", value, "ms");
    if (values->server) {
        snprintf(value, sizeof(value), "%d/%d", values->waitMs, values->waitMsMax);
        bar_add_segment(&row, "SV", value, "ms");
    }
    if (values->ping >= 0) {
        snprintf(value, sizeof(value), "%d", values->ping);
        bar_add_segment(&row, "PING", value, "ms");
    }
    char unit[4];
    snprintf(unit, sizeof(unit), BAR_DEGREE "%c", values->temperatureUnit);
    if (values->cpuTemperature >= 0) {
        snprintf(value, sizeof(value), "%d", values->cpuTemperature);
        bar_add_segment(&row, "CPU", value, unit);
    }
    if (values->rsxTemperature >= 0) {
        snprintf(value, sizeof(value), "%d", values->rsxTemperature);
        bar_add_segment(&row, "RSX", value, unit);
    }
    return row.width;
}

typedef struct BarPiece {
    const char* text;
    const float* color;
} BarPiece;

// The open hint: L1 + Left + Triangle as the game's button glyphs (\x05, \x16, \x04).
static const BarPiece controlsPieces[] = {
    {"Press", valueColor}, {"\x05", white}, {"+", toggleOff},        {"\x16", white},
    {"+", toggleOff},      {"\x04", white}, {"to open", valueColor},
};

// The controls group at x; returns its width, draws it only with draw.
static float bar_controls(float x, float baseline, bool draw) {
    float width = 0;
    for (int i = 0; i < (int)(sizeof(controlsPieces) / sizeof(*controlsPieces)); i++) {
        if (draw) {
            draw_small_text(controlsPieces[i].text, x + width, baseline, BAR_CONTROLS_PX,
                            controlsPieces[i].color);
        }
        width +=
            small_text_width(controlsPieces[i].text, BAR_CONTROLS_PX) + BAR_CONTROLS_GAP;
    }
    const char* title = "SILINIUM";
    if (draw) {
        draw_spaced_text(title, smallFont, x + width, baseline,
                         small_scale(BAR_CONTROLS_PX), BAR_TITLE_SPACING, white);
    }
    // draw_spaced_text adds the spacing after every character, the last one included.
    return width + small_text_width(title, BAR_CONTROLS_PX) +
           (strlen(title) - 1) * BAR_TITLE_SPACING;
}

// Groups of the overlay bar, left to right.
enum { BAR_PERFORMANCE, BAR_CONTROLS, BAR_GROUP_COUNT };

// Width of the bar with the given groups.
static float bar_layout_width(const bool groups[BAR_GROUP_COUNT], float performanceWidth,
                              float controlsWidth) {
    float width = BAR_PADDING * 2;
    if (groups[BAR_PERFORMANCE]) {
        width += performanceWidth;
    }
    if (groups[BAR_PERFORMANCE] && groups[BAR_CONTROLS]) {
        width += BAR_GROUP_GAP + 1 + BAR_GROUP_GAP;
    }
    if (groups[BAR_CONTROLS]) {
        width += controlsWidth;
    }
    return width;
}

// The groups in the bar's layout. A group that is no longer wanted fades out in its place
// before it leaves, a new one joins only then, so nothing moves; only the background
// eases to the new width, and a new group fades in once it is wide enough.
static bool barGroups[BAR_GROUP_COUNT];
static Tween barGroupAlpha[BAR_GROUP_COUNT] = {{.linear = true}, {.linear = true}};
static Tween barAlpha = {.linear = true};
static Tween barWidth = {.easeInOut = true};
// Drawn while the performance group fades out, after its values went stale.
static PerformanceValues barValues;

// Updates barGroups and the fades towards the wanted groups. Returns whether the groups
// changed, so the width eases instead of jumping.
static bool bar_update_groups(const bool wanted[BAR_GROUP_COUNT]) {
    bool anyWanted = wanted[BAR_PERFORMANCE] || wanted[BAR_CONTROLS];
    bool anyShown = barGroups[BAR_PERFORMANCE] || barGroups[BAR_CONTROLS];
    if (!anyShown) {
        // The bar appears with its groups, as a whole.
        for (int g = 0; g < BAR_GROUP_COUNT; g++) {
            barGroups[g] = wanted[g];
            tween_snap(&barGroupAlpha[g], 1);
        }
        tween_snap(&barAlpha, 0);
        tween_to(&barAlpha, 1, ANIM_BAR_FADE_US);
        return false;
    }
    if (!anyWanted) {
        // The bar disappears as a whole.
        tween_to(&barAlpha, 0, ANIM_BAR_FADE_US);
        if (tween_value(&barAlpha, ANIM_BAR_FADE_US) <= 0) {
            barGroups[BAR_PERFORMANCE] = false;
            barGroups[BAR_CONTROLS] = false;
        }
        return false;
    }

    tween_to(&barAlpha, 1, ANIM_BAR_FADE_US);
    bool changed = false;
    bool fadingOut = false;
    for (int g = 0; g < BAR_GROUP_COUNT; g++) {
        if (!barGroups[g]) {
            continue;
        }
        tween_to(&barGroupAlpha[g], wanted[g] ? 1 : 0, ANIM_BAR_GROUP_FADE_US);
        if (wanted[g]) {
            continue;
        }
        if (tween_value(&barGroupAlpha[g], ANIM_BAR_GROUP_FADE_US) > 0) {
            fadingOut = true;
        } else {
            barGroups[g] = false;
            changed = true;
        }
    }
    if (fadingOut) {
        return changed;
    }
    for (int g = 0; g < BAR_GROUP_COUNT; g++) {
        if (wanted[g] && !barGroups[g]) {
            barGroups[g] = true;
            changed = true;
            tween_snap(&barGroupAlpha[g], 0);
            tween_to(&barGroupAlpha[g], 1, ANIM_BAR_GROUP_FADE_US);
            barGroupAlpha[g].start = frameTime + ANIM_RESIZE_US;  // after the resize
        }
    }
    return changed;
}

// The bar at the top left with the performance values (showPerformance, if there are
// any) and the open hint (showControls). Returns whether it is on screen, the status then
// goes below it.
static bool draw_overlay_bar(bool showPerformance, bool showControls) {
    PerformanceValues values;
    bool performance = showPerformance && performance_values(&values);
    if (performance) {
        barValues = values;
    }
    bool wanted[BAR_GROUP_COUNT] = {performance, showControls};
    bool anyShown = barGroups[BAR_PERFORMANCE] || barGroups[BAR_CONTROLS];
    bool changed = bar_update_groups(wanted);
    if (!barGroups[BAR_PERFORMANCE] && !barGroups[BAR_CONTROLS]) {
        return false;
    }

    float contentTop = BAR_Y + BAR_ACCENT;
    float contentHeight = BAR_HEIGHT - BAR_ACCENT;
    float performanceBaseline = small_baseline(contentTop, contentHeight, BAR_VALUE_PX);
    float controlsBaseline = small_baseline(contentTop, contentHeight, BAR_CONTROLS_PX);
    float performanceWidth =
        barGroups[BAR_PERFORMANCE]
            ? bar_performance(&barValues, 0, performanceBaseline, false)
            : 0;
    float controlsWidth =
        barGroups[BAR_CONTROLS] ? bar_controls(0, controlsBaseline, false) : 0;
    float layoutWidth = bar_layout_width(barGroups, performanceWidth, controlsWidth);
    if (!anyShown) {
        tween_snap(&barWidth, layoutWidth);
    } else if (changed || anim_progress(barWidth.start, ANIM_RESIZE_US) < 1) {
        tween_to(&barWidth, layoutWidth, ANIM_RESIZE_US);
    } else {
        // The content's own width changes (a digit more) don't ease.
        tween_snap(&barWidth, layoutWidth);
    }
    float width = tween_value(&barWidth, ANIM_RESIZE_US);

    float alpha = tween_value(&barAlpha, ANIM_BAR_FADE_US);
    float performanceAlpha =
        tween_value(&barGroupAlpha[BAR_PERFORMANCE], ANIM_BAR_GROUP_FADE_US);
    float controlsAlpha =
        tween_value(&barGroupAlpha[BAR_CONTROLS], ANIM_BAR_GROUP_FADE_US);
    drawAlpha = alpha;
    draw_shader(BAR_X, BAR_Y, width, BAR_HEIGHT, barBackground, whiteMaterial);
    draw_shader(BAR_X, BAR_Y, width, BAR_ACCENT, selection, whiteMaterial);
    float x = BAR_X + BAR_PADDING;
    if (barGroups[BAR_PERFORMANCE]) {
        drawAlpha = alpha * performanceAlpha;
        bar_performance(&barValues, x, performanceBaseline, true);
        x += performanceWidth;
    }
    if (barGroups[BAR_PERFORMANCE] && barGroups[BAR_CONTROLS]) {
        drawAlpha =
            alpha * (performanceAlpha < controlsAlpha ? performanceAlpha : controlsAlpha);
        draw_shader(x + BAR_GROUP_GAP, contentTop + BAR_DIVIDER_INSET, 1,
                    contentHeight - 2 * BAR_DIVIDER_INSET, barDivider, whiteMaterial);
        x += BAR_GROUP_GAP + 1 + BAR_GROUP_GAP;
    }
    if (barGroups[BAR_CONTROLS]) {
        drawAlpha = alpha * controlsAlpha;
        bar_controls(x, controlsBaseline, true);
    }
    drawAlpha = 1;
    return true;
}

void host_menu_ui_draw() {
    if (!font) {
        font = R_RegisterFont(FONT, 0);
    }
    fontHeight = R_TextHeight(font);
    if (!smallFont) {
        smallFont = R_RegisterFont(SMALL_FONT, 0);
        if (!smallFont) {
            smallFont = font;
        }
    }
    smallFontHeight = R_TextHeight(smallFont);
    if (!whiteMaterial) {
        whiteMaterial = Material_RegisterHandle("white", 0);
    }
    if (!arrowMaterial) {
        arrowMaterial = Material_RegisterHandle("ui_arrow_right", 0);
    }
    if (!displayScaleQueried) {
        displayScaleQueried = true;
        init_display_scale();
    }
    frameTime = sys_time_get_system_time();
    // closing first: close_menu() clears it only after open, so a finished close can't
    // read as open for a frame.
    bool closing = hostMenu.closing;
    __lwsync();
    bool open = hostMenu.open && !closing;
    if (open != shownOpen) {
        shownOpen = open;
        // Reopening mid-close continues from the state on screen, which is measured
        // with the duration of the animation it belongs to.
        tween_to(&menuOpen, open ? 1 : 0, menuOpenDuration);
        menuOpenDuration = open ? ANIM_OPEN_US : ANIM_CLOSE_US;
        snapAnimations = open;
    }
    float progress = tween_value(&menuOpen, menuOpenDuration);

    if (!open) {
        // The menu thread already treats the menu as closed, only the picture lingers.
        if (progress > 0) {
            draw_panel_animated(progress);
        } else {
            playerListWidth = 0;
        }
        // During the close window the buttons are still hidden and the combo does nothing
        // yet.
        bool showHint = hostMenu.showControls && !closing;
        draw_status(draw_overlay_bar(hostMenu.showPerformance, showHint));
        return;
    }
    draw_status(draw_overlay_bar(true, false));

    draw_panel_animated(progress);
    snapAnimations = false;
}
