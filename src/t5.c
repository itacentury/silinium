#include "t5.h"

#include <cell/error.h>
#include <cell/fs/cell_fs_file_api.h>
#include <stdio.h>
#include <sys/memory.h>
#include <sys/timer.h>

#include "cshook.h"
#include "gameplay/precam_anims.h"
#include "gameplay/variable_zoom.h"
#include "host_menu/host_menu.h"
#include "notify.h"
#include "offsets.h"
#include "party/friend_party.h"
#include "party/keep_host.h"
#include "protection/anti_freeze.h"
#include "protection/client_command.h"
#include "string.h"
#include "system/region_lock.h"
#include "system/video_record.h"
#include "system/voice_chat.h"
#include "utils.h"

bool isMultiplayer;
GSCLoader loader;

void init_offsets() {
    // Set native offsets
    t5ni(Dvar_FindVar);
    t5ni(Scr_GetNumParam);
    t5ni(Scr_GetString);
    t5ni(Scr_GetInt);
    t5ni(Scr_AddInt);
    t5ni(Scr_AddString);
    t5ni(Hunk_AllocateTempMemoryHigh);
}

/** Natives used by both the anti-freeze and the host menu, set before either inits. */
static void init_shared_offsets() {
    t5ni(SV_Cmd_ArgvBuffer);
    t5ni(Material_RegisterHandle);
    t5ni(I_stricmp);
}

