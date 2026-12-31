#include "contracts_dump.h"

#ifdef SILINIUM_DEBUG

#include <cell/cell_fs.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "defines.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"
#include "t5.h"
#include "utils.h"

#define CONTRACTS_NAME "contracts.info"
#define CONTRACTS_DUMP_PATH SCRIPTS_PATH "/" CONTRACTS_NAME
#define CONTRACTS_TEMP_PATH CONTRACTS_DUMP_PATH ".tmp"

#define ONLINE_WAD_DONE (*(volatile uint8_t*)T5_OnlineWadDone)
#define ONLINE_WAD_MAGIC (*(const uint32_t*)T5_OnlineWad)
#define ONLINE_WAD_COUNT (*(const uint32_t*)(T5_OnlineWad + T5_OnlineWadCountOffset))
#define ONLINE_WAD_COUNT_MAX \
    ((T5_OnlineWadSize - T5_OnlineWadEntriesOffset) / T5_OnlineWadEntrySize)
#define ONLINE_WAD_ENTRY(i) \
    (T5_OnlineWad + T5_OnlineWadEntriesOffset + (i) * T5_OnlineWadEntrySize)
#define ONLINE_WAD_ENTRY_NAME(entry) ((const char*)(entry))
#define ONLINE_WAD_ENTRY_SIZE(entry) \
    (*(const uint32_t*)((entry) + T5_OnlineWadEntryDataSizeOffset))
#define ONLINE_WAD_ENTRY_OFFSET(entry) \
    (*(const uint32_t*)((entry) + T5_OnlineWadEntryDataOffset))

#define ZLIB_VERSION "1.2.3"
#define ZLIB_WINDOW_BITS 15
#define Z_OK 0
#define Z_STREAM_END 1

/**
 * The game's z_stream: 32-bit pointers, and without adler and reserved at the end.
 * Inferred, not tried on a console: the names and types are zlib 1.2.3's, their order
 * matches how inflateInit2_, inflate and their caller 0x6BCCF0 access the fields.
 */
typedef struct ZStream {
    const uint8_t* nextIn;
    uint32_t availIn;
    uint32_t totalIn;
    uint8_t* nextOut;
    uint32_t availOut;
    uint32_t totalOut;
    const char* msg;
    void* state;
    void* zalloc;  ///< NULL: the game's default
    void* zfree;
    void* opaque;
    int dataType;
} ZStream;

/** inflateInit2_ only accepts this size; it doesn't prove the field order. */
typedef char ZStreamSizeCheck[sizeof(ZStream) == 0x30 ? 1 : -1];

t5nd(int, inflateInit2_,
     (ZStream * stream, int windowBits, const char* version, int streamSize));
t5nd(int, inflate, (ZStream * stream, int flush));
t5nd(int, inflateEnd, (ZStream * stream));

static volatile bool dumpPending;

void contracts_dump_init() {
    t5nmi(inflateInit2_);
    t5nmi(inflate);
    t5nmi(inflateEnd);
}

void contracts_dump_start() { dumpPending = true; }

/** Points the stream's input at the compressed file. False if the WAD doesn't have it. */
static bool find_contracts(ZStream* stream) {
    for (uint32_t i = 0; i < ONLINE_WAD_COUNT && i < ONLINE_WAD_COUNT_MAX; i++) {
        uint32_t entry = ONLINE_WAD_ENTRY(i);
        if (memcmp(ONLINE_WAD_ENTRY_NAME(entry), CONTRACTS_NAME,
                   sizeof(CONTRACTS_NAME)) != 0) {
            continue;
        }
        uint32_t size = ONLINE_WAD_ENTRY_SIZE(entry);
        uint32_t offset = ONLINE_WAD_ENTRY_OFFSET(entry);
        if (offset > T5_OnlineWadSize || size > T5_OnlineWadSize - offset) {
            return false;
        }
        stream->nextIn = (const uint8_t*)(T5_OnlineWad + offset);
        stream->availIn = size;
        return true;
    }
    return false;
}

