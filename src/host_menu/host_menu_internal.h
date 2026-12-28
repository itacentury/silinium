#ifndef HOST_MENU_INTERNAL_H
#define HOST_MENU_INTERNAL_H

/**
 * @file host_menu_internal.h
 * @brief Shared by the host menu's UI files, not part of its interface (host_menu_ui.h).
 *
 * host_menu_ui.c includes the UI files and lists them; they are compiled only through it,
 * as one translation unit, so everything declared here is static, except the natives
 * (t5nd), which are globals.
 */

#include <stdbool.h>
#include <sys/synchronization.h>
#include <sys/sys_time.h>

#include "host_menu.h"
#include "host_menu_ui.h"

// Panel layout in 1280x720 layout units, scaled to the display in draw_shader and
// draw_text_font. Derived from a 1280x720 mockup (factor ~0.55); start values, only
// verifiable on a console.
#define LAYOUT_WIDTH 1280.0f
#define LAYOUT_HEIGHT 720.0f
#define PANEL_CENTER_X 650.0f
#define PANEL_TOP 200.0f
/**
 * panel_width doesn't measure the option rows (text plus value or toggle), this minimum
 * covers them. Before lowering it, check long stats file names and map value texts.
 */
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
/** Info line, page name and footers, in SMALL_FONT. */
#define SMALL_TEXT_PX 13.0f
#define TOGGLE_SIZE 12.0f
#define TOGGLE_BORDER 2.0f
#define ARROW_SIZE 15.0f
#define MODAL_WIDTH 180.0f
#define MODAL_TITLE_HEIGHT 20.0f
#define MODAL_TITLE_SCALE 0.45f
/** Footers reserve this width, so the cursor moving to row 10 doesn't widen the box. */
#define POSITION_TEMPLATE "00 / 00"
#define MODAL_CONTROLS "\x14\x15 Scroll  \x01 Select  \x02 Back"

/**
 * Share of R_TextHeight above the baseline, used to center text vertically (unverified,
 * tune on a console).
 */
#define TEXT_CAP_RATIO 0.7f

// Animation durations in µs and slide distances in screen units, start values to tune on
// a console.
#define ANIM_OPEN_US 240000
#define ANIM_CLOSE_US 180000
#define ANIM_SCROLL_US 100000   ///< below the 150 ms scroll repeat, so it settles in time
#define ANIM_PAGE_US 140000     ///< tab switch, submenu in/out, tab underline
#define ANIM_RESIZE_US 200000   ///< panel width and height
#define ANIM_PAGE_OUT_US 60000  ///< the previous page fades out early in a page switch
#define ANIM_TOGGLE_US 100000
#define ANIM_STATUS_IN_US 150000
#define ANIM_STATUS_OUT_US 300000
/** a row the resizing panel uncovers after a page switch */
#define ANIM_ROW_FADE_US 220000
#define ANIM_BAR_FADE_US 150000        ///< the overlay bar as a whole
#define ANIM_BAR_GROUP_FADE_US 120000  ///< a group of the overlay bar
/**
 * Share of the open animation in which the center line grows sideways; in the rest the
 * panel opens up and down from it.
 */
#define ANIM_OPEN_LINE_SHARE 0.35f
#define ANIM_OPEN_LINE_HEIGHT 2.0f
/**
 * A new page's rows come in from this far left or right; no farther than the padding, so
 * they stay inside the panel.
 */
#define ANIM_PAGE_SLIDE PANEL_PADDING

/** A value easing from `from` to `to`, started at `start`. */
typedef struct Tween {
    float from;
    float to;
    system_time_t start;
    bool easeInOut;  ///< ease_in_out instead of ease_out
    bool linear;     ///< no easing at all
} Tween;

/** The tabs in the order of the tab bar, menus without a parent. PLAYERS stays last. */
static const HostMenuId tabs[] = {HOST_MENU_MAIN,    HOST_MENU_PATCHES,
                                  HOST_MENU_ACCOUNT, HOST_MENU_SETTINGS,
#ifdef SILINIUM_DEBUG
                                  HOST_MENU_DEBUG,
#endif
                                  HOST_MENU_PLAYERS};
#define TAB_COUNT ((int)(sizeof(tabs) / sizeof(*tabs)))

/** Panel sections from top to bottom: title, info line, tabs, list, footer. */
typedef struct PanelLayout {
    float left;
    float width;
    float top;
    float tabsTop;    ///< the 1px divider sits at tabsTop + TAB_HEIGHT
    float listTop;    ///< top of the first row
    float footerTop;  ///< the 1px divider above the footer
    float bottom;
} PanelLayout;

/** Rows a list shows at most, a longer one scrolls. Odd, so there is a middle row. */
#define LIST_VISIBLE_ROWS 9
/** The same for the player list, so a full 12 player lobby fits without scrolling. */
#define PLAYER_LIST_VISIBLE_ROWS 13

typedef struct RowFade {
    bool shown;
    system_time_t since;
} RowFade;

// host_menu_draw.c
static const float white[4];
static const float modalBackground[4];
static const float modalDim[4];
static const float panelBackground[4];
static const float selection[4];
static const float selectedText[4];
static const float valueColor[4];
static const float mutedColor[4];
static const float toggleOff[4];
static const float divider[4];
static const float barBackground[4];
static const float barDivider[4];
static void* font;
static float fontHeight;
static void* smallFont;
static float smallFontHeight;
static void* whiteMaterial;
static void* arrowMaterial;
static float drawAlpha;
static float revealTop;
static float revealBottom;
static void reset_reveal_band();
static float displayScaleX;
static float displayScaleY;
static bool displayScaleQueried;
static void init_display_scale();
static void draw_shader(float x, float y, float w, float h, const float* color,
                        void* material);
