#include "stats_file.h"

#include <cell/cell_fs.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/fs_external.h>

#include "defines.h"
#include "offsets.h"
#include "utils.h"

#define STATS_DIR SCRIPTS_PATH "/stats"
#define STATS_FILE_EXTENSION ".bin"
#define STATS_FILE_TEMP_EXTENSION ".tmp"
/** 2: class names in the header (first released format), 3: gamertag */
#define STATS_FILE_VERSION 3
#define STATS_FILE_VERSION_MIN 2  ///< oldest version that still loads
#define STATS_FILE_RECOVER_MAX 8  ///< orphaned temporary files handled per listing

// The Inphect Package's Save Stats writes INPHECT_STATS_SIZE bytes of the stats buffer
// from 0x208B800 (T5_Stats_Base + 0x200) to its stats.bin, raw without a header, and its
// Load Stats reads them back there (InphectBO1.sprx 0x80003C60 / 0x80003D84, see
// reverseinphect). The range starts in attachments and ends in weaponstats, so the
// bytes around it keep their current values.
#define INPHECT_STATS_OFFSET 0x200
#define INPHECT_STATS_SIZE 0x9383
#define INPHECT_STATS_PATH "/dev_hdd0/tmp/inphect/assets/BO1/stats.bin"

/**
 * Big endian like the PPU writes it. Every version since STATS_FILE_VERSION_MIN keeps
 * loading: a new version only appends fields at the end of the header (see header_size)
 * or data after the stats, and never changes what an earlier field means. Fields an
 * older file doesn't have read as zero.
 */
typedef struct StatsFileHeader {
    char magic[4];  ///< "SLST"
    uint32_t version;
    uint32_t statsSize;  ///< T5_StatsSize
    uint32_t flags;      ///< STATS_FILE_*
    uint32_t crc;        ///< CRC-32 of the header with crc 0, then the stats
    StatsFileProfile profile;
    /** Since version 3. Only saved for the Stats Viewer, loading doesn't use it. */
    char gamertag[STATS_FILE_GAMERTAG_MAX];
} StatsFileHeader;

/** Size of the header as a file of this version holds it. */
static size_t header_size(uint32_t version) {
    if (version == 2) {
        return offsetof(StatsFileHeader, gamertag);
    }
    return sizeof(StatsFileHeader);
}

static const char statsFileMagic[4] = {'S', 'L', 'S', 'T'};

typedef struct StatsFile {
    StatsFileHeader header;
    uint8_t stats[T5_StatsSize];
} StatsFile;

/**
 * Too large for the menu thread's stack. Only the menu thread saves and loads, the main
 * thread reads it in stats_file_apply_loaded while a load waits to be applied.
 */
static StatsFile file;
// The part of file.stats the last load filled, copied by stats_file_apply_loaded.
static size_t loadedStart;
static size_t loadedEnd;

typedef struct DdlField {
    int bit;  ///< from the DDL start, like the T5_Stats_*Bit offsets
    int bits;
} DdlField;

/**
 * Account, console and moderation fields: loading stats saved on another account or
 * console must not take over its XUID, addresses, tokens, bans, cheater flag or version
 * stamps.
 */
static const DdlField protectedFields[] = {
    {T5_Stats_ConnectionIdBit, 64},
    {T5_Stats_ConsoleInfoBit, T5_Stats_ConsoleInfoBits},
    {T5_Stats_LastConsoleSaveBit, 4},
    {T5_Stats_FriendsListFingerprintBit, 64},
    {T5_Stats_PlayerXuidBit, 64},
    {T5_Stats_StatResetNotificationBit, 64},
    {T5_Stats_ResetWarningDisplayedBit, 1},
    {T5_Stats_UploadBandwidthBit, 32},
    {T5_Stats_WebTokenBit, 128},
    {T5_Stats_IAmACheaterBit, 1},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_BadHostCount), T5_Stats_PlayerStatBits},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_GametypeBan), T5_Stats_PlayerStatBits},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_MonthlyTimestamp), T5_Stats_PlayerStatBits},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_SessionBans), T5_Stats_PlayerStatBits},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_StatsVersion), T5_Stats_PlayerStatBits},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_StatsBackupVersion), T5_Stats_PlayerStatBits},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_TimeWhenNextHost), T5_Stats_PlayerStatBits},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_Version), T5_Stats_PlayerStatBits},
    {T5_Stats_PlayerStatBit(T5_PlayerStat_WeeklyTimestamp), T5_Stats_PlayerStatBits},
};

