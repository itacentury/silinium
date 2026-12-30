/**
 * @file host_menu_input.c
 * @brief Pad input: the cellPadGetData hook and the open menu, polled in the menu thread.
 *
 * The hook latches the presses and hides the buttons from the game. The rest: the open
 * combo, cursor movement over the visible options, tab switching with L1 / R1 and the
 * buttons' actions. Also the menu structure queries the drawing shares (visibility, tabs,
 * modals, fresh_menu).
 */

#include <cell/atomic.h>
#include <string.h>
#include <sys/timer.h>

#include "host_menu_internal.h"
#include "system/region_lock.h"

/** host_menu_in_game on the previous input poll while the menu was open. */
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
    for (int i = 0; i < tabCount; i++) {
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
    int i = (tab_index(m) + step + tabCount) % tabCount;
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

/** The buttons are exactly L1 + D-pad left + Triangle, the combo that opens the menu. */
static bool is_open_combo(uint16_t digital1, uint16_t digital2) {
    return digital1 == CELL_PAD_CTRL_LEFT &&
           digital2 == (CELL_PAD_CTRL_L1 | CELL_PAD_CTRL_TRIANGLE);
}

/**
 * Buttons the game doesn't get until they are released, DIGITAL1 in the upper and
 * DIGITAL2 in the lower 16 bits, per port as the game polls every connected one. So none
 * held while the menu closes reaches the game, however long it is held. While the menu is
 * open these are all held buttons except Select and sprint.
 */
static uint32_t hiddenPadButtons[CELL_PAD_MAX_PORT_NUM];

/**
 * The stick button that sprints in the player's button layout, 0 outside of a match. It
 * is R3 in Lefty, where L3 is melee. In split screen the first player's layout counts for
 * both, which port belongs to whom isn't known here.
 */
static uint16_t sprint_button() {
    if (!host_menu_in_game()) {
        return 0;
    }
    // The keys and the pad bits of L3 and R3 both follow each other.
    for (int i = 0; i < 2; i++) {
        const char* binding = KEY_BINDING(T5_KeyLeftStick + i);
        if (binding && strcmp(binding, "+breath_sprint") == 0) {
            return CELL_PAD_CTRL_L3 << i;
        }
    }
    return 0;
}

int PadGetData_Hook(uint32_t port, CellPadData* data) {
    int res = PadGetData_Trampoline(port, data);

    if (res == CELL_PAD_OK && data->len > 0 && port < CELL_PAD_MAX_PORT_NUM) {
        memcpy(&hostMenu.pad, data, sizeof(CellPadData));

        uint16_t digital1 = data->button[CELL_PAD_BTN_OFFSET_DIGITAL1];
        uint16_t digital2 = data->button[CELL_PAD_BTN_OFFSET_DIGITAL2];
        uint32_t buttons = (uint32_t)digital1 << 16 | digital2;
        uint32_t hidden = hiddenPadButtons[port] & buttons;

        if (hostMenu.open) {
            // Presses from every pad count on purpose (unlike the D-pad, which comes from
            // the last port read), so any of the host's controllers can use the menu.
            cellAtomicOr32(&hostMenu.buttonTaps, digital2 & ~hidden);

            // Hide all buttons except Select and sprint from the game while the menu is
            // open (sticks stay active).
            hidden =
                buttons & ~((uint32_t)(CELL_PAD_CTRL_SELECT | sprint_button()) << 16);
            memset(&data->button[CELL_PAD_BTN_OFFSET_PRESS_RIGHT], 0,
                   (CELL_PAD_BTN_OFFSET_PRESS_R2 - CELL_PAD_BTN_OFFSET_PRESS_RIGHT + 1) *
                       sizeof(*data->button));
        } else if (is_open_combo(digital1, digital2) && host_menu_available()) {
            // The Triangle of the open combo would open the friends menu in the lobby and
            // switch the weapon in game, and its L1 would count as a press in the menu.
            // The menu thread only sets hostMenu.open later. Only the exact combo counts.
            hidden = buttons;
        }
        hiddenPadButtons[port] = hidden;
        data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] = digital1 & ~(hidden >> 16);
        data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] = digital2 & ~hidden;
    }
    return res;
}

/** Changes an INT option by step (+1/-1), wrapping around. */
static void change_value(const HostMenuOption* option, int step) {
    signed char* value = (signed char*)option->value;
    *value += step;
    if (*value < option->min) {
        *value = option->max;
    } else if (*value > option->max) {
        *value = option->min;
    }
    if (option->applyOnChange) {
        option->func();
    }
}

/** Forgets a Cross pressed since the last poll. */
static void drop_cross_press() {
    cellAtomicAnd32(&hostMenu.buttonTaps, ~CELL_PAD_CTRL_CROSS);
}

void host_menu_ui_handle_input() {
    uint16_t digital1 = hostMenu.pad.button[CELL_PAD_BTN_OFFSET_DIGITAL1];
    uint16_t digital2 = hostMenu.pad.button[CELL_PAD_BTN_OFFSET_DIGITAL2];

    if (!hostMenu.open) {
        if (is_open_combo(digital1, digital2) && host_menu_available()) {
            // Back on the tab that was open last.
            hostMenu.current = tabs[tab_index(hostMenu.current)];
            cellAtomicStore32(&hostMenu.buttonTaps, 0);
            if (!isMultiplayer) {
                // Still on if the boot patch was skipped on a German console.
                hostMenu.germanRegionLock = region_lock_active();
            }
            hostMenu.open = true;
            waitRelease = true;
            wasInGame = host_menu_in_game();
            if (!wasInGame) {
                rescan_lobby_mod();
            }
            sys_timer_usleep(200000);
        }
        return;
    }

    // A campaign level started with the menu open.
    if (!host_menu_available()) {
        close_menu();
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

    bool inGame = host_menu_in_game();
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
    } else if (digital1 & (CELL_PAD_CTRL_UP | CELL_PAD_CTRL_DOWN)) {
        move_cursor(m, digital1 & CELL_PAD_CTRL_UP ? -1 : 1, inGame);
        sys_timer_usleep(150000);
    } else if (digital1 & (CELL_PAD_CTRL_LEFT | CELL_PAD_CTRL_RIGHT)) {
        if (option->type == HOST_MENU_TYPE_INT) {
            change_value(option, digital1 & CELL_PAD_CTRL_LEFT ? -1 : 1);
        }
        sys_timer_usleep(125000);
    }
}