/** In small steps to the file, the inflated text doesn't need a buffer of its own. */
static bool inflate_to_file(ZStream* stream, int fd) {
    uint8_t chunk[1024];
    int result = Z_OK;
    while (result == Z_OK && stream->totalOut < T5_OnlineWadEntryInflatedMax) {
        stream->nextOut = chunk;
        stream->availOut = sizeof(chunk);
        result = inflate(stream, 0);
        if (result != Z_OK && result != Z_STREAM_END) {
            printf(T5WARNING "Contracts: inflate failed (%i).", result);
            return false;
        }
        int err = write_all(fd, chunk, sizeof(chunk) - stream->availOut);
        if (err) {
            printf(T5WARNING "Contracts: writing '%s' failed (0x%08X).",
                   CONTRACTS_TEMP_PATH, err);
            return false;
        }
    }
    if (result != Z_STREAM_END) {
        printf(T5WARNING "Contracts: the file is larger than the game's limit (0x%X).",
               T5_OnlineWadEntryInflatedMax);
        return false;
    }
    return true;
}

/**
 * Goes to a temporary file first, so a failed dump leaves an earlier contracts.info
 * intact. Not a temporary file that a failed replace_file left behind: the next dump
 * overwrites it.
 */
static bool write_dump(ZStream* stream) {
    int fd;
    CellFsErrno err =
        cellFsOpen(CONTRACTS_TEMP_PATH,
                   CELL_FS_O_WRONLY | CELL_FS_O_CREAT | CELL_FS_O_TRUNC, &fd, NULL, 0);
    if (err != CELL_FS_SUCCEEDED) {
        printf(T5WARNING "Contracts: cannot open '%s' (0x%08X).", CONTRACTS_TEMP_PATH,
               err);
        return false;
    }
    bool complete = inflate_to_file(stream, fd);
    if (complete) {
        // On disk before the rename, so the renamed file is never a partial one.
        err = cellFsFsync(fd);
        if (err != CELL_FS_SUCCEEDED) {
            printf(T5WARNING "Contracts: syncing '%s' failed (0x%08X).",
                   CONTRACTS_TEMP_PATH, err);
            complete = false;
        }
    }
    cellFsClose(fd);
    if (!complete) {
        cellFsUnlink(CONTRACTS_TEMP_PATH);
        return false;
    }
    err = replace_file(CONTRACTS_TEMP_PATH, CONTRACTS_DUMP_PATH);
    if (err != CELL_FS_SUCCEEDED) {
        // Kept: the earlier dump may be unlinked already.
        printf(T5WARNING "Contracts: cannot replace '%s' (0x%08X), the dump is in '%s'.",
               CONTRACTS_DUMP_PATH, err, CONTRACTS_TEMP_PATH);
        return false;
    }
    return true;
}

static bool dump_contracts() {
    ZStream stream;
    memset(&stream, 0, sizeof(stream));
    if (!find_contracts(&stream)) {
        printf(T5WARNING "Contracts: no valid '%s' in the online WAD.", CONTRACTS_NAME);
        return false;
    }
    int result = inflateInit2_(&stream, ZLIB_WINDOW_BITS, ZLIB_VERSION, sizeof(stream));
    if (result != Z_OK) {
        printf(T5WARNING "Contracts: inflateInit2 failed (%i).", result);
        return false;
    }
    bool complete = write_dump(&stream);
    inflateEnd(&stream);
    if (complete) {
        printf(T5INFO "Contracts: wrote %u bytes to '%s'.", stream.totalOut,
               CONTRACTS_DUMP_PATH);
    }
    return complete;
}

void contracts_dump_run() {
    if (!dumpPending) {
        return;
    }
    dumpPending = false;
    if (!ONLINE_WAD_DONE) {
        host_menu_ui_show_status("Contracts are not downloaded yet");
        return;
    }
    // The done flag is also set after a bad download, and nothing proves that the game
    // leaves the buffer alone afterwards.
    uint32_t magic = ONLINE_WAD_MAGIC;
    if (magic != T5_OnlineWadMagic) {
        printf(T5WARNING "Contracts: the online WAD's magic is 0x%08X.", magic);
        host_menu_ui_show_status("Online WAD is invalid or overwritten");
        return;
    }
    host_menu_ui_show_status(dump_contracts() ? "Contracts dumped"
                                              : "Contracts could not be dumped");
}

#endif
