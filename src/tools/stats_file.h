#ifndef STATS_FILE_H
#define STATS_FILE_H

/**
 * @file stats_file.h
 * @brief Saved stats in SCRIPTS_PATH "/stats/<name>.bin" (MP only, local stats buffer).
 */

#include <stdbool.h>
#include <stdint.h>

#define STATS_FILE_NAME_MAX 24
#define STATS_FILE_CLAN_MAX 32           ///< clan tag buffer, NUL included
#define STATS_FILE_PRESTIGE_UNLOCKS 0x1  ///< flags: Prestige Unlocks was on when saved
#define STATS_FILE_CLASS_COUNT 10        ///< customclass1-5, prestigeclass1-5
/** Class name buffer, NUL included, as in the profile. */
#define STATS_FILE_CLASS_NAME_MAX 16
/**
 * flags, only returned by stats_file_load: an Inphect file, which holds neither profile
 * names nor the Prestige Unlocks state.
 */
#define STATS_FILE_NO_PROFILE 0x2
/**
 * flags, only returned by stats_file_load: the file also holds Combat Training stats, for
 * stats_file_load_combat_training.
 */
#define STATS_FILE_COMBAT_TRAINING 0x4
/**
 * The list entry of the Inphect Package's own stats.bin. Not a valid file name, so no
 * saved file can have it.
 */
#define STATS_FILE_INPHECT_NAME "Inphect"

/**
 * Saved with the stats, but kept by the game in the gamer profile, not the stats buffer.
 * The strings are NUL-terminated.
 */
typedef struct StatsFileProfile {
    char clanName[STATS_FILE_CLAN_MAX];
    char classNames[STATS_FILE_CLASS_COUNT][STATS_FILE_CLASS_NAME_MAX];
} StatsFileProfile;

// Errors besides the negative CellFsErrno codes.
#define STATS_FILE_ERROR_INVALID_NAME -1
/** Neither an intact stats file of a known version nor an Inphect file of its size. */
#define STATS_FILE_ERROR_FORMAT -2
#define STATS_FILE_ERROR_FOREIGN -3     ///< Inphect's own file, which is not deleted
#define STATS_FILE_ERROR_NOT_LOADED -4  ///< the game reset the stats during the save
/** The file has Combat Training stats, which a save without them would drop. */
#define STATS_FILE_ERROR_KEEPS_COMBAT_TRAINING -5
/** An interrupted save with this name can't be recovered, a save would overwrite it. */
#define STATS_FILE_ERROR_NOT_RECOVERED -6

/**
 * Turns text into a file name: lowercase, anything but a-z 0-9 _ - becomes _, at most
 * STATS_FILE_NAME_MAX characters. out must hold STATS_FILE_NAME_MAX + 1 bytes.
 */
void stats_file_sanitize_name(const char* text, char* out);
/**
 * Writes the normal and, if the game has them, the Combat Training stats with the profile
 * names and flags. Without them it doesn't replace a file that has them.
 *
 * @param combatTraining set on success: whether the Combat Training stats were saved
 * @return 0 or an error
 */
int stats_file_save(const char* name, const StatsFileProfile* profile, uint32_t flags,
                    bool* combatTraining);
/**
 * Reads and checks a file without touching the stats buffer yet. The profile names are
 * only returned. Also reads the raw dumps of the Inphect Package (STATS_FILE_NO_PROFILE).
 * Combat Training stats are only checked: both share one buffer, so they are loaded with
 * stats_file_load_combat_training after stats_file_apply_loaded took the normal ones
 * over.
 *
 * @return 0 or an error, *profile and *flags are set on success
 */
int stats_file_load(const char* name, StatsFileProfile* profile, uint32_t* flags);
/** Like stats_file_load, for the Combat Training stats of a file that has them. */
int stats_file_load_combat_training(const char* name);
/**
 * Copies the stats from the last successful load, normal or Combat Training, into the
 * matching stats buffer of every local player, keeping their live account and console
 * fields, and marks them dirty (not a guest's). On the main thread, where the game's
 * stats code runs; no save or load may run until it returned, they share the buffer.
 */
void stats_file_apply_loaded();
int stats_file_delete(const char* name);
/**
 * Fills names with up to max saved names (without .bin). Includes
 * STATS_FILE_INPHECT_NAME if Inphect's stats.bin exists.
 *
 * @return how many
 */
int stats_file_list(char (*names)[STATS_FILE_NAME_MAX + 1], int max);
/** Short reason for an error, for the menu. */
const char* stats_file_error_text(int error);

#endif /* STATS_FILE_H */