static uint8_t* stats_buffer() { return (uint8_t*)T5_Stats_Base; }

void stats_file_sanitize_name(const char* text, char* out) {
    int length = 0;
    for (; *text && length < STATS_FILE_NAME_MAX; text++) {
        char c = *text;
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
        bool allowed =
            (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        out[length++] = allowed ? c : '_';
    }
    out[length] = 0;
}

/**
 * Names come from the keyboard or the folder listing, so anything sanitize_name would
 * change is rejected instead of opening a path outside the folder.
 */
static bool valid_name(const char* name) {
    char sanitized[STATS_FILE_NAME_MAX + 1];
    stats_file_sanitize_name(name, sanitized);
    return *name && strcmp(name, sanitized) == 0;
}

static void file_path(const char* name, char* out) {
    sprintf(out, STATS_DIR "/%s" STATS_FILE_EXTENSION, name);
}

/** Returns whether name can be loaded and sets its path. */
static bool load_path(const char* name, char* out) {
    if (strcmp(name, STATS_FILE_INPHECT_NAME) == 0) {
        strcpy(out, INPHECT_STATS_PATH);
        return true;
    }
    if (!valid_name(name)) {
        return false;
    }
    file_path(name, out);
    return true;
}

static void temp_file_path(const char* name, char* out) {
    sprintf(out, STATS_DIR "/%s" STATS_FILE_TEMP_EXTENSION, name);
}

static int make_dir(const char* path) {
    CellFsErrno err = cellFsMkdir(path, CELL_FS_DEFAULT_CREATE_MODE_1);
    return err == CELL_FS_SUCCEEDED || err == CELL_FS_EEXIST ? 0 : err;
}

static int write_all(int fd, const void* data, uint64_t size) {
    const uint8_t* bytes = data;
    while (size > 0) {
        uint64_t written;
        CellFsErrno err = cellFsWrite(fd, bytes, size, &written);
        if (err != CELL_FS_SUCCEEDED) {
            return err;
        }
        if (!written) {
            return CELL_FS_EIO;
        }
        bytes += written;
        size -= written;
    }
    return 0;
}

static int read_all(int fd, void* data, uint64_t size) {
    uint8_t* bytes = data;
    while (size > 0) {
        uint64_t read;
        CellFsErrno err = cellFsRead(fd, bytes, size, &read);
        if (err != CELL_FS_SUCCEEDED) {
            return err;
        }
        if (!read) {
            return STATS_FILE_ERROR_FORMAT;  // shorter than a stats file
        }
        bytes += read;
        size -= read;
    }
    return 0;
}

/**
 * Standard CRC-32 (zlib), chainable: pass the previous result to continue over more data.
 */
static uint32_t crc32_update(uint32_t crc, const uint8_t* data, size_t size) {
    crc = ~crc;
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
        }
    }
    return ~crc;
}

/**
 * The header part of the file CRC, over the header size of its version; continue it over
 * the stats with crc32_update.
 */
static uint32_t header_crc(const StatsFileHeader* header) {
    StatsFileHeader copy = *header;
    copy.crc = 0;
    return crc32_update(0, (const uint8_t*)&copy, header_size(header->version));
}

static void copy_bits(uint8_t* to, const uint8_t* from, int bit, int count) {
    // ddl_read_bits returns an int, so in chunks that stay clear of the sign bit.
    while (count > 0) {
        int chunk = count < 16 ? count : 16;
        ddl_write_bits(to, bit, chunk, ddl_read_bits(from, bit, chunk));
        bit += chunk;
        count -= chunk;
    }
}

