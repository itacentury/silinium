/**
 * @file host_menu_panel.c
 * @brief The panel itself and the entry point of the drawing.
 *
 * host_menu_ui_draw, called every frame from the Menu_PaintAll hook (in split screen from
 * the SCR_DrawFullScreen hook), registers the fonts, runs the open / close animation and
 * draws the panel (header, tabs, page, footer), the modal, the overlay bar and the status
 * line. Page switches slide and fade the list.
 */

#include <ppu_intrinsics.h>
#include <stdio.h>

#include "host_menu_internal.h"

#define FONT "fonts/normalFont"
/**
 * Small text (overlay bar, status, info line, footers): reads better on a 720p TV than
 * normalFont scaled down (font test on a console: smallfont is 27 high, normalFont 33).
 */
#define SMALL_FONT "fonts/smallfont"

/** rows may be fractional while the panel resizes. */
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

/**
 * Rounded up to an even whole number within the panel limits, so the panel centered at
 * PANEL_CENTER_X stays pixel aligned.
 */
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

/** Text with extra space between the characters. */
static void draw_spaced_text(const char* text, void* textFont, float x, float y,
                             float scale, float spacing, const float* color) {
    char c[2] = {0, 0};
    for (; *text; text++) {
        c[0] = *text;
        draw_text_font(c, textFont, x, y, scale, color);
        x += text_width_font(c, textFont, scale) + spacing;
    }
}

/** The tab labels with the gaps between them, as draw_header lays them out. */
static float tab_bar_width() {
    float width = (tabCount - 1) * TAB_GAP;
    for (int i = 0; i < tabCount; i++) {
        width += text_width(hostMenu.title[tabs[i]], TAB_SCALE);
    }
    return width;
}

#define PANEL_TITLE "SILINIUM"

#ifdef SILINIUM_DEBUG
#define DEBUG_LABEL_GAP 6.0f  ///< between the title and the DEBUG label
/**
 * How far the DEBUG label goes above the title's baseline: smallfont sits lower than
 * normalFont on one baseline. On a console 0 was too low and 1.0 still a little too high;
 * the value between is unverified, tune it on a console.
 */
#define DEBUG_LABEL_RAISE 0.5f

/** Marks a debug build behind the title, in small text bottom-aligned with it. */
static void draw_debug_label(float titleX, float titleBaseline) {
    // draw_spaced_text adds the spacing after every character, the last one included.
    float titleWidth =
        text_width(PANEL_TITLE, TITLE_SCALE) + (sizeof(PANEL_TITLE) - 2) * TITLE_SPACING;
    draw_small_text("DEBUG", titleX + titleWidth + DEBUG_LABEL_GAP,
                    titleBaseline - DEBUG_LABEL_RAISE, SMALL_TEXT_PX, selection);
}
#endif

