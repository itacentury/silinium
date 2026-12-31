/**
 * @file host_menu_stats.c
 * @brief Save / Load / Delete Stats.
 *
 * The Load Stats list and the modal per file. The options queue the action;
 * host_menu_ui_run_stats_actions runs it in the menu thread (file access) and reports the
 * result as a PS3 notification or in the status line.
 */

#include <ppu_intrinsics.h>
#include <stdio.h>
#include <string.h>

#include "host_menu_internal.h"
#include "notify.h"
#include "tools/player_stats.h"

/**
 * As a PS3 notification, or in the menu if webMAN didn't take it. Blocks while webMAN is
 * asked, so only the menu thread reports.
 */
static void report_result(const char* text, bool success) {
    char popup[96];
    snprintf(popup, sizeof(popup), "Silinium: %s", text);
    bool shown = success ? notify_popup(popup, NOTIFY_ICON_INFO, NOTIFY_SOUND_OK)
                         : notify_popup(popup, NOTIFY_ICON_CAUTION, NOTIFY_SOUND_ERROR);
    if (!shown) {
        show_status(text);
    }
}

/** Set by the keyboard callback on the UI thread, reported by the menu thread. */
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

/**
 * In place instead of add_option, so the drawn option count never drops to 0 meanwhile.
 */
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

/** The keyboard only works while the menu is closed, so it is opened by Menu_PaintAll. */
static void save_stats() {
    const char* error = player_stats_read_error(STATS_KIND_NORMAL);
    if (error) {
        report_result(error, false);
        return;
    }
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

/** The name is copied, so a list rebuilt meanwhile doesn't change the file acted on. */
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

static void run_save_stats() {
    // Checked again because the state can change while the name is typed. An empty buffer
    // would replace a good file of the same name.
    const char* error = player_stats_read_error(STATS_KIND_NORMAL);
    if (error) {
        report_result(error, false);
        return;
    }
    char text[64];
    uint32_t flags = hostMenu.prestigeUnlocks ? STATS_FILE_PRESTIGE_UNLOCKS : 0;
    bool combatTraining = false;
    int err = stats_file_save(hostMenu.saveStatsName, &hostMenu.saveStatsProfile, flags,
                              &combatTraining);
    if (err) {
        snprintf(text, sizeof(text), "Save failed: %s", stats_file_error_text(err));
    } else {
        snprintf(text, sizeof(text), "Stats '%s' saved%s", hostMenu.saveStatsName,
                 combatTraining ? "" : " without Combat Training");
    }
    report_result(text, !err && combatTraining);
}

/**
 * Prestige Unlocks is taken over as saved: stats with prestige items picked through it
 * lose them on the next lobby join without it (see DDL_SetFromString_Hook). An Inphect
 * file doesn't hold it, so it stays as it is.
 *
 * @return whether the Combat Training stats have to be loaded next, which then reports
 *         the result
 */
static bool run_load_stats() {
    const char* error = player_stats_change_error(STATS_KIND_NORMAL);
    if (error) {
        report_result(error, false);
        return false;
    }
    char text[64];
    uint32_t flags;
    int err = stats_file_load(hostMenu.statsActionName, &hostMenu.loadedProfile, &flags);
    if (err) {
        snprintf(text, sizeof(text), "Load failed: %s", stats_file_error_text(err));
        report_result(text, false);
        return false;
    }
    hostMenu.loadedHasProfile = !(flags & STATS_FILE_NO_PROFILE);
    // Stats and clan tag have to be visible before the flag that marks them ready.
    __lwsync();
    hostMenu.statsLoadPending = true;
    if (hostMenu.loadedHasProfile) {
        hostMenu.prestigeUnlocks = flags & STATS_FILE_PRESTIGE_UNLOCKS;
        prestige_unlocks();
    }
    if (flags & STATS_FILE_COMBAT_TRAINING) {
        return true;
    }
    snprintf(text, sizeof(text), "Stats '%s' loaded", hostMenu.statsActionName);
    report_result(text, true);
    return false;
}

/** Logs why it failed, the reason doesn't fit into the menu text next to a long name. */
static bool load_combat_training(bool inGame) {
    const char* error = inGame ? "a match started"
                               : player_stats_change_error(STATS_KIND_COMBAT_TRAINING);
    if (error) {
        printf(T5WARNING "Load Stats: Combat Training left out (%s).", error);
        return false;
    }
    // Logs its own errors.
    return stats_file_load_combat_training(hostMenu.statsActionName) == 0;
}

/** Runs once the normal stats are applied, because both use the same file buffer. */
static void run_load_combat_training(bool inGame) {
    char text[80];
    if (!load_combat_training(inGame)) {
        snprintf(text, sizeof(text), "Stats '%s' loaded without Combat Training",
                 hostMenu.statsActionName);
        report_result(text, false);
        return;
    }
    // The clan tag and class names were applied with the normal stats.
    hostMenu.loadedHasProfile = false;
    // The stats have to be visible before the flag that marks them ready.
    __lwsync();
    hostMenu.statsLoadPending = true;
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
    // Before a pending save, so that never saves a half loaded state.
    if (hostMenu.statsAction == HOST_MENU_STATS_LOAD_COMBAT_TRAINING) {
        run_load_combat_training(inGame);
        // Like below, the file access takes a moment here too.
        drop_cross_press();
        hostMenu.statsAction = HOST_MENU_STATS_NONE;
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
    HostMenuStatsAction next = HOST_MENU_STATS_NONE;
    if (action == HOST_MENU_STATS_LOAD && !inGame) {
        if (run_load_stats()) {
            next = HOST_MENU_STATS_LOAD_COMBAT_TRAINING;
        }
    } else if (action == HOST_MENU_STATS_LOAD) {
        report_result("Load skipped: stats can only be loaded in the lobby", false);
    } else if (action == HOST_MENU_STATS_DELETE) {
        run_delete_stats();
    }
    if (action != HOST_MENU_STATS_NONE) {
        // The file access takes a moment, a press meanwhile was meant for the old list.
        drop_cross_press();
    }
    hostMenu.statsAction = next;
}
