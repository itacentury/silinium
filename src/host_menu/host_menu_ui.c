#include "host_menu_ui.h"

#include <cell/atomic.h>
#include <ppu_intrinsics.h>
#include <stdio.h>
#include <string.h>
#include <sys/timer.h>

#include "host_menu_internal.h"
#include "performance.h"

#define FONT "fonts/normalFont"
// Small text (overlay bar, info line, footers): reads better on a 720p TV than normalFont
// scaled down (font test on a console: smallfont is 27 high, normalFont 33).
#define SMALL_FONT "fonts/smallfont"

// cl_ingame on the previous input poll while the menu was open.
static bool wasInGame;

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

// ---------------------------------------------------------------------------
// Save / Load Stats
// ---------------------------------------------------------------------------

#define STATUS_DURATION_US (4 * 1000 * 1000)

// The last status, shown in the top left for a few seconds. Written by the menu thread
// (stats results) and the UI thread (party map hints), read by the draw, all under
// statusMutex.
static char statusText[64];
static system_time_t statusTime;
sys_lwmutex_t statusMutex;

void show_status(const char* text) {
    sys_lwmutex_lock(&statusMutex, 0);
    snprintf(statusText, sizeof(statusText), "%s", text);
    statusTime = sys_time_get_system_time();
    sys_lwmutex_unlock(&statusMutex);
}

void host_menu_ui_show_status(const char* text) { show_status(text); }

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

static bool option_visible(const HostMenuOption* option, bool inGame) {
    return !(option->lobbyOnly && inGame) && !(option->inGameOnly && !inGame) &&
           (!option->visible || option->visible(option, inGame));
}

int visible_option_count(int m, bool inGame) {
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
int panel_width(float content) {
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
float bar_overlap(float barRow, int row) {
    float distance = barRow - row;
    return clamp01(1 - (distance < 0 ? -distance : distance));
}

// Whether the row at rowTop starts at or below bottom, so it and every later row
// are cut off while the panel grows or shrinks past them.
bool row_hidden(float rowTop, float bottom) { return rowTop >= bottom + 0.5f; }

// Opacity of a row's text with its baseline at y: 1 while the row is above bottom, 0 once
// the baseline reaches it, so text, which can't be clipped, never reaches the footer
// divider LIST_PADDING below (that descenders fit in that gap is unverified).
float row_text_reveal(float y, float bottom) {
    float fade = (ROW_HEIGHT - fontHeight * ROW_SCALE * TEXT_CAP_RATIO) / 2;
    return fade > 0 ? clamp01((bottom + 0.5f - y) / fade) : 1;
}

// Ends the reveal band at bottom if it reaches further; returns its previous end.
float clip_reveal_bottom(float bottom) {
    float previous = revealBottom;
    if (bottom < revealBottom) {
        revealBottom = bottom;
    }
    return previous;
}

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
float row_fade_in(RowFade* fades, int row) {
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
void row_fades_hide_from(RowFade* fades, int row) {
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
// The first row the modal shows, frozen while it closes.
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

// The first row modal m shows: the cursor stays on the middle row, except near the start
// and the end of the list.
static int modal_first_row(int m, bool inGame) {
    int first = cursor_row(m, inGame) - MODAL_MAX_ROWS / 2;
    int last = visible_option_count(m, inGame) - MODAL_MAX_ROWS;
    if (first > last) {
        first = last;
    }
    if (first < 0) {
        first = 0;
    }
    return first;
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
        modalFirstRow = modal_first_row(m, inGame);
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
        modalFirstRow = modal_first_row(shownModal, inGame);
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
