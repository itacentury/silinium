#ifndef T5_H
#define T5_H

#include <stdarg.h>
#include <stdbool.h>
#include <types.h>

#include "defines.h"

extern bool isMultiplayer;

extern GSCLoader loader;

t5nd(dvar_s*, Dvar_FindVar, (const char* name));
t5nd(int, Scr_GetNumParam, (int scriptInstance));
t5nd(char*, Scr_GetString, (unsigned int index, scriptInstance_t scriptInstance));
t5nd(int, Scr_GetInt, (unsigned int index, scriptInstance_t scriptInstance));
t5nd(void, Scr_AddInt, (int value, scriptInstance_t scriptInstance));
t5nd(void, Scr_AddString, (const char* value, scriptInstance_t scriptInstance));
t5nd(void*, Hunk_AllocateTempMemoryHigh, (int size));

t5nhd(char*, Scr_LoadRawFile_FastFile,
      (scriptInstance_t inst, const char* filename, const char* extFilename,
       const char* codePos, bool archive));
t5nhd(void, Scr_GetChecksum, (scrChecksum_t * vmChecksum, scriptInstance_t inst));
t5nhd(popd32, Scr_GetFunction, (const char** pName, int* type));

// Writes the name of the alphabetically first .mod file in the mp/zm folder to name (""
// if there is none); count (may be NULL) gets the number of .mod files.
int find_mod_file(char* name, int* count);

// Longest mod folder name the mod list and mod_file_select accept.
#define MOD_NAME_MAX 24
// Other .mod files one mod_file_select disables at most.
#define MOD_FILE_DISABLE_MAX 16
// The subfolders of the mp/zm folder, sorted, at most max. Returns the count.
int mod_folder_list(char (*names)[MOD_NAME_MAX + 1], int max);
// Makes folder ("" for none) the only enabled mod: "<folder>.mod" is kept, renamed back
// from "<folder>.mod.off" or created, every other .mod becomes .mod.off. Returns 0 or the
// first file system error.
int mod_file_select(const char* folder);
void get_or_create_mod_path(char* path);
// Makes the next script load resolve the mod from the folder again. Main thread only,
// between loads.
void hooks_reload_mod_path();
int apply_patches();
// Detects MP/ZM and removes voice chat and video recording. Runs in module_start, before
// the game's main; returns -1 if the process is not Black Ops 1.13.
int init_boot();
// The rest of the setup, once the eboot's modules are loaded. Needs init_boot() first.
int init_game();

#endif