static void clear_bits(uint8_t* buffer, int bit, int count) {
    // ddl_write_bits shifts an int by up to count - 1, so in chunks like copy_bits.
    while (count > 0) {
        int chunk = count < 16 ? count : 16;
        ddl_write_bits(buffer, bit, chunk, 0);
        bit += chunk;
        count -= chunk;
    }
}

/** Moves a complete temporary file to the save's path, replacing an existing save. */
static CellFsErrno replace_file(const char* tempPath, const char* path) {
    CellFsErrno err = cellFsRename(tempPath, path);
    if (err != CELL_FS_EEXIST) {
        return err;
    }
    // cellFsRename doesn't replace an existing file. Between unlink and rename only the
    // complete temporary file exists.
    err = cellFsUnlink(path);
    if (err != CELL_FS_SUCCEEDED) {
        return err;
    }
    return cellFsRename(tempPath, path);
}

/** Strings from another console's file can be unterminated. */
static void terminate_profile(StatsFileProfile* profile) {
    profile->clanName[sizeof(profile->clanName) - 1] = 0;
    for (int i = 0; i < STATS_FILE_CLASS_COUNT; i++) {
        profile->classNames[i][STATS_FILE_CLASS_NAME_MAX - 1] = 0;
    }
}

int stats_file_save(const char* name, const StatsFileProfile* profile,
                    const char* gamertag, uint32_t flags) {
    if (!valid_name(name)) {
        return STATS_FILE_ERROR_INVALID_NAME;
    }
    int err;
    if ((err = make_dir(SCRIPTS_PATH)) || (err = make_dir(STATS_DIR))) {
        printf(T5ERROR "Save Stats: cannot create '%s' (0x%08X).", STATS_DIR, err);
        return err;
    }

    // A snapshot first, so the file holds one state even if the game writes the stats
    // meanwhile.
    memset(&file.header, 0, sizeof(file.header));
    memcpy(file.header.magic, statsFileMagic, sizeof(file.header.magic));
    file.header.version = STATS_FILE_VERSION;
    file.header.statsSize = T5_StatsSize;
    file.header.flags = flags;
    file.header.profile = *profile;
    terminate_profile(&file.header.profile);
    snprintf(file.header.gamertag, sizeof(file.header.gamertag), "%s", gamertag);
    memcpy(file.stats, stats_buffer(), sizeof(file.stats));
    // Files get shared and load restores these fields from the live stats anyway, so the
    // saver's XUID, console info and tokens never end up in a file.
    for (int i = 0; i < sizeof(protectedFields) / sizeof(*protectedFields); i++) {
        clear_bits(file.stats, T5_Stats_DdlBit + protectedFields[i].bit,
                   protectedFields[i].bits);
    }
    // Another player's account ID. Not in protectedFields: a load would then pair the
    // file's nemesis name with the XUID from the live stats.
    clear_bits(file.stats, T5_Stats_DdlBit + T5_Stats_NemesisXuidBit, 64);
    file.header.crc =
        crc32_update(header_crc(&file.header), file.stats, sizeof(file.stats));

    // Written to a temporary file first, so a failed write (HDD full, power loss) leaves
    // an existing save with this name intact.
    char tempPath[CELL_FS_MAX_FS_PATH_LENGTH];
    temp_file_path(name, tempPath);
    int fd;
    err = cellFsOpen(tempPath, CELL_FS_O_WRONLY | CELL_FS_O_CREAT | CELL_FS_O_TRUNC, &fd,
                     NULL, 0);
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Save Stats: cannot open '%s' (0x%08X).", tempPath, err);
        return err;
    }
    err = write_all(fd, &file, sizeof(file));
    if (!err) {
        // On disk before the rename, so the renamed file is never a partial one.
        err = cellFsFsync(fd);
    }
    cellFsClose(fd);
    if (err) {
        printf(T5ERROR "Save Stats: cannot write '%s' (0x%08X).", tempPath, err);
        cellFsUnlink(tempPath);
        return err;
    }

    char path[CELL_FS_MAX_FS_PATH_LENGTH];
    file_path(name, path);
    err = replace_file(tempPath, path);
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Save Stats: cannot replace '%s' (0x%08X).", path, err);
        return err;
    }
    printf(T5INFO "Save Stats: saved '%s'.", path);
    return 0;
}

