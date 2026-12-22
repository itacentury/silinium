/**
 * @file host_menu_modal.c
 * @brief Modals drawn over the list they were opened from (player, stats file, mod list).
 *
 * The open / close animation shared with the panel, the scroll window that keeps the
 * cursor on the middle row, and the dimming of the panel behind.
 */

#include <stdio.h>

#include "host_menu_internal.h"

/**
 * The phases of the open and close animation at progress (0..1, linear): first a line
 * grows sideways by lineGrow, then the box opens up and down from it by expand.
 */
static void open_phases(float progress, float* lineGrow, float* expand) {
    *lineGrow = ease_in_out(clamp01(progress / ANIM_OPEN_LINE_SHARE));
    *expand = ease_in_out(
        clamp01((progress - ANIM_OPEN_LINE_SHARE) / (1 - ANIM_OPEN_LINE_SHARE)));
}

/**
 * The line of the open animation, centered at centerY in a box width wide. Fades as the
 * box opens, so it doesn't sit on top of the content.
 */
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

/** The modal's own controls below its options, inside its border. */
static void draw_modal_footer(float left, float width, float footerTop) {
    draw_shader(left, footerTop, width, 1, divider, whiteMaterial);
    draw_small_text(MODAL_CONTROLS, left + PANEL_PADDING,
                    small_baseline(footerTop + 1, FOOTER_HEIGHT, SMALL_TEXT_PX),
                    SMALL_TEXT_PX, mutedColor);
}

/** Rows a modal shows at most, so it fits on screen; a longer list scrolls. */
#define MODAL_MAX_ROWS 11

/**
 * The options of modalMenu centered on centerY, with its controls in a footer of its own.
 * lineGrow and expand open and close it like the panel, barRow is its selection bar and
 * scroll the first row shown (both fractional while they slide).
 */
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
/** The first row the modal shows, frozen while it closes. */
static int modalFirstRow;
static Tween modalScroll;
/**
 * Frozen while the modal closes: by then a delete may have rebuilt the stats list (and
 * clamped its cursor) or a kick emptied the slot, so the live title would switch to
 * someone or something else.
 */
static char modalTitle[32];
/**
 * The center of the panel, frozen like the title: after Load the panel resizes to ACCOUNT
 * while the modal closes, so a center that follows the panel's bottom would move the
 * collapsing modal with it (a kick can shrink the list too).
 */
static float modalCenterY;

/**
 * The first row modal m shows: the cursor stays on the middle row, except near the start
 * and the end of the list.
 */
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

/** Darkens the panel behind the modal by amount (0..1). */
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
