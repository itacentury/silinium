#ifndef HOST_MENU_INTERNAL_H
#define HOST_MENU_INTERNAL_H

/*
    Shared by the host menu's UI files, not part of its interface (host_menu_ui.h).

    host_menu_draw.c     colors, fonts and the drawing primitives
    host_menu_anim.c     easing and tweens
    host_menu_options.c  menu structure (host_menu_ui_init) and the option callbacks
    host_menu_players.c  player list, player modal and kicks
    host_menu_stats.c    Save / Load / Delete Stats
    host_menu_mods.c     Change Mod and the mod on the info line
    host_menu_input.c    pad input, cursor and tabs, runs in the menu thread
    host_menu_list.c     option rows, toggles and row fades
    host_menu_modal.c    modals and the line of the open animation
    host_menu_panel.c    panel layout and host_menu_ui_draw, called from the Menu_PaintAll
   hook host_menu_overlay.c  status line and overlay bar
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

// Share of R_TextHeight above the baseline, used to center text vertically (unverified,
// tune on a console).
#define TEXT_CAP_RATIO 0.7f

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

// A value easing from `from` to `to`, started at `start`.
typedef struct Tween {
    float from;
    float to;
    system_time_t start;
    bool easeInOut;  // ease_in_out instead of ease_out
    bool linear;     // no easing at all
} Tween;

// The tabs in the order of the tab bar, menus without a parent.
static const HostMenuId tabs[] = {HOST_MENU_MAIN, HOST_MENU_PATCHES, HOST_MENU_ACCOUNT,
                                  HOST_MENU_SETTINGS, HOST_MENU_PLAYERS};
#define TAB_COUNT ((int)(sizeof(tabs) / sizeof(*tabs)))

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

#define LIST_MAX_ROWS                                                      \
    (HOST_MENU_MAX_OPTIONS > HOST_MENU_MAX_CLIENTS ? HOST_MENU_MAX_OPTIONS \
                                                   : HOST_MENU_MAX_CLIENTS)

typedef struct RowFade {
    bool shown;
    system_time_t since;
} RowFade;

// host_menu_draw.c
extern const float white[4];
extern const float modalBackground[4];
extern const float modalDim[4];
extern const float panelBackground[4];
extern const float selection[4];
extern const float selectedText[4];
extern const float valueColor[4];
extern const float mutedColor[4];
extern const float toggleOff[4];
extern const float divider[4];
extern const float barBackground[4];
extern const float barDivider[4];
extern void* font;
extern float fontHeight;
extern void* smallFont;
extern float smallFontHeight;
extern void* whiteMaterial;
extern void* arrowMaterial;
extern float drawAlpha;
extern float revealTop;
extern float revealBottom;
void reset_reveal_band();
extern bool displayScaleQueried;
void init_display_scale();
void draw_shader(float x, float y, float w, float h, const float* color, void* material);
void draw_text_font(const char* text, void* textFont, float x, float y, float scale,
                    const float* color);
void draw_text(const char* text, float x, float y, float scale, const float* color);
void draw_outline(float x, float y, float w, float h, float thickness,
                  const float* color);
void draw_text_box(const char* text, float x, float y, float scale);
float text_width_font(const char* text, void* textFont, float scale);
float text_width(const char* text, float scale);
float text_baseline(float top, float height, float scale);
float small_scale(float px);
void draw_small_text(const char* text, float x, float y, float px, const float* color);
float small_text_width(const char* text, float px);
float small_baseline(float top, float height, float px);
const char* dvar_string(const char* name);

// host_menu_anim.c
extern system_time_t frameTime;
float anim_progress(system_time_t start, int duration);
float ease_out(float t);
float ease_in_out(float t);
float clamp01(float value);
float tween_value(const Tween* tween, int duration);
void tween_to(Tween* tween, float target, int duration);
void tween_snap(Tween* tween, float value);
extern bool snapAnimations;
float tween_follow(Tween* tween, float target, int duration);
void mix_color(float* out, const float* a, const float* b, float t);

// host_menu_options.c
void nothing();
void prestige_unlocks();
void close_menu();

// host_menu_players.c
bool can_manage_players(bool inGame);
bool player_slot_visible(const HostMenuOption* option, bool inGame);
void open_player_modal();
bool player_modal_stale(bool inGame);
void kick_selected();
void ban_selected();
const char* player_name(int party, bool inGame, int i);
extern int playerListWidth;
extern int playerListParty;
void strip_color_codes(const char* text, int size, char* out, int outSize);
int build_player_rows(int party, bool inGame);
void draw_player_list(const PanelLayout* layout, float shift, int party, bool inGame,
                      bool notHost, float barRow, RowFade* fades);

// host_menu_stats.c
void report_result(const char* text, bool success);
extern volatile bool saveSkippedPending;
void save_stats();
void open_stats_menu();
void load_selected_stats();
void delete_selected_stats();

// host_menu_mods.c
void rescan_lobby_mod();
void open_mod_modal();
float build_info_line(bool inGame, char* line, int size);

// host_menu_input.c
int fresh_menu(int current, bool inGame);
bool option_visible(const HostMenuOption* option, bool inGame);
int visible_option_count(int m, bool inGame);
bool is_tab(int m);
bool is_modal(int m);
int tab_index(int m);
bool can_switch_lists(int m, bool inGame);
bool can_unban_all(int m, bool inGame);

// host_menu_list.c
void sync_toggles();
float bar_overlap(float barRow, int row);
bool row_hidden(float rowTop, float bottom);
float row_text_reveal(float y, float bottom);
float clip_reveal_bottom(float bottom);
extern RowFade rowFades[LIST_MAX_ROWS];
extern bool panelOpening;
void row_fades_reset();
float row_fade_in(RowFade* fades, int row);
void row_fades_hide_from(RowFade* fades, int row);
int cursor_row(int m, bool inGame);
void draw_options(int m, bool inGame, float left, float width, float shift, float top,
                  float barRow, float bottom, RowFade* fades);

// host_menu_modal.c
void open_phases(float progress, float* lineGrow, float* expand);
void draw_open_line(float centerY, float width, float lineGrow, float expand);
void draw_modal_animated(const PanelLayout* layout, int m, int party, bool inGame);

// host_menu_panel.c
int panel_width(float content);
void draw_spaced_text(const char* text, void* textFont, float x, float y, float scale,
                      float spacing, const float* color);

// host_menu_overlay.c
extern sys_lwmutex_t statusMutex;
void show_status(const char* text);
void draw_status(bool belowBar);
bool draw_overlay_bar(bool showPerformance, bool showControls);

#endif /* HOST_MENU_INTERNAL_H */