static bool valid_header(const StatsFileHeader* header) {
    return memcmp(header->magic, statsFileMagic, sizeof(header->magic)) == 0 &&
           header->version >= STATS_FILE_VERSION_MIN &&
           header->version <= STATS_FILE_VERSION && header->statsSize == T5_StatsSize;
}

/**
 * Reads the header of any supported version; the fields its version lacks stay zero.
 *
 * @return 0, STATS_FILE_ERROR_FORMAT or the file system error
 */
static int read_header(int fd, StatsFileHeader* header) {
    memset(header, 0, sizeof(*header));
    size_t firstSize = header_size(STATS_FILE_VERSION_MIN);
    int err = read_all(fd, header, firstSize);
    if (err) {
        return err;
    }
    if (!valid_header(header)) {
        return STATS_FILE_ERROR_FORMAT;
    }
    return read_all(fd, (uint8_t*)header + firstSize,
                    header_size(header->version) - firstSize);
}

static int read_silinium_file(int fd) {
    int err = read_header(fd, &file.header);
    if (err) {
        return err;
    }
    err = read_all(fd, file.stats, sizeof(file.stats));
    if (err) {
        return err;
    }
    uint32_t crc = crc32_update(header_crc(&file.header), file.stats, sizeof(file.stats));
    return crc == file.header.crc ? 0 : STATS_FILE_ERROR_FORMAT;
}

/** An Inphect file has no header or checksum, only its size tells it apart. */
static int read_stats_file(int fd, uint64_t size, StatsFileProfile* profile,
                           uint32_t* flags) {
    if (size == INPHECT_STATS_SIZE) {
        int err = read_all(fd, file.stats + INPHECT_STATS_OFFSET, INPHECT_STATS_SIZE);
        if (err) {
            return err;
        }
        memset(profile, 0, sizeof(*profile));
        *flags = STATS_FILE_NO_PROFILE;
        loadedStart = INPHECT_STATS_OFFSET;
        loadedEnd = INPHECT_STATS_OFFSET + INPHECT_STATS_SIZE;
        return 0;
    }
    int err = read_silinium_file(fd);
    if (err) {
        return err;
    }
    *profile = file.header.profile;
    terminate_profile(profile);
    *flags = file.header.flags;
    loadedStart = T5_StatsHeaderSize;
    loadedEnd = T5_StatsSize;
    return 0;
}

int stats_file_load(const char* name, StatsFileProfile* profile, uint32_t* flags) {
    char path[CELL_FS_MAX_FS_PATH_LENGTH];
    if (!load_path(name, path)) {
        return STATS_FILE_ERROR_INVALID_NAME;
    }
    CellFsStat status;
    int err = cellFsStat(path, &status);
    int fd;
    if (!err) {
        err = cellFsOpen(path, CELL_FS_O_RDONLY, &fd, NULL, 0);
    }
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Load Stats: cannot open '%s' (0x%08X).", path, err);
        return err;
    }
    err = read_stats_file(fd, status.st_size, profile, flags);
    cellFsClose(fd);
    if (err == STATS_FILE_ERROR_FORMAT) {
        printf(T5ERROR "Load Stats: '%s' is not a valid stats file.", path);
        return err;
    }
    if (err) {
        printf(T5ERROR "Load Stats: cannot read '%s' (0x%08X).", path, err);
        return err;
    }
    printf(T5INFO "Load Stats: loaded '%s'.", path);
    return 0;
}

