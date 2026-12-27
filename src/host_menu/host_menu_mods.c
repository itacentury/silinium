/**
 * @file host_menu_mods.c
 * @brief Change Mod.
 *
 * The list of mod folders, the modal to pick one and the switch of the .mod files, plus
 * the mod shown on the panel's info line (rescanned in the lobby, where the last load may
 * be outdated).
 */

#include <ppu_intrinsics.h>
#include <stdio.h>
#include <string.h>

#include "host_menu_internal.h"
#include "t5.h"

/**
 * The .mod file in the folder when the menu was last opened in the lobby or returned to
 * it from a match, where the mod of the last load may be outdated.
 */
static char lobbyModName[256];

/**
 * Scans into a local buffer, so the info line drawn meanwhile doesn't see the name
 * cleared or a candidate the scan later replaces.
 */
static void rescan_lobby_mod() {
    char name[sizeof(lobbyModName)];
    find_mod_file(name, NULL);
    strcpy(lobbyModName, name);
}

/** As many as a menu holds, None included; the modal scrolls past LIST_VISIBLE_ROWS. */
#define MOD_LIST_MAX HOST_MENU_MAX_OPTIONS
/**
 * The mod folders of HOST_MENU_MOD_LIST after its first row (None), double-buffered like
 * statsNames, so each drawn row is a complete old or new name.
 */
static char modNames[2][MOD_LIST_MAX][MOD_NAME_MAX + 1];
static int modNamesActive;  // buffer the options of HOST_MENU_MOD_LIST point into
static int modCount;

static void select_mod();

/** In place instead of add_option, so the drawn option count never drops meanwhile. */
static void set_mod_option(int i, const char* text) {
    HostMenuOption* option = &hostMenu.options[HOST_MENU_MOD_LIST][i];
    option->text = text;
    option->type = HOST_MENU_TYPE_ACTION;
    option->value = 0;
    option->min = 0;
    option->max = 0;
    option->func = select_mod;
}

/** Row of the enabled mod in HOST_MENU_MOD_LIST, 0 (None) if it isn't listed. */
static int active_mod_row() {
    size_t len = strlen(lobbyModName);
    if (len <= 4) {
        return 0;
    }
    for (int i = 0; i < modCount; i++) {
        const char* name = modNames[modNamesActive][i];
        if (strlen(name) == len - 4 && !strncmp(name, lobbyModName, len - 4)) {
            return i + 1;
        }
    }
    return 0;
}

static void build_mod_list() {
    int next = !modNamesActive;
    int count = mod_folder_list(modNames[next], MOD_LIST_MAX - 1);
    // The names have to be visible before the options pointing to them.
    __lwsync();
    set_mod_option(0, "None");
    for (int i = 0; i < count; i++) {
        set_mod_option(i + 1, modNames[next][i]);
    }
    __lwsync();
    hostMenu.optionCount[HOST_MENU_MOD_LIST] = count + 1;
    modNamesActive = next;
    modCount = count;
}

static void open_mod_modal() {
    rescan_lobby_mod();
    build_mod_list();
    hostMenu.cursor[HOST_MENU_MOD_LIST] = active_mod_row();
    hostMenu.current = HOST_MENU_MOD_LIST;
}

/**
 * The info line shows the rescan, so a partly failed switch shows
 * what is really enabled. The next match loads it, Scr_LoadRawFile_FastFile_Hook resolves
 * the mod on every load.
 */
static void select_mod() {
    int i = hostMenu.cursor[HOST_MENU_MOD_LIST];
    hostMenu.current = HOST_MENU_SETTINGS;
    if (i > modCount || Dvar_GetBool("cl_ingame")) {
        return;
    }
    char folder[MOD_NAME_MAX + 1] = "";
    if (i > 0) {
        strcpy(folder, modNames[modNamesActive][i - 1]);
    }
    int err = mod_file_select(folder);
    // Also after a failure, the folder may have changed partly. Without it a script load
    // after the last match could keep the old mod for the next one. Queued, a load may
    // already run (cl_ingame is still false while the host compiles the server scripts).
    hostMenu.modReloadPending = true;
    rescan_lobby_mod();

    char text[64];
    if (err) {
        snprintf(text, sizeof(text), "Mod change failed (0x%08X)", err);
    } else if (*folder) {
        // Fits the status line with the longest folder name.
        snprintf(text, sizeof(text), "Mod '%s' set for the next match", folder);
    } else {
        snprintf(text, sizeof(text), "Mod disabled");
    }
    report_result(text, !err);
}

/** The info line "Mod: <name>" into line. Returns its width. */
static float build_info_line(bool inGame, char* line, int size) {
    // In game the mod of the current match, in the lobby the one the next match will
    // load. Shown without the ".mod" extension. A non-host only knows its own mod, not
    // the server's.
    const char* mod = inGame ? loader.currentModName : lobbyModName;
    const char* label = can_manage_players(inGame) ? "Mod" : "Local mod";
    size_t len = strlen(mod);
    if (len > 4) {
        snprintf(line, size, "%s: %.*s", label, (int)(len - 4), mod);
    } else {
        snprintf(line, size, "%s: None", label);
    }
    return small_text_width(line, SMALL_TEXT_PX);
}
