/**
 * @file host_menu_list.c
 * @brief The rows of an option list.
 *
 * Text, value, toggle and submenu arrow, the selection bar, toggle animations, the
 * fade-in of rows the resizing panel uncovers and the scroll window that keeps the cursor
 * on the middle row of a long list. Shared by the tab pages, the submenus, the
 * player list and the modals.
 */

#include <stdio.h>

#include "host_menu_internal.h"

// The value each toggle showed last frame and when it last flipped, so a flip eases the
// core in or out.
static bool shownToggle[HOST_MENU_MAX_MENUS][HOST_MENU_MAX_OPTIONS];
static system_time_t toggleTime[HOST_MENU_MAX_MENUS][HOST_MENU_MAX_OPTIONS];

/**
 * Takes the current values as shown, so a toggle changed while its page was hidden
 * (for example by Load Stats) does not animate when the page appears.
 */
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

/** 0 (off) .. 1 (on), easing after a flip. */
static float toggle_amount(int m, int i, bool on) {
    if (on != shownToggle[m][i]) {
        shownToggle[m][i] = on;
        toggleTime[m][i] = frameTime;
    }
    float t = ease_out(anim_progress(toggleTime[m][i], ANIM_TOGGLE_US));
    return on ? t : 1 - t;
}

/**
 * On: border, gap and a filled core. Off: only the border. Dark on the selection bar,
 * where blue would vanish. on and selected are 0..1 while they animate; the core grows
 * from the center.
 */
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

/**
 * How much the selection bar at barRow covers row: 1 when it sits on it, 0 a row away.
 */
static float bar_overlap(float barRow, int row) {
    float distance = barRow - row;
    return clamp01(1 - (distance < 0 ? -distance : distance));
}

/**
 * Whether the row at rowTop starts at or below bottom, so it and every later row are out
 * of view: past the scroll window, or cut off while the panel grows or shrinks past them.
 */
static bool row_hidden(float rowTop, float bottom) { return rowTop >= bottom - 0.5f; }

/** Whether the row at rowTop ends at or above listTop, so it is scrolled out of view. */
static bool row_above(float rowTop, float listTop) {
    return rowTop + ROW_HEIGHT <= listTop + 0.5f;
}

/**
 * Opacity of the row at rowTop as it leaves the list between top and bottom: 1 while it
 * is inside, 0 once its centered text reaches either edge. Text can't be clipped, so this
 * keeps it off the tab bar or title above and the footer divider LIST_PADDING below (that
 * descenders fit in that gap is unverified).
 */
static float row_text_reveal(float rowTop, float top, float bottom) {
    float fade = (ROW_HEIGHT - fontHeight * ROW_SCALE * TEXT_CAP_RATIO) / 2;
    float above = top - rowTop;
    float below = rowTop + ROW_HEIGHT - bottom;
    float overhang = above > below ? above : below;
    return fade > 0 ? clamp01(1 - (overhang - 0.5f) / fade) : 1;
}

/** Ends the reveal band at bottom if it reaches further; returns its previous end. */
static float clip_reveal_bottom(float bottom) {
    float previous = revealBottom;
    if (bottom < revealBottom) {
        revealBottom = bottom;
    }
    return previous;
}

// When each row position of the shown list page (0 is the first row on screen, whatever
// the list is scrolled to) came into view. The rows in view right at a page switch come
// in with the page; rows the growing panel uncovers later fade in on their own, so they
// don't pop up at full opacity. Rows first drawn while the menu opens also come in with
// the page: the switch frame of an open draws only the line, no rows.
static RowFade rowFades[PLAYER_LIST_VISIBLE_ROWS];
static system_time_t rowFadesPageTime;
/** Set while the open animation runs. */
static bool panelOpening;

static void row_fades_reset() {
    for (int i = 0; i < PLAYER_LIST_VISIBLE_ROWS; i++) {
        rowFades[i].shown = false;
    }
    rowFadesPageTime = frameTime;
}

/**
 * Opacity of the row at position in menu m's list as it fades in; 1 without fades (the
 * page leaving after a switch) and for the extra row partly in view while the list
 * scrolls.
 */
static float row_fade_in(RowFade* fades, int m, int position) {
    if (!fades || position >= list_max_rows(m)) {
        return 1;
    }
    RowFade* fade = &fades[position];
    if (!fade->shown) {
        fade->shown = true;
        bool withPage = snapAnimations || panelOpening || frameTime == rowFadesPageTime;
        fade->since = withPage ? 0 : frameTime;
    }
    // Soft start, so the row doesn't jump to half opacity in its first frames.
    return ease_in_out(anim_progress(fade->since, ANIM_ROW_FADE_US));
}