void stats_file_apply_loaded() {
    // Only the loaded part is taken over: the DDL data, or the range of an Inphect file.
    // The game's header stays.
    uint8_t* stats = stats_buffer();
    // The file's own protected fields are replaced with the live ones right before the
    // copy, on the thread the game updates them on, so no value changed since the load is
    // written back and the live stats change in a single copy.
    for (int i = 0; i < sizeof(protectedFields) / sizeof(*protectedFields); i++) {
        copy_bits(file.stats, stats, T5_Stats_DdlBit + protectedFields[i].bit,
                  protectedFields[i].bits);
    }
    memcpy(stats + loadedStart, file.stats + loadedStart, loadedEnd - loadedStart);
    stats[T5_StatsDirtyOffset] |= T5_StatsDirtyFlag;
}

int stats_file_delete(const char* name) {
    if (strcmp(name, STATS_FILE_INPHECT_NAME) == 0) {
        return STATS_FILE_ERROR_FOREIGN;
    }
    if (!valid_name(name)) {
        return STATS_FILE_ERROR_INVALID_NAME;
    }
    char path[CELL_FS_MAX_FS_PATH_LENGTH];
    file_path(name, path);
    CellFsErrno err = cellFsUnlink(path);
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Delete Stats: cannot delete '%s' (0x%08X).", path, err);
        return err;
    }
    printf(T5INFO "Delete Stats: deleted '%s'.", path);
    return 0;
}

/** Inserted in order, so the list doesn't depend on the order the HDD returns. */
static int insert_name(char (*names)[STATS_FILE_NAME_MAX + 1], int count, int max,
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

/**
 * Cuts the extension off a regular file's name. Files copied over FTP with other names
 * can't be loaded.
 *
 * @return whether it is a stats name with that extension
 */
static bool strip_extension(CellFsDirent* entry, const char* extension) {
    size_t length = strlen(entry->d_name);
    size_t extensionLength = strlen(extension);
    if (entry->d_type != CELL_FS_TYPE_REGULAR || length <= extensionLength ||
        length - extensionLength > STATS_FILE_NAME_MAX ||
        strcmp(entry->d_name + length - extensionLength, extension) != 0) {
        return false;
    }
    entry->d_name[length - extensionLength] = 0;
    return valid_name(entry->d_name);
}

/**
 * Streams the stats through a stack buffer instead of the shared file buffer, which may
 * still hold a load waiting for stats_file_apply_loaded.
 *
 * @return 0 if the file is intact, STATS_FILE_ERROR_FORMAT if it is not a complete stats
 *         file of size fileSize, otherwise the file system error
 */
static int check_file(const char* path, uint64_t fileSize) {
    int fd;
    int err = cellFsOpen(path, CELL_FS_O_RDONLY, &fd, NULL, 0);
    if (err != CELL_FS_SUCCEEDED) {
        return err;
    }
    StatsFileHeader header;
    err = read_header(fd, &header);
    // A temporary file left by an older module version holds that version's header.
    if (!err && fileSize != header_size(header.version) + sizeof(file.stats)) {
        err = STATS_FILE_ERROR_FORMAT;
    }
    uint32_t crc = err ? 0 : header_crc(&header);
    uint8_t chunk[1024];
    for (size_t left = sizeof(file.stats); !err && left > 0;) {
        size_t size = left < sizeof(chunk) ? left : sizeof(chunk);
        err = read_all(fd, chunk, size);
        crc = crc32_update(crc, chunk, size);
        left -= size;
    }
    cellFsClose(fd);
    if (!err && crc != header.crc) {
        err = STATS_FILE_ERROR_FORMAT;
    }
    return err;
}

/**
 * Removed instead of kept, so it is logged once and doesn't take one of the
 * STATS_FILE_RECOVER_MAX slots on every listing.
 */
static void remove_temp_file(const char* tempPath, const char* reason) {
    CellFsErrno err = cellFsUnlink(tempPath);
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Stats: cannot remove '%s' (0x%08X).", tempPath, err);
        return;
    }
    printf(T5WARNING "Stats: removed leftover '%s' (%s).", tempPath, reason);
}