static void draw_text_font(const char* text, void* textFont, float x, float y,
                           float scale, const float* color);
static void draw_text(const char* text, float x, float y, float scale,
                      const float* color);
static void draw_outline(float x, float y, float w, float h, float thickness,
                         const float* color);
static float text_width_font(const char* text, void* textFont, float scale);
static float text_width(const char* text, float scale);
static float text_baseline(float top, float height, float scale);
static float small_scale(float px);
static void draw_small_text(const char* text, float x, float y, float px,
                            const float* color);
static float small_text_width(const char* text, float px);
static float small_baseline(float top, float height, float px);
static const char* dvar_string(const char* name);

// host_menu_anim.c
static system_time_t frameTime;
static float anim_progress(system_time_t start, int duration);
static float ease_out(float t);
static float ease_in_out(float t);
static float clamp01(float value);
static float tween_value(const Tween* tween, int duration);
static void tween_to(Tween* tween, float target, int duration);
static void tween_snap(Tween* tween, float value);
static bool snapAnimations;
static float tween_follow(Tween* tween, float target, int duration);
static void mix_color(float* out, const float* a, const float* b, float t);

// host_menu_options.c
static void nothing();
static void prestige_unlocks();
static void close_menu();

// host_menu_players.c
static bool can_manage_players(bool inGame);
static bool player_slot_visible(const HostMenuOption* option, bool inGame);
static void open_player_modal();
static bool player_modal_stale(bool inGame);
static void kick_selected();
static void ban_selected();
static const char* player_name(int party, bool inGame, int i);
static int playerListWidth;
static int playerListParty;
static void strip_color_codes(const char* text, int size, char* out, int outSize);
static int build_player_rows(int party, bool inGame);
static void draw_player_list(const PanelLayout* layout, float shift, int party,
                             bool inGame, bool notHost, float scroll, float barRow,
                             RowFade* fades);

// host_menu_stats.c
static void report_result(const char* text, bool success);
static volatile bool saveSkippedPending;
static void save_stats();
static void open_stats_menu();
static void load_selected_stats();
static void delete_selected_stats();

// host_menu_mods.c
static void rescan_lobby_mod();
static void open_mod_modal();
static float build_info_line(bool inGame, char* line, int size);

// host_menu_input.c
static int fresh_menu(int current, bool inGame);
static bool option_visible(const HostMenuOption* option, bool inGame);
static int visible_option_count(int m, bool inGame);
static bool is_tab(int m);
static bool is_modal(int m);
static int tab_index(int m);
static bool can_switch_lists(int m, bool inGame);
static bool can_unban_all(int m, bool inGame);
static void drop_cross_press();

// host_menu_list.c
static void sync_toggles();
static float bar_overlap(float barRow, int row);
static bool row_hidden(float rowTop, float bottom);
static bool row_above(float rowTop, float listTop);
static float clip_reveal_bottom(float bottom);
static RowFade rowFades[PLAYER_LIST_VISIBLE_ROWS];
static bool panelOpening;
static void row_fades_reset();
static float row_opacity(int m, int position, float rowTop, float top, float bottom,
                         RowFade* fades);
static void row_fades_hide_from(RowFade* fades, int position);
static int cursor_row(int m, bool inGame);
static void draw_options(int m, bool inGame, float left, float width, float shift,
                         float top, float scroll, float barRow, float bottom,
                         RowFade* fades);
static int list_max_rows(int m);
static int list_first_row(int m, int cursorRow, int count);

// host_menu_modal.c
static void open_phases(float progress, float* lineGrow, float* expand);
static void draw_open_line(float centerY, float width, float lineGrow, float expand);
static void draw_modal_animated(const PanelLayout* layout, int m, int party, bool inGame);

// host_menu_panel.c
static int panel_width(float content);
static void draw_footer(float left, float width, float footerTop, const char* controls,
                        const char* position);
static void draw_spaced_text(const char* text, void* textFont, float x, float y,
                             float scale, float spacing, const float* color);

// host_menu_overlay.c
static sys_lwmutex_t statusMutex;
static void show_status(const char* text);
static void draw_status(bool belowBar);
static bool draw_overlay_bar(bool showPerformance, bool showControls);

#ifdef SILINIUM_DEBUG
/** Thickness of draw_line in layout units. */
#define LINE_THICKNESS 1.5f

/** A position in the view of the local player who is drawn for, in layout units. */
typedef struct ScreenPoint {
    float x;
    float y;
} ScreenPoint;

t5nd(void*, Com_GetClientDObj, (int entnum, int localClientNum));
t5nd(int, CG_DObjGetWorldTagPos, (int cent, void* dobj, unsigned int tag, float* out));
t5nd(int, BG_GetWeaponDef, (unsigned int weapon));
t5nd(void, CG_LocationalTrace,
     (void* results, const float* start, const float* end, int passEntityNum,
      int contentMask, int locational, void* priorityMap));
t5nd(void, AngleVectors, (const float* angles, float* forward, float* right, float* up));
t5nd(void, R_AddCmdDrawStretchPicRotateXY,
     (float x, float y, float w, float h, float s0, float t0, float s1, float t1,
      float angle, const float* color, void* material));

// host_menu_draw.c
static void draw_line(ScreenPoint from, ScreenPoint to, const float* color);

// host_menu_visuals.c
static void init_visuals();
static void draw_visuals(int localClientNum);
#endif

#endif /* HOST_MENU_INTERNAL_H */