int init_hooks() {
    // Set hooks offsets
    t5nhi(Scr_LoadRawFile_FastFile);
    t5nhi(Scr_GetChecksum);
    t5nhi(Scr_GetFunction);

    // Create and enable hooks
    int res;
    if ((res = cs_hook_install(Scr_LoadRawFile_FastFile, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(Scr_GetChecksum, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(Scr_GetFunction, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }

    return 0;
}

int apply_patches() {
    // No error on oversized temp allocations (used for the replaced files), and every
    // dvar becomes settable.
    const InstructionPatch patches[] = {
        {t5o(Hunk_AllocateTempMemoryHigh_ErrorCheck), 0x419D00C4, PPC_NOP},
        {t5o(Dvar_SetVariant_ReadOnlyCheck), isMultiplayer ? 0x409A0058 : 0x409A005C,
         PPC_NOP},
        {t5o(Dvar_SetVariant_WriteProtectedCheck),
         isMultiplayer ? 0x409E0090 : 0x409E0094, PPC_NOP},
        {t5o(Dvar_SetVariant_CheatCheck), 0x4182FE70,
         PPC_B(t5o(Dvar_SetVariant_CheatCheck), t5o(Dvar_SetVariant_CheatCheckTarget))},
    };

    int res;
    for (int i = 0; i < sizeof(patches) / sizeof(*patches); i++) {
        if ((res = apply_instruction_patch(&patches[i], true)) < 0) {
            return res;
        }
    }

    return 0;
}

int find_mod_file(char* name, int* count) {
    char pathMods[CELL_FS_MAX_FS_PATH_LENGTH];
    sprintf(pathMods, SCRIPTS_PATH "/%s", isMultiplayer ? "mp" : "zm");

    *name = 0;
    if (count) {
        *count = 0;
    }

    int fd;
    CellFsErrno err = cellFsOpendir(pathMods, &fd);
    if (err != CELL_FS_SUCCEEDED) {
        return err;
    }

    uint64_t read = sizeof(CellFsDirent);
    CellFsDirent ent;
    while (!cellFsReaddir(fd, &ent, &read)) {
        if (!read) {
            break;
        }

        // Only names ending in ".mod" count, so e.g. "welcome.mod.off" disables a mod.
        size_t len = strlen(ent.d_name);
        if (len <= 4 || strcmp(ent.d_name + len - 4, ".mod") != 0) {
            continue;
        }
        if (count) {
            (*count)++;
        }
        // The readdir order is undefined, the alphabetically first one makes the choice
        // stable when there are several.
        if (!*name || strcmp(ent.d_name, name) < 0) {
            strcpy(name, ent.d_name);
        }
    }

    cellFsClosedir(fd);
    return CELL_FS_SUCCEEDED;
}

/** Sorted insert like the stats list, names past max are dropped. */
static int insert_mod_name(char (*names)[MOD_NAME_MAX + 1], int count, int max,
                           const char* name) {
    int i = count;
    while (i > 0 && strcmp(names[i - 1], name) > 0) {
        if (i < max) {
            strcpy(names[i], names[i - 1]);
        }
        i--;
    }
    if (i >= max) {
        return count;
    }
    strcpy(names[i], name);
    return count < max ? count + 1 : count;
}

int mod_folder_list(char (*names)[MOD_NAME_MAX + 1], int max) {
    char pathMods[CELL_FS_MAX_FS_PATH_LENGTH];
    sprintf(pathMods, SCRIPTS_PATH "/%s", isMultiplayer ? "mp" : "zm");

    int fd;
    if (cellFsOpendir(pathMods, &fd) != CELL_FS_SUCCEEDED) {
        return 0;
    }
    int count = 0;
    CellFsDirent entry;
    uint64_t read;
    while (cellFsReaddir(fd, &entry, &read) == CELL_FS_SUCCEEDED && read) {
        // Capitals are fine here: the mod folder's name comes from the .mod file, only
        // the paths below it are requested lowercase by the game.
        if (entry.d_type != CELL_FS_TYPE_DIRECTORY || entry.d_name[0] == '.' ||
            strlen(entry.d_name) > MOD_NAME_MAX) {
            continue;
        }
        count = insert_mod_name(names, count, max, entry.d_name);
    }
    cellFsClosedir(fd);
    return count;
}

/**
 * "<name>.mod" -> "<name>.mod.off". cellFsRename doesn't replace an existing file, so an
 * older "<name>.mod.off" is removed first.
 */
static CellFsErrno disable_mod_file(const char* pathMods, const char* fileName) {
    char from[CELL_FS_MAX_FS_PATH_LENGTH];
    char to[CELL_FS_MAX_FS_PATH_LENGTH];
    snprintf(from, sizeof(from), "%s/%s", pathMods, fileName);
    snprintf(to, sizeof(to), "%s/%s.off", pathMods, fileName);
    CellFsErrno err = cellFsRename(from, to);
    if (err == CELL_FS_EEXIST && (err = cellFsUnlink(to)) == CELL_FS_SUCCEEDED) {
        err = cellFsRename(from, to);
    }
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Cannot rename '%s' to '%s' (0x%08X).", from, to, err);
    }
    return err;
}

/**
 * Makes "<folder>.mod" exist: kept if it does, else its ".mod.off" is renamed back, else
 * an empty one is created.
 */
static CellFsErrno enable_mod_file(const char* pathMods, const char* folder) {
    char path[CELL_FS_MAX_FS_PATH_LENGTH];
    char offPath[CELL_FS_MAX_FS_PATH_LENGTH];
    snprintf(path, sizeof(path), "%s/%s.mod", pathMods, folder);
    snprintf(offPath, sizeof(offPath), "%s.off", path);

    CellFsStat status;
    if (cellFsStat(path, &status) == CELL_FS_SUCCEEDED) {
        return CELL_FS_SUCCEEDED;
    }
    CellFsErrno err;
    if (cellFsStat(offPath, &status) == CELL_FS_SUCCEEDED) {
        err = cellFsRename(offPath, path);
        if (err != CELL_FS_SUCCEEDED) {
            printf(T5ERROR "Cannot rename '%s' to '%s' (0x%08X).", offPath, path, err);
        }
        return err;
    }
    int fd;
    err = cellFsOpen(path, CELL_FS_O_CREAT | CELL_FS_O_WRONLY, &fd, NULL, 0);
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Cannot create '%s' (0x%08X).", path, err);
        return err;
    }
    cellFsClose(fd);
    return CELL_FS_SUCCEEDED;
}

/** The first "*.mod" in the folder other than keep, "" if there is none. */
static CellFsErrno find_other_mod_file(const char* pathMods, const char* keep,
                                       char* name) {
    *name = 0;
    int fd;
    CellFsErrno err = cellFsOpendir(pathMods, &fd);
    if (err != CELL_FS_SUCCEEDED) {
        return err;
    }
    CellFsDirent entry;
    uint64_t read;
    while (cellFsReaddir(fd, &entry, &read) == CELL_FS_SUCCEEDED && read) {
        size_t len = strlen(entry.d_name);
        if (len > 4 && !strcmp(entry.d_name + len - 4, ".mod") &&
            strcmp(entry.d_name, keep) != 0) {
            strcpy(name, entry.d_name);
            break;
        }
    }
    cellFsClosedir(fd);
    return CELL_FS_SUCCEEDED;
}

int mod_file_select(const char* folder) {
    char pathMods[CELL_FS_MAX_FS_PATH_LENGTH];
    sprintf(pathMods, SCRIPTS_PATH "/%s", isMultiplayer ? "mp" : "zm");

    // The new one first, so a load meanwhile always finds a .mod (at worst the old one).
    CellFsErrno err = CELL_FS_SUCCEEDED;
    if (*folder && (err = enable_mod_file(pathMods, folder)) != CELL_FS_SUCCEEDED) {
        return err;
    }

    char keep[MOD_NAME_MAX + 5];
    snprintf(keep, sizeof(keep), "%s.mod", folder);

    // One other .mod per pass, renamed only after the directory is closed, so the listing
    // isn't changed while it is read. Stops at the first failure, the file would be found
    // again.
    char other[sizeof(((CellFsDirent*)0)->d_name)];
    while ((err = find_other_mod_file(pathMods, keep, other)) == CELL_FS_SUCCEEDED &&
           *other) {
        if ((err = disable_mod_file(pathMods, other)) != CELL_FS_SUCCEEDED) {
            return err;
        }
    }
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Cannot open '%s' (0x%08X).", pathMods, err);
        return err;
    }

    // The loader takes the alphabetically first .mod, so anything else left would win.
    char enabled[sizeof(loader.currentModName)];
    if ((err = find_mod_file(enabled, NULL)) != CELL_FS_SUCCEEDED) {
        return err;
    }
    if (strcmp(enabled, *folder ? keep : "") != 0) {
        printf(T5ERROR "'%s' is still enabled.", enabled);
        return CELL_FS_EEXIST;
    }
    return CELL_FS_SUCCEEDED;
}

void get_or_create_mod_path(char* path) {
    CellFsErrno err;
    char pathMods[CELL_FS_MAX_FS_PATH_LENGTH];
    sprintf(pathMods, SCRIPTS_PATH "/%s", isMultiplayer ? "mp" : "zm");

    *path = 0;

    // Check scripts folder existing and create it if necessary
    err = cellFsMkdir(SCRIPTS_PATH, CELL_FS_DEFAULT_CREATE_MODE_1);
    if (err != CELL_FS_SUCCEEDED && err != CELL_FS_EEXIST) {
        printf(T5ERROR "Cannot create the path '%s' (0x%08X).", SCRIPTS_PATH, err);
        *loader.currentModName = 0;
        return;
    }

    err = cellFsMkdir(pathMods, CELL_FS_DEFAULT_CREATE_MODE_1);
    if (err != CELL_FS_SUCCEEDED && err != CELL_FS_EEXIST) {
        printf(T5ERROR "Cannot create the path '%s' (0x%08X).", pathMods, err);
        *loader.currentModName = 0;
        return;
    }

    // Scan into a local buffer, so the menu (drawn during loads too) doesn't see the name
    // cleared or partly written for the whole directory scan.
    char name[sizeof(loader.currentModName)];
    int count;
    err = find_mod_file(name, &count);
    strcpy(loader.currentModName, name);
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Cannot open '%s' (0x%08X).", pathMods, err);
        return;
    }
    if (count > 1) {
        printf(T5WARNING "%d .mod files in '%s', using '%.*s' (alphabetically first).",
               count, pathMods, (int)(strlen(name) - 4), name);
    }
    if (!*name) {
        return;
    }

    sprintf(path, "%s/%s", pathMods, name);
    path[strlen(path) - 4] = 0;
}