static void recover_temp_file(const char* name) {
    char path[CELL_FS_MAX_FS_PATH_LENGTH];
    char tempPath[CELL_FS_MAX_FS_PATH_LENGTH];
    file_path(name, path);
    temp_file_path(name, tempPath);
    CellFsStat status;
    if (cellFsStat(tempPath, &status) != CELL_FS_SUCCEEDED) {
        return;
    }
    // Power lost before the fsync in stats_file_save. The size can be on disk before all
    // of the data, so only the CRC shows the file is complete.
    int err = check_file(tempPath, status.st_size);
    if (err == STATS_FILE_ERROR_FORMAT) {
        remove_temp_file(tempPath, "incomplete");
        return;
    }
    // A read error says nothing about the file, and it may be the only copy of the save:
    // kept for the next listing.
    if (err) {
        printf(T5ERROR "Stats: cannot read '%s' (0x%08X).", tempPath, err);
        return;
    }
    // Complete, so the fsync finished: power was lost before the rename, or the rename or
    // unlink failed. Finished like stats_file_save does, replacing an older save with
    // this name, so the user gets the save they asked for. That save may never have
    // reported an error.
    err = replace_file(tempPath, path);
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5ERROR "Stats: cannot recover '%s' (0x%08X).", tempPath, err);
        return;
    }
    printf(T5INFO "Stats: recovered '%s'.", path);
}

/**
 * A save interrupted after its temporary file was complete (power lost before the rename
 * or between unlink and rename, or a failed rename) is finished on the next listing.
 */
static void recover_temp_files() {
    int fd;
    if (cellFsOpendir(STATS_DIR, &fd) != CELL_FS_SUCCEEDED) {
        return;
    }
    // Renamed only after the directory is closed, so the listing isn't changed while it
    // is read. More files are recovered on the next listing.
    char names[STATS_FILE_RECOVER_MAX][STATS_FILE_NAME_MAX + 1];
    int count = 0;
    CellFsDirent entry;
    uint64_t read;
    while (count < STATS_FILE_RECOVER_MAX &&
           cellFsReaddir(fd, &entry, &read) == CELL_FS_SUCCEEDED && read) {
        if (strip_extension(&entry, STATS_FILE_TEMP_EXTENSION)) {
            strcpy(names[count++], entry.d_name);
        }
    }
    cellFsClosedir(fd);
    for (int i = 0; i < count; i++) {
        recover_temp_file(names[i]);
    }
}

static int list_saved_files(char (*names)[STATS_FILE_NAME_MAX + 1], int max) {
    int fd;
    if (cellFsOpendir(STATS_DIR, &fd) != CELL_FS_SUCCEEDED) {
        return 0;  // nothing saved yet
    }
    int count = 0;
    CellFsDirent entry;
    uint64_t read;
    while (cellFsReaddir(fd, &entry, &read) == CELL_FS_SUCCEEDED && read) {
        if (strip_extension(&entry, STATS_FILE_EXTENSION)) {
            count = insert_name(names, count, max, entry.d_name);
        }
    }
    cellFsClosedir(fd);
    return count;
}

int stats_file_list(char (*names)[STATS_FILE_NAME_MAX + 1], int max) {
    recover_temp_files();
    int count = list_saved_files(names, max);
    CellFsStat status;
    if (cellFsStat(INPHECT_STATS_PATH, &status) == CELL_FS_SUCCEEDED &&
        status.st_size == INPHECT_STATS_SIZE) {
        count = insert_name(names, count, max, STATS_FILE_INPHECT_NAME);
    }
    return count;
}

const char* stats_file_error_text(int error) {
    switch (error) {
        case 0:
            return "";
        case STATS_FILE_ERROR_INVALID_NAME:
            return "invalid name";
        case STATS_FILE_ERROR_FORMAT:
            return "not a stats file";
        case STATS_FILE_ERROR_FOREIGN:
            return "Inphect's file, not deleted";
        case CELL_FS_ENOENT:
            return "file not found";
        case CELL_FS_ENOSPC:
            return "HDD full";
        default:
            return "file error";
    }
}