/** Title, info line and the tab bar with activeTab (index in tabs) highlighted. */
static void draw_header(const PanelLayout* layout, const char* info, int activeTab) {
    float x = layout->left + PANEL_PADDING;
    float titleBaseline = text_baseline(layout->top, TITLE_HEIGHT, TITLE_SCALE);
    draw_spaced_text(PANEL_TITLE, font, x, titleBaseline, TITLE_SCALE, TITLE_SPACING,
                     white);
#ifdef SILINIUM_DEBUG
    draw_debug_label(x, titleBaseline);
#endif

    float infoY = small_baseline(layout->top + TITLE_HEIGHT, INFO_HEIGHT, SMALL_TEXT_PX);
    draw_small_text(info, x, infoY, SMALL_TEXT_PX, valueColor);

    // Tab positions relative to the panel's left edge, so a resizing panel doesn't make
    // the underline lag behind.
    float tabX[TAB_MAX];
    float tabWidth[TAB_MAX];
    for (int i = 0; i < tabCount; i++) {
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
    for (int i = 0; i < tabCount; i++) {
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

/**
 * The title of a submenu page, right in the title row, as the tab bar only names tabs.
 */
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

/** Controls on the left, position on the right. Shared with the modals. */
static void draw_footer(float left, float width, float footerTop, const char* controls,
                        const char* position) {
    draw_shader(left, footerTop, width, 1, divider, whiteMaterial);
    float y = small_baseline(footerTop + 1, FOOTER_HEIGHT, SMALL_TEXT_PX);
    draw_small_text(controls, left + PANEL_PADDING, y, SMALL_TEXT_PX, mutedColor);
    float right = left + width - PANEL_PADDING;
    draw_small_text(position, right - small_text_width(position, SMALL_TEXT_PX), y,
                    SMALL_TEXT_PX, mutedColor);
}

/** `\x05` is L1, `\x06` is R1. */
#define TAB_HINT "\x05\x06 Tab"
#define EXIT_HINT "\x02 Exit  " TAB_HINT
/** The footer's controls on every tab with options but PLAYERS. */
#define TAB_CONTROLS "\x14\x15\x16\x17 Scroll/Rotate  \x01 Select  " EXIT_HINT

/** The footer's controls for menu m. */
static void build_controls(int m, bool inGame, bool notHost, bool viewOnly, char* out,
                           int size) {
    if (!is_tab(m)) {
        snprintf(out, size, "\x14\x15 Scroll  \x01 Select  \x02 Back  " TAB_HINT);
        return;
    }
    if (m != HOST_MENU_PLAYERS) {
        snprintf(out, size, "%s",
                 visible_option_count(m, inGame) ? TAB_CONTROLS : EXIT_HINT);
        return;
    }
    if (notHost) {
        snprintf(out, size, "%s", EXIT_HINT);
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
    snprintf(out, size, "\x14\x15 Scroll%s%s%s  " EXIT_HINT,
             viewOnly ? "" : "  \x01 Select", switchHint, unbanHint);
}

// The list page the panel shows (a tab or a submenu), and how it came in:
// from the right (+1) when going to the next tab or into a submenu, from the left (-1)
// otherwise.
static int shownPage = -1;
static int pageDirection;
static system_time_t pageTime;
static Tween panelWidth = {.easeInOut = true};
static Tween panelRows = {.easeInOut = true};
static Tween listBar;
static Tween listScroll;

/**
 * A list page as drawn, kept so the previous one can fade out after a switch. menu is -1
 * when there is none.
 */
typedef struct ListPage {
    int menu;
    int party;
    bool notHost;
    float scroll;  ///< the first row shown, fractional while it slides
    float barRow;
} ListPage;
static ListPage lastPage = {.menu = -1};
static ListPage leavingPage = {.menu = -1};

static void draw_list(const PanelLayout* layout, const ListPage* page, float shift,
                      bool inGame, RowFade* fades) {
    // Not at listTop: text is a bit taller than its row, so the first row would always be
    // dimmed. The list fades a row out before it gets here.
    float outerTop = revealTop;
    float listEdge = layout->listTop - LIST_PADDING;
    if (listEdge > revealTop) {
        revealTop = listEdge;
    }
    if (page->menu == HOST_MENU_PLAYERS) {
        draw_player_list(layout, shift, page->party, inGame, page->notHost, page->scroll,
                         page->barRow, fades);
    } else {
        draw_options(page->menu, inGame, layout->left, layout->width, shift,
                     layout->listTop, page->scroll, page->barRow,
                     layout->footerTop - LIST_PADDING, fades);
    }
    revealTop = outerTop;
}

static int page_direction(int from, int to) {
    // Between tabs, also from a submenu, the page follows the tab order.
    if (tab_index(from) != tab_index(to)) {
        int step = (tab_index(to) - tab_index(from) + tabCount) % tabCount;
        return step == 1 ? 1 : -1;
    }
    return hostMenu.parent[from] == to ? -1 : 1;
}

/**
 * The open panel while it opens or closes: first a line in its vertical center grows
 * sideways by lineGrow, then the panel opens up and down from it by expand (both 0..1).
 */
static void draw_panel(float lineGrow, float expand) {
    bool inGame = host_menu_in_game();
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

    int rows = visible_option_count(boxMenu, inGame);
    int cursorRow = cursor_row(boxMenu, inGame);
    int firstRow = list_first_row(boxMenu, cursorRow, rows);

    char controls[128];
    // The list's controls also under a modal, which shows its own.
    build_controls(boxMenu, inGame, notHost, viewOnly, controls, sizeof(controls));
    // With both parties active the position names the list shown.
    char position[32] = "";
    const char* list = "";
    if (!notHost && rows) {
        bool bothLists = players && !inGame && host_menu_lobby_parties_both_active();
        if (bothLists) {
            list = hostMenu.lobbyShowGameParty ? "Party  " : "Lobby  ";
        }
        snprintf(position, sizeof(position), "%s%i / %i", list, cursorRow + 1, rows);
    }
    char info[80];
    float infoWidth = build_info_line(inGame, info, sizeof(info));
    float footerWidth = small_text_width(controls, SMALL_TEXT_PX) + PANEL_PADDING +
                        small_text_width(list, SMALL_TEXT_PX) +
                        small_text_width(POSITION_TEMPLATE, SMALL_TEXT_PX);
    float contentWidth = infoWidth > footerWidth ? infoWidth : footerWidth;
    float tabsWidth = tab_bar_width();
    if (tabsWidth > contentWidth) {
        contentWidth = tabsWidth;
    }
    // At least as wide as the other tabs' footer, so a short footer (PLAYERS) doesn't
    // resize the panel on a tab switch; only its own content makes a page wider.
    float tabFooterWidth = small_text_width(TAB_CONTROLS, SMALL_TEXT_PX) + PANEL_PADDING +
                           small_text_width(POSITION_TEMPLATE, SMALL_TEXT_PX);
    if (tabFooterWidth > contentWidth) {
        contentWidth = tabFooterWidth;
    }
    int width = panel_width(contentWidth + PANEL_PADDING * 2);

    bool listChanged = boxMenu != shownPage;
    // The player list grows around the center, so the tabs and the modal stay centered.
    // It keeps its widest width until the list is left, so names don't shift sideways
    // when a long-named player leaves.
    if (players && !notHost) {
        if (party != playerListParty) {
            playerListParty = party;
            playerListWidth = 0;  // fit the panel to the new list
            listChanged = true;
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
        row_fades_reset();
    }
    // More than a row past the end: several players left at once. The half row keeps a
    // single one leaving, which still slides, clear of rounding.
    if (tween_value(&listScroll, ANIM_SCROLL_US) >
        list_last_first_row(boxMenu, rows) + 1.5f) {
        listChanged = true;
    }
    // Sliding there from the old position would start past the end of a shorter list,
    // with no row in view.
    if (listChanged) {
        tween_snap(&listBar, cursorRow);
        tween_snap(&listScroll, firstRow);
    }
    if (notHost || !rows) {
        rows = 1;  // "Not in a lobby" / "No players"
    }
    if (rows > list_max_rows(boxMenu)) {
        rows = list_max_rows(boxMenu);
    }
    float barRow = tween_follow(&listBar, cursorRow, ANIM_SCROLL_US);
    float scroll = tween_follow(&listScroll, firstRow, ANIM_SCROLL_US);
    PanelLayout layout = panel_layout(tween_follow(&panelWidth, width, ANIM_RESIZE_US),
                                      tween_follow(&panelRows, rows, ANIM_RESIZE_US));
    // Also while only the line shows, so a page switch then doesn't fade out a stale one.
    lastPage = (ListPage){boxMenu, party, notHost, scroll, barRow};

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
    draw_footer(layout.left, layout.width, layout.footerTop, controls, position);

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

static void prepare_drawing() {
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
}

#ifdef SILINIUM_DEBUG
void host_menu_ui_draw_visuals(int localClientNum) {
    prepare_drawing();
    draw_visuals(localClientNum);
}
#endif

void host_menu_ui_draw() {
    prepare_drawing();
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
        // yet. The bar stays as the open menu showed it meanwhile and changes its groups
        // in place afterwards, so a status below it doesn't jump up and back.
        bool showPerformance = hostMenu.showPerformance || closing;
        bool showHint = hostMenu.showControls && !closing;
        draw_status(draw_overlay_bar(showPerformance, showHint));
        return;
    }
    draw_status(draw_overlay_bar(true, false));

    draw_panel_animated(progress);
    snapAnimations = false;
}