int init_boot() {
    // Current process is Black Ops MP 1.13 MP or ZM?
    if (*(int*)(0x1002C) == 0xB5A4A0) {
        isMultiplayer = true;
    } else if (*(int*)(0x1002C) == 0xA56728) {
        isMultiplayer = false;
    } else {
        printf(T5ERROR "The process is not Black Ops 1.13 MP/ZM.");
        return -1;
    }

    // The removals only patch eboot code and import stubs, so they need neither the
    // launcher's wait for the modules nor resolved imports. Running them here, before the
    // game's main, keeps them ahead of the voice init, the cellRec load and the setup of
    // the protocol version on every boot.
    int err;
    if ((err = voice_chat_remove()) < 0) {
        printf(T5ERROR "Voice chat removal failed (0x%08X), it may be partially applied.",
               err);
    }
    // MP only, ZM doesn't load cellRec.
    if (isMultiplayer && (err = video_record_remove()) < 0) {
        printf(T5ERROR
               "Video recording removal failed (0x%08X), it may be partially applied.",
               err);
    }
    // ZM only, MP uses the same protocol version for all title IDs.
    if (!isMultiplayer && (err = region_lock_remove()) < 0) {
        printf(T5ERROR "Region lock removal failed (0x%08X).", err);
    }
    return 0;
}

