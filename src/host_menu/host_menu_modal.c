/**
 * @file host_menu_modal.c
 * @brief Modals drawn over the list they were opened from (player, stats file, mod list).
 *
 * The open / close animation shared with the panel, and the dimming of the panel behind.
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

/**
 * The options of modalMenu centered on centerY, with its controls and the cursor's
 * position (cursorRow of count) in a footer of its own. lineGrow and expand open and
 * close it like the panel, barRow is its selection bar and scroll the first row shown
 * (both fractional while they slide).
 */
static void draw_modal(float centerY, int modalMenu, const char* title, bool inGame,
                       int cursorRow, int count, float lineGrow, float expand,
                       float barRow, float scroll) {
    int rows = count;
    if (rows > list_max_rows(modalMenu)) {
        rows = list_max_rows(modalMenu);
    }
    float listHeight = rows * ROW_HEIGHT + LIST_PADDING;
    float height = TOGGLE_BORDER + MODAL_TITLE_HEIGHT + listHeight + 1 + FOOTER_HEIGHT +
                   TOGGLE_BORDER;
    // Wide enough for the footer, its glyph widths are only known at runtime. Always with
    // room for two digits, so the modal doesn't get wider as the cursor moves to row 10.
    float width = small_text_width(MODAL_CONTROLS "00 / 00", SMALL_TEXT_PX) +
                  PANEL_PADDING * 3 + TOGGLE_BORDER * 2;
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
    // Not at listTop: text is a bit taller than its row, so the first row would always be
    // dimmed. draw_options fades a row out before it gets here.
    if (listTop - LIST_PADDING > revealTop) {
        revealTop = listTop - LIST_PADDING;
    }
    draw_options(modalMenu, inGame, innerLeft, innerWidth, 0, listTop, scroll, barRow,
                 footerTop - LIST_PADDING, 0);
    char position[16];
    snprintf(position, sizeof(position), "%i / %i", cursorRow + 1, count);
    draw_footer(innerLeft, innerWidth, footerTop, MODAL_CONTROLS, position);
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
    bool opened = modal && (m != shownModal || modalClosing);
    if (opened) {
        // A reopen during the close continues from the state on screen.
        if (m != shownModal) {
            tween_snap(&modalOpen, 0);
        }
        shownModal = m;
        modalClosing = false;
        tween_to(&modalOpen, 1, modalOpenDuration);
        modalOpenDuration = ANIM_OPEN_US;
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

    int cursorRow = cursor_row(shownModal, inGame);
    int count = visible_option_count(shownModal, inGame);
    if (!modalClosing) {
        modalFirstRow = list_first_row(shownModal, cursorRow, count);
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
    if (opened) {
        tween_snap(&modalBar, cursorRow);
        tween_snap(&modalScroll, modalFirstRow);
    }
    float barRow = tween_follow(&modalBar, cursorRow, ANIM_SCROLL_US);
    float scroll = tween_follow(&modalScroll, modalFirstRow, ANIM_SCROLL_US);
    draw_modal_dim(layout, ease_in_out(progress));
    float lineGrow;
    float expand;
    open_phases(progress, &lineGrow, &expand);
    draw_modal(modalCenterY, shownModal, modalTitle, inGame, cursorRow, count, lineGrow,
               expand, barRow, scroll);
}