/** Opacity of the row at rowTop, at position in menu m's list between top and bottom. */
static float row_opacity(int m, int position, float rowTop, float top, float bottom,
                         RowFade* fades) {
    return row_text_reveal(rowTop, top, bottom) * row_fade_in(fades, m, position);
}

/**
 * Positions from position on are out of view, so they fade in again when they come back.
 * Negative when the list just got shorter than what it is still scrolled past.
 */
static void row_fades_hide_from(RowFade* fades, int position) {
    if (!fades) {
        return;
    }
    for (int i = position < 0 ? 0 : position; i < PLAYER_LIST_VISIBLE_ROWS; i++) {
        fades[i].shown = false;
    }
}

/**
 * Row of the cursor among the visible options of menu m, 0 if there are none. The list
 * can get shorter than the cursor's slot before the menu thread's next poll moves the
 * cursor; until then this is the row move_cursor_off_hidden will move it to.
 */
static int cursor_row(int m, bool inGame) {
    int row = 0;
    for (int i = 0; i < hostMenu.cursor[m]; i++) {
        if (option_visible(&hostMenu.options[m][i], inGame)) {
            row++;
        }
    }
    int count = visible_option_count(m, inGame);
    if (row >= count) {
        row = count > 0 ? count - 1 : 0;
    }
    return row;
}

/** Rows the list of menu m shows at most. */
static int list_max_rows(int m) {
    return m == HOST_MENU_PLAYERS ? PLAYER_LIST_VISIBLE_ROWS : LIST_VISIBLE_ROWS;
}

/** The first row shown when the list of menu m is scrolled to the end of count rows. */
static int list_last_first_row(int m, int count) {
    int last = count - list_max_rows(m);
    return last > 0 ? last : 0;
}

/**
 * The first row the list of menu m shows of its count visible options: the cursor stays
 * on the middle row, except near the start and the end of the list.
 */
static int list_first_row(int m, int cursorRow, int count) {
    int first = cursorRow - list_max_rows(m) / 2;
    int last = list_last_first_row(m, count);
    if (first > last) {
        first = last;
    }
    if (first < 0) {
        first = 0;
    }
    return first;
}

/**
 * The visible options of menu m as rows of a list spanning left..left + width, its first
 * shown row (scroll) at top. The selection bar sits at barRow (both fractional while they
 * slide). A row sliding out above top fades out before it, the caller clips the rest.
 * Rows reaching below bottom (scrolling or a resizing panel) are clipped there and fade
 * out before it. The row content is moved sideways by shift, the selection bar is not, so
 * it never leaves the list. fades (0 for none) fades rows in as they come into view.
 * Only PATCHES in zombies can have all options hidden, in a lobby or match; a line then
 * says where they are.
 */
static void draw_options(int m, bool inGame, float left, float width, float shift,
                         float top, float scroll, float barRow, float bottom,
                         RowFade* fades) {
    if (!visible_option_count(m, inGame)) {
        draw_text("Only in the main menu", left + shift + PANEL_PADDING,
                  text_baseline(top, ROW_HEIGHT, ROW_SCALE), ROW_SCALE, white);
        row_fades_hide_from(fades, 0);
        return;
    }
    float bandBottom = clip_reveal_bottom(bottom + 0.5f);
    draw_shader(left, top + (barRow - scroll) * ROW_HEIGHT, width, ROW_HEIGHT, selection,
                whiteMaterial);
    left += shift;
    float right = left + width - PANEL_PADDING;
    int row = 0;
    for (int i = 0; i < hostMenu.optionCount[m]; i++) {
        HostMenuOption* option = &hostMenu.options[m][i];
        if (!option_visible(option, inGame)) {
            continue;
        }

        float rowTop = top + (row - scroll) * ROW_HEIGHT;
        if (row_above(rowTop, top)) {
            row++;
            continue;
        }
        if (row_hidden(rowTop, bottom)) {
            break;
        }
        float y = text_baseline(rowTop, ROW_HEIGHT, ROW_SCALE);
        float listAlpha = drawAlpha;
        drawAlpha *= row_opacity(m, row - (int)scroll, rowTop, top, bottom, fades);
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
    row_fades_hide_from(fades, row - (int)scroll);
    revealBottom = bandBottom;
}