static void init_anti_freeze() {
    int err;
    if ((err = anti_freeze_init()) < 0) {
        printf(T5ERROR "Anti-Freeze init failed (0x%08X), it may be partially active.",
               err);
    } else {
        printf(T5INFO "Anti-Freeze ready.");
    }
}

/** Features that only exist for MP. */
static void init_mp_features() {
    int err;
    if ((err = friend_party_init()) < 0) {
        printf(T5ERROR "Friends As Party init failed (0x%08X).", err);
    }

    if ((err = precam_anims_init()) < 0) {
        printf(T5ERROR "Precam Animations init failed (0x%08X).", err);
    }

    if ((err = variable_zoom_init()) < 0) {
        printf(T5ERROR "Variable Zoom init failed (0x%08X), it may be partially active.",
               err);
    }
}

int init_game() {
    // Init offsets / hooks / patches according MP/ZM
    int err;
    init_offsets();
    if ((err = init_hooks()) < 0) {
        printf(T5ERROR "Hooks install failed (0x%08X).", err);
        return -2;
    }
    if ((err = apply_patches()) < 0) {
        printf(T5ERROR "Patches failed (0x%08X).", err);
        return -3;
    }

    // 0x440, or 0xC40 if the region lock is still on. The launcher only waits for the
    // modules; that the game's main has set it by now is unverified. 0xFFFFFFFF, its
    // initial value, means this ran too early.
    if (!isMultiplayer) {
        printf(T5INFO "Protocol version 0x%X.", *(volatile int*)T5_NetProtocol_ZM);
    }

    // The loader keeps running if any of these fail.
    init_shared_offsets();
    notify_init();
    init_anti_freeze();
    if ((err = host_menu_init()) < 0) {
        printf(T5ERROR "Host menu init failed (0x%08X).", err);
    } else {
        printf(T5INFO "Host menu ready.");
    }
    if ((err = keep_host_init()) < 0) {
        printf(T5ERROR "Keep Host init failed (0x%08X), it may be partially active.",
               err);
    }
    if (isMultiplayer) {
        init_mp_features();
    }

    // Show a warning on boot in case no mod is set
    char modPath[CELL_FS_MAX_FS_PATH_LENGTH];
    get_or_create_mod_path(modPath);
    if (!*modPath) {
        printf(T5WARNING
               "Mod file not found, create a .mod file in '%s/%s' with a name that is "
               "equal to a mod folder to load it (no game restart required using ftp).",
               SCRIPTS_PATH, isMultiplayer ? "mp" : "zm");
    }
    return 0;
}
