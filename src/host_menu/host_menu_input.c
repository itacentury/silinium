/**
 * @file host_menu_input.c
 * @brief Pad input of the open menu, polled in the menu thread.
 *
 * The open combo, cursor movement over the visible options, tab switching with L1 / R1
 * and the buttons' actions. Also the menu structure queries the drawing shares
 * (visibility, tabs, modals, fresh_menu).
 */

#include <cell/atomic.h>
#include <sys/timer.h>

#include "host_menu_internal.h"

/** cl_ingame on the previous input poll while the menu was open. */
static bool wasInGame;

/**
 * Menu current, or where it goes back to when it went stale. Only the menu thread writes
 * the result to hostMenu.current; the draw only shows it, so the two never both write it.
 */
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

static int visible_option_count(int m, bool inGame) {
    int count = 0;
    for (int i = 0; i < hostMenu.optionCount[m]; i++) {
        if (option_visible(&hostMenu.options[m][i], inGame)) {
            count++;
        }
    }
    return count;
}

/**
 * Moves the cursor by step (+1/-1) until it lands on a visible option, wrapping around.
 */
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

/**
 * Moves the cursor off an option that got hidden: to the next visible one below, or the
 * last one above when there is none below. No wrap, so a player leaving from the last row
 * doesn't send the cursor to the top. Stays put when nothing is visible.
 */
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

/** Menus drawn as a modal over the list they were opened from. */
static bool is_modal(int m) {
    return m == HOST_MENU_PLAYER || m == HOST_MENU_STATS_FILE || m == HOST_MENU_MOD_LIST;
}

/** Index in tabs of the tab menu m belongs to. */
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

/**
 * Triangle switches between the lobby's two parties, only in the list itself (the modal
 * acts on a member of the shown one).
 */
static bool can_switch_lists(int m, bool inGame) {
    return m == HOST_MENU_PLAYERS && !inGame && host_menu_lobby_parties_both_active();
}

/**
 * Square clears the ban list, only in the list itself and only while it holds a name. Not
 * limited to the host: in game the list is still the one the lobby checks afterwards.
 */
static bool can_unban_all(int m, bool inGame) {
    return m == HOST_MENU_PLAYERS && (inGame || host_menu_lobby_view_party()) &&
           host_menu_ban_count() > 0;
}

/** Set when the menu opens, cleared once every button is up. */
static bool waitRelease;

/** Next (+1) or previous (-1) tab, wrapping around. */
static void switch_tab(int m, int step) {
    int i = (tab_index(m) + step + TAB_COUNT) % TAB_COUNT;
    hostMenu.current = tabs[i];
}

/** R1 goes to the next tab, L1 to the previous one. Both in one poll cancel out. */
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

/** Forgets a Cross pressed since the last poll. */
static void drop_cross_press() {
    cellAtomicAnd32(&hostMenu.buttonTaps, ~CELL_PAD_CTRL_CROSS);
}

void host_menu_ui_handle_input() {
    uint16_t digital1 = hostMenu.pad.button[CELL_PAD_BTN_OFFSET_DIGITAL1];
    uint16_t digital2 = hostMenu.pad.button[CELL_PAD_BTN_OFFSET_DIGITAL2];

    if (!hostMenu.open) {
        if (host_menu_open_combo(digital1, digital2)) {
            // Back on the tab that was open last.
            hostMenu.current = tabs[tab_index(hostMenu.current)];
            cellAtomicStore32(&hostMenu.buttonTaps, 0);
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
    // tabs or run an option later.
    uint32_t pressed = cellAtomicStore32(&hostMenu.buttonTaps, 0);
    int tabStep = shoulder_tab_step(pressed);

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
    } else if (pressed & CELL_PAD_CTRL_CROSS) {
        // The buttons come before the D-pad: a press is reported only once and would be
        // lost while a direction is still held.
        if (option_visible(option, inGame)) {
            if (option->type == HOST_MENU_TYPE_BOOL) {
                *(bool*)option->value ^= 1;
            }
            option->func();
        }
        sys_timer_usleep(200000);
        // A quick double press on a player must not run Kick in the modal it opened.
        drop_cross_press();
    } else if (pressed & CELL_PAD_CTRL_CIRCLE) {
        if (is_tab(m)) {
            close_menu();
        } else {
            hostMenu.current = hostMenu.parent[m];
            sys_timer_usleep(150000);
        }
    } else if (pressed & CELL_PAD_CTRL_TRIANGLE) {
        if (can_switch_lists(m, inGame)) {
            hostMenu.lobbyShowGameParty ^= 1;
        }
        sys_timer_usleep(200000);
    } else if (pressed & CELL_PAD_CTRL_SQUARE) {
        if (can_unban_all(m, inGame)) {
            hostMenu.unbanAllPending = true;
        }
        sys_timer_usleep(200000);
    } else if (digital1 & CELL_PAD_CTRL_UP) {
        move_cursor(m, -1, inGame);
        sys_timer_usleep(150000);
    } else if (digital1 & CELL_PAD_CTRL_DOWN) {
        move_cursor(m, 1, inGame);
        sys_timer_usleep(150000);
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
