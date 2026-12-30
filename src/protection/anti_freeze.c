#include "anti_freeze.h"

#include <cell/atomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/synchronization.h>
#include <sys/sys_time.h>

#include "client_command.h"
#include "cshook.h"
#include "host_menu/host_menu.h"
#include "t5.h"
#include "utils.h"

/**
 * @file anti_freeze.c
 * @brief What the "Freeze PS3" options of RTM tools send, and why it freezes.
 *
 * - "C <n>" (server command): CG_ServerCommand (0x164BB8) passes strtol(argv1) to
 *   BG_GetWeaponDef (0xC0A98), which indexes the weapon table without a bounds check. A
 *   host sends "C 2026" or "C 44444444444" with SV_GameSendServerCommand.
 * - "a <n>" (server command, selects a weapon): the same lookup through 0x198330, a
 *   client crashed on index -1.
 * - "j <id> <drawType> ..." (server command, seen from a host): 0x28BCA8 indexes the
 *   dynamic entity lists with both numbers without a check and writes to the entry. The
 *   position and direction after them reach the physics unchecked too.
 * - "d <index> <value>" (server command): the configstring index is only checked with a
 *   Com_Error above 0xAC1. A long one comes in pieces, "x" starts it, "y" goes on and "z"
 *   ends and runs it (0x1A6F00), too much text is a Com_Error as well.
 * - "N <changes>" (server command): 0x6A1E20 writes to the stats buffer at a position
 *   from the command without a check, and overflows its stack with a bad length digit.
 *   Like the ones below for zombies, found by going through the code, no known attack.
 * - r_stereo3DMode 1: a host can set any dvar of a client, with "v <name> <value> ..."
 *   (server command, setclientdvar), the dvar configstrings and the systeminfo of the
 *   gamestate. This one draws the second eye 750 lines further down (0x7906A0,
 *   0x790934), but the buffers are laid out for it only when the renderer starts
 *   (0x739188). A client's RSX stopped with a color address violation at that offset, the
 *   console hung without a PPU exception. That the host set the dvar is inferred. All
 *   ways end in Dvar_SetVariant, which refuses a mode that doesn't fit the layout. The
 *   source argument is 0 for the game's menus and for most of a host's ways, it can't
 *   tell them apart. The game's own option, r_stereo3DOn, restarts the game when it
 *   changes (inferred from the code), so it is refused while connected to a server, in
 *   zombies only to someone else's.
 * - Text icons: "^", 0x01 or 0x02, width, height and a 4 byte Material pointer. The game
 *   builds them itself with a pointer of its own memory, the renderer (0x798490) uses the
 *   pointer as is. Sent from another console (chat, player name), the bytes after
 *   `"^\x01"` become a pointer to garbage, e.g. `"^\x01xx\x12gfx_snow_sheet;"` ->
 *   0x12676678. Every console that draws the text freezes. A name set through userinfo is
 *   stored by the host and sent on to every client. In the lobby, the host sends every
 *   party member's name and clan tag on in the partystate message.
 * - "relay <n>" (out-of-band packet, any party member can send it to any console):
 *   0x1CB160 uses strtol(argv1) as party member index without a bound, e.g. -1234567.
 * - Packet fragments (any player in the match to the host, the host to every client):
 *   Netchan_Process (0x3C7C18) copies a fragment with the length from the packet, a
 *   signed short, without a check. A negative length copies ~4 GB and crashes the console
 *   (seen on a host: length about -9, the server thread faulted in memcpy). An index of
 *   128..255 sets bits past the 128-bit received mask, and the reassembly writes 4 bytes
 *   more than it checks against the message size.
 * - String dvars (no known attack): a host froze while a client spammed chat with text
 *   icons (Anti-Freeze had dropped them, so they are not the cause), in a menu
 *   expression (dvarInt, inferred) at va("%s") in 0x4C45D0 (Dvar_ValueToString, likely
 *   per bo1-re): a string dvar's value pointed to unmapped memory. Which dvar and how it
 *   got there is unknown. Such a value is read as "" and logged with the dvar's name.
 *   Code that reads the value directly isn't covered.
 *
 * Zombies has the same code and gaps (static, addresses in offsets.h), with these
 * differences in the server commands:
 * - Text can have its length in front ("d") or be a piece of such a text ("x", "y",
 *   "z"), so icons are masked instead of cut out.
 * - More of them use a number unchecked: "3" (clears configstrings), "?" (clears a
 *   clientinfo, 0x12D7C8), "=" (entity, 0x12C44C) and "7" (leaderboard and its values,
 *   0x601630). "^" (client, 0x53A348) ends the match with a Com_Error.
 *
 * All other server commands of both games check their numbers, use none as an index or
 * only look them up in a list. What a valid configstring can hold wasn't looked at.
 *
 * A real icon's pointer holds a NUL: materials are in the type 6 asset pool at 0xDD8C68
 * (eboot BSS, from the pool table 0xB320F4; its size is unverified), so the first byte is
 * 0. The kill feed (0x1B0CD8) stores the pointer as is and the message window copies the
 * icon bytewise (0x1AEFD4), R_AddCmdDrawConsoleText copies charCount bytes. Console text
 * is filtered by length, a NUL only ends it outside of an icon.
 *
 * The draw loop takes only 0x01 and 0x02 as icon types ((byte - 1) & 0xFF <= 1 at
 * 0x799014). It is only reached through the draw-text render command (id 16, handler
 * 0x79ab78), built by AddBaseDrawTextCmd and R_AddCmdDrawConsoleText, both hooked. The
 * other icon parsers (text width 0x734cec, message window copy 0x1aefcc) don't read the
 * pointer.
 */

#define AF_ICON_SIZE 8  ///< '^', type, width, height, Material*
#define AF_MAX_TEXT 1024
/** Distinct icon materials on screen at once (button hints, HUD icons in text). */
#define AF_KNOWN_MATERIAL_CACHE 128
/** Small, bad texts are cached as a whole in badTexts. */
#define AF_BAD_MATERIAL_CACHE 16
/** Smallest PS3 page size, a name read is split there. */
#define AF_PAGE_SIZE 0x1000
/** Every icon takes 8 bytes, only the last one can be cut off by the end of the text. */
#define AF_MAX_ICONS (AF_MAX_TEXT / AF_ICON_SIZE + 1)
/** More than the bad texts on screen at once (chat feed, scoreboard names). */
#define AF_BAD_TEXT_CACHE 32

/**
 * Materials that passed af_material_ok. Icons are drawn every frame (button hints), so
 * most checks are a cache hit. All caches are cleared when zones load or unload and are
 * only used under cacheMutex.
 */
static uint32_t knownMaterials[AF_KNOWN_MATERIAL_CACHE];
static int knownMaterialsNext = 0;

/**
 * Materials that failed af_material_ok. A bad text stays on screen for seconds (chat
 * feed, scoreboard) and is drawn every frame.
 */
static uint32_t badMaterials[AF_BAD_MATERIAL_CACHE];
static int badMaterialsNext = 0;

/**
 * Bad texts with the verdict of each of their icons. A few texts can carry more distinct
 * bad pointers than badMaterials holds, each draw would evict what the next icon needs
 * and check every icon again, every frame. Also makes the log count texts, not draws.
 *
 * Only the hash is kept, the texts would take 32 KB. A built collision can't let a bad
 * icon through, af_sanitize_text also checks the icons a cached text keeps. It can hide a
 * valid one, and the bad icons of the colliding text are neither recorded here nor
 * logged: only badMaterials caches them, so each draw may check them again.
 */
typedef struct {
    uint64_t hash;
    int length;                           ///< 0 if unused
    uint8_t bad[(AF_MAX_ICONS + 7) / 8];  ///< Bit per icon, in the order they are met.
} BadText;
static BadText badTexts[AF_BAD_TEXT_CACHE];
static int badTextsNext = 0;

static uint32_t droppedCount = 0;

// The loading screen is drawn while DB_LoadXAssets runs, likely from another thread (the
// remote screen update, unverified). Draws during a load don't use the caches: a pointer
// cached then could be trusted after its zone was freed.
static sys_lwmutex_t cacheMutex;
static int loadingDepth = 0;    // DB_LoadXAssets calls running, under cacheMutex
static uint32_t loadCount = 0;  // DB_LoadXAssets calls started, under cacheMutex

// A miss can be a race with the DB thread, which still links entries after a sync == 0
// load returned. The filter only turns off after this many misses, each at least
// AF_LOOKUP_RETRY_US apart (more than a frame).
#define AF_LOOKUP_MAX_MISSES 3
#define AF_LOOKUP_RETRY_US 100000

/** Result of af_lookup_works, reset on every load, under cacheMutex. */
typedef enum { AF_LOOKUP_UNTESTED, AF_LOOKUP_WORKS, AF_LOOKUP_BROKEN } LookupState;
static LookupState lookupState = AF_LOOKUP_UNTESTED;
static int lookupMisses = 0;
static system_time_t lookupLastMiss = 0;

/**
 * Counts a drop, the new count if it should be logged, else 0. A tool can send thousands,
 * so only the first 8 and then every 256th are logged. Called from the server and the
 * main thread, the count is taken once so both see their own value.
 */
static uint32_t af_log_due(uint32_t* counter) {
    uint32_t count = cellAtomicIncr32(counter) + 1;  // returns the old value
    return count <= 8 || (count & 0xFF) == 0 ? count : 0;
}

static void af_report(const char* what) {
    uint32_t count = af_log_due(&droppedCount);
    if (count) {
        printf(T5WARNING "Anti-Freeze: dropped %s (%u so far).", what, count);
    }
}

static bool af_is_icon(const char* p) { return p[0] == '^' && (p[1] == 1 || p[1] == 2); }

static bool af_has_icon(const char* s) {
    for (; *s; s++) {
        if (af_is_icon(s)) {
            return true;
        }
    }
    return false;
}

/**
 * Chains are short. The index is read while the DB thread may relink a chain: the pool
 * bound stops a garbage index, this bound a cycle.
 */
#define AF_MAX_HASH_CHAIN 256

#define XASSET_ENTRY(index) \
    (t5o(XAssetEntryPool) + (uint32_t)(index) * T5_XAssetEntrySize)
#define XASSET_ENTRY_TYPE(entry) (*(const uint32_t*)((entry) + T5_XAssetEntryTypeOffset))
#define XASSET_ENTRY_HEADER(entry) \
    (*(const uint32_t*)((entry) + T5_XAssetEntryHeaderOffset))
#define XASSET_ENTRY_NEXT_HASH(entry) \
    (*(const uint16_t*)((entry) + T5_XAssetEntryNextHashOffset))

/** The hash DB_FindXAssetHeader starts its lookup with. */
static uint32_t af_asset_hash(uint32_t type, const char* name) {
    uint32_t hash = type;
    for (; *name; name++) {
        uint32_t c = (unsigned char)*name;
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        } else if (c == '\\') {
            c = '/';
        }
        hash = c + (hash << 6) + (hash << 16) - hash;
    }
    return hash;
}

/**
 * Position in the chain of the bucket of name of the material entry that holds this
 * pointer, -1 if there is none. Read-only, unlike Material_RegisterHandle, whose miss
 * waits for zone loads and takes an entry from the pool. Without the game's lock: a race
 * with the DB thread can only miss a material.
 */
static int af_material_chain_position(const char* name, uint32_t material) {
    const uint16_t* hashTable = (const uint16_t*)t5o(XAssetHashTable);
    uint16_t index =
        hashTable[af_asset_hash(T5_AssetTypeMaterial, name) % t5o(XAssetHashTableSize)];
    for (int i = 0; index && index < t5o(XAssetEntryPoolSize) && i < AF_MAX_HASH_CHAIN;
         i++) {
        uint32_t entry = XASSET_ENTRY(index);
        if (XASSET_ENTRY_TYPE(entry) == T5_AssetTypeMaterial &&
            XASSET_ENTRY_HEADER(entry) == material) {
            return i;
        }
        index = XASSET_ENTRY_NEXT_HASH(entry);
    }
    return -1;
}

static bool af_material_registered(const char* name, uint32_t material) {
    return af_material_chain_position(name, material) >= 0;
}

/**
 * Materials the lookup test lists, only ones registered before it can run: "white" by
 * UI_Init, "ui_arrow_right" by the host menu on every frame. A miss in
 * Material_RegisterHandle would wait for the zone load that is still running.
 */
static const char* const AF_LOOKUP_PROBES[] = {"white", "ui_arrow_right"};

/**
 * Whether every probe is found. followedChain: one was found past the head of its bucket,
 * which also proves nextHash.
 */
static bool af_lookup_test(bool* followedChain) {
    *followedChain = false;
    for (size_t i = 0; i < sizeof(AF_LOOKUP_PROBES) / sizeof(*AF_LOOKUP_PROBES); i++) {
        uint32_t material = (uint32_t)Material_RegisterHandle(AF_LOOKUP_PROBES[i], 0);
        int position =
            material ? af_material_chain_position(AF_LOOKUP_PROBES[i], material) : -1;
        if (position < 0) {
            return false;
        }
        if (position > 0) {
            *followedChain = true;
        }
    }
    return true;
}

/**
 * The hash table layout is inferred (offsets.h). Were the lookup wrong, every real icon
 * would miss and every button prompt be stripped, so the filter turns itself off then.
 * The probes prove the hash, the table size and the type and header fields; nextHash only
 * if one is not the head of its bucket. Tested again after every load, on a draw outside
 * of one. Off after AF_LOOKUP_MAX_MISSES misses, until then the filter runs.
 * Called and returns under cacheMutex, the test drops it in between.
 */
static bool af_lookup_works() {
    if (lookupState != AF_LOOKUP_UNTESTED) {
        return lookupState == AF_LOOKUP_WORKS;
    }
    bool waiting = lookupMisses > 0 &&
                   sys_time_get_system_time() - lookupLastMiss < AF_LOOKUP_RETRY_US;
    if (loadingDepth > 0 || waiting) {
        return true;
    }

    // Not under cacheMutex: a miss waits for zone loads, and DB_LoadXAssets_Hook takes
    // the lock.
    uint32_t loads = loadCount;
    sys_lwmutex_unlock(&cacheMutex);
    bool followedChain;
    bool works = af_lookup_test(&followedChain);
    sys_lwmutex_lock(&cacheMutex, 0);
    // A load in between can relink the chain and make the lookup miss, test again later.
    if (lookupState == AF_LOOKUP_UNTESTED && loadingDepth == 0 && loadCount == loads) {
        if (works) {
            lookupState = AF_LOOKUP_WORKS;
        } else if (++lookupMisses >= AF_LOOKUP_MAX_MISSES) {
            lookupState = AF_LOOKUP_BROKEN;
            printf(T5ERROR
                   "Anti-Freeze: the material lookup missed, text icons are not "
                   "filtered until the next load.");
        } else {
            lookupLastMiss = sys_time_get_system_time();
        }
    }

    // Once per session, so a console run shows that nextHash was tested.
    static bool chainReported = false;
    if (works && followedChain && !chainReported) {
        chainReported = true;
        printf(T5INFO "Anti-Freeze: the material lookup followed a hash chain.");
    }
    return lookupState != AF_LOOKUP_BROKEN;
}

/**
 * Length of the name in buffer, -1 if it holds a non-printable character, size if it has
 * no terminator.
 */
static int af_name_length(const char* name, int size) {
    for (int i = 0; i < size; i++) {
        if (!name[i]) {
            return i;
        }
        if (name[i] <= ' ' || name[i] > '~') {
            return -1;
        }
    }
    return size;
}

/**
 * Reads the printable name at namePtr into name with sys_dbg_process_read, so a garbage
 * pointer can't crash. false if it isn't readable, empty, not printable or doesn't fit.
 */
static bool af_read_name(uint32_t namePtr, char* name, int size) {
    if (!namePtr) {
        return false;
    }
    // The first read stops at the page end: a name that ends there is still readable when
    // the next page is not mapped.
    int firstChunk = AF_PAGE_SIZE - (int)(namePtr & (AF_PAGE_SIZE - 1));
    if (firstChunk > size) {
        firstChunk = size;
    }
    if (sys_dbg_process_read(namePtr, name, firstChunk) != 0) {
        return false;
    }
    int len = af_name_length(name, firstChunk);
    if (len == firstChunk && firstChunk < size) {
        if (sys_dbg_process_read(namePtr + firstChunk, name + firstChunk,
                                 size - firstChunk) != 0) {
            return false;
        }
        len = af_name_length(name, size);
    }
    return len > 0 && len < size;
}

/**
 * A real icon points to a loaded material, which is registered under its own name. The
 * memory is read with sys_dbg_process_read, a garbage pointer must not crash here either.
 */
static bool af_material_check(uint32_t material) {
    uint32_t namePtr;
    if (sys_dbg_process_read(material, &namePtr, sizeof(namePtr)) != 0) {
        return false;
    }
    char name[64];
    if (!af_read_name(namePtr, name, (int)sizeof(name))) {
        return false;
    }
    return af_material_registered(name, material);
}

/** cached: under cacheMutex and outside of a load. */
static bool af_material_ok(uint32_t material, bool cached) {
    if (!material || (material & 3)) {
        return false;
    }
    if (!cached) {
        return af_material_check(material);
    }

    for (int i = 0; i < AF_KNOWN_MATERIAL_CACHE; i++) {
        if (knownMaterials[i] == material) {
            return true;
        }
    }
    for (int i = 0; i < AF_BAD_MATERIAL_CACHE; i++) {
        if (badMaterials[i] == material) {
            return false;
        }
    }

    if (!af_material_check(material)) {
        badMaterials[badMaterialsNext] = material;
        badMaterialsNext = (badMaterialsNext + 1) % AF_BAD_MATERIAL_CACHE;
        return false;
    }

    knownMaterials[knownMaterialsNext] = material;
    knownMaterialsNext = (knownMaterialsNext + 1) % AF_KNOWN_MATERIAL_CACHE;
    return true;
}

/**
 * Material pointers are only valid while their zone is loaded: after an unload the memory
 * is reused, and a pointer rejected before a zone loaded can be a real material after.
 */
static void af_clear_materials() {
    memset(knownMaterials, 0, sizeof(knownMaterials));
    memset(badMaterials, 0, sizeof(badMaterials));
    memset(badTexts, 0, sizeof(badTexts));
}

/**
 * The lock is not held over the load, the loading screen keeps drawing meanwhile.
 * With sync == 0 the trampoline returns while the DB thread still loads, but every
 * unload has already run on this thread (offsets.h), so knownMaterials stays safe. A
 * pointer rejected during that load is no real icon yet: Material_RegisterHandle waits
 * for loads (unverified). Were it one, it is stripped until the ring evicts it.
 */
void DB_LoadXAssets_Hook(void* zoneInfo, int zoneCount, int sync) {
    sys_lwmutex_lock(&cacheMutex, 0);
    loadingDepth++;
    loadCount++;
    af_clear_materials();
    // A miss may have been a race, the next map tests again.
    lookupState = AF_LOOKUP_UNTESTED;
    lookupMisses = 0;
    sys_lwmutex_unlock(&cacheMutex);

    DB_LoadXAssets_Trampoline(zoneInfo, zoneCount, sync);

    sys_lwmutex_lock(&cacheMutex, 0);
    loadingDepth--;
    af_clear_materials();
    sys_lwmutex_unlock(&cacheMutex);
}

/** 64-bit FNV-1a */
static uint64_t af_hash(const char* s, int length) {
    uint64_t hash = 0xCBF29CE484222325ULL;
    for (int i = 0; i < length; i++) {
        hash = (hash ^ (unsigned char)s[i]) * 0x100000001B3ULL;
    }
    return hash;
}

static BadText* af_find_bad_text(int length, uint64_t hash) {
    for (int i = 0; i < AF_BAD_TEXT_CACHE; i++) {
        if (badTexts[i].hash == hash && badTexts[i].length == length) {
            return &badTexts[i];
        }
    }
    return NULL;
}

/** NULL if the text is too long, it is then checked on every draw. */
static BadText* af_add_bad_text(int length, uint64_t hash) {
    if (length <= 0 || length >= AF_MAX_TEXT) {
        return NULL;
    }

    BadText* entry = &badTexts[badTextsNext];
    badTextsNext = (badTextsNext + 1) % AF_BAD_TEXT_CACHE;
    entry->hash = hash;
    entry->length = length;
    memset(entry->bad, 0, sizeof(entry->bad));
    return entry;
}

/**
 * end: the end of the text the renderer gets. A draw-text command is copied with strlen,
 * an icon cut off there makes the renderer read past it.
 */
static bool af_icon_ok(const char* p, const char* end, bool cached) {
    if (end - p < AF_ICON_SIZE) {
        return false;
    }

    const unsigned char* ptr = (const unsigned char*)p + 4;
    return af_material_ok(
        (uint32_t)ptr[0] << 24 | (uint32_t)ptr[1] << 16 | (uint32_t)ptr[2] << 8 | ptr[3],
        cached);
}

/**
 * Removes every icon in place, valid or not: no string from the network needs one. Only
 * the icon bytes up to a '\' or '"' go, in userinfo and server commands those are the
 * separators and closing quotes after the name.
 *
 * @return true if anything was removed
 */
static bool af_strip_icons(char* s) {
    char* out = s;
    const char* p = s;
    while (*p) {
        // A removed icon between a '^' and a 0x01 or 0x02 would join them to a new one.
        if ((*p == 1 || *p == 2) && out > s && out[-1] == '^') {
            p++;
            continue;
        }
        if (!af_is_icon(p)) {
            *out++ = *p++;
            continue;
        }
        p += 2;  // '^' and type, af_is_icon checked both
        for (int i = 2; i < AF_ICON_SIZE && *p && *p != '\\' && *p != '"'; i++) {
            p++;
        }
    }
    *out = 0;
    return out != p;
}

/**
 * Replaces the '^' of every icon in place, so the text keeps its length.
 *
 * @return true if anything was replaced
 */
static bool af_mask_icons(char* s) {
    bool masked = false;
    for (; *s; s++) {
        if (af_is_icon(s)) {
            *s = '.';
            masked = true;
        }
    }
    return masked;
}

/**
 * A color code as the draw loop (0x798490) reads it: it takes no maxChars step and two
 * cursor steps. Other '^' codes and multi-byte characters (some languages only) are
 * unverified and counted as one step per byte.
 */
static bool af_is_color_code(const char* p) { return p[0] == '^' && is_color_char(p[1]); }

/**
 * Removes the bad icons from text.
 *
 * maxChars and cursorPos count the steps of the game's draw loop, where an icon is one
 * step. Each removed icon that was drawn before them lowers them by one, as does a 0x01
 * or 0x02 that is removed so it doesn't join a '^' to a new icon. A plain '^' and a digit
 * or 'F' that a removal joins to a color code lower maxChars by the two steps they were
 * counted with. The text is length bytes, a NUL can be part of an icon; text[length] must
 * be readable.
 *
 * @param cached as for af_material_ok, without it every icon is checked
 * @return text if it has no bad icon, else a copy in buffer without them. The result is
 *         NUL-terminated as well, *outLength is its length.
 */
static const char* af_sanitize_text(const char* text, int length, char* buffer,
                                    size_t size, int* outLength, int* cursorPos,
                                    int* maxChars, bool cached) {
    const char* end = text + length;
    uint64_t hash = af_hash(text, length);
    BadText* entry = cached ? af_find_bad_text(length, hash) : NULL;
    // Known bad texts skip the icons they found bad, new ones record them.
    bool replay = entry != NULL;
    if (!replay) {
        // Skip valid icons whole, their width, height and pointer bytes can contain
        // "^\x01".
        const char* p = text;
        while (p < end) {
            if (!af_is_icon(p)) {
                p++;
                continue;
            }
            if (!af_icon_ok(p, end, cached)) {
                break;
            }
            p += AF_ICON_SIZE;
        }
        if (p >= end) {
            *outLength = length;
            return text;
        }

        af_report("a text icon with an invalid material");
        entry = cached ? af_add_bad_text(length, hash) : NULL;
    }

    // Counted over the original text and compared with the original values.
    int maxCharsIn = *maxChars;
    int cursorPosIn = *cursorPos;
    int chars = 0;
    int cursor = 0;

    size_t out = 0;
    int icon = 0;
    bool plainCaretLast = false;
    int caretStep = 0;
    const char* p = text;
    while (p < end && out < size - 1) {
        if (af_is_color_code(p)) {
            if (out + 2 > size - 1) {
                break;
            }
            buffer[out++] = *p++;
            buffer[out++] = *p++;
            cursor += 2;
            plainCaretLast = false;
            continue;
        }
        // A removed icon between a plain '^' and this character joins them to a color
        // code, which takes no maxChars step: take back the steps both were counted with.
        if (plainCaretLast && is_color_char(*p)) {
            if (caretStep < maxCharsIn) {
                (*maxChars)--;
            }
            if (chars < maxCharsIn) {
                (*maxChars)--;
            }
            buffer[out++] = *p++;
            chars++;
            cursor++;
            plainCaretLast = false;
            continue;
        }
        // A removed icon between a plain '^' and a 0x01 or 0x02 would join them to an
        // icon whose pointer was never checked. The '^' of a color code or kept icon is
        // drawn as part of it and can't join.
        bool join = plainCaretLast && (*p == 1 || *p == 2);
        if (!join && !af_is_icon(p)) {
            plainCaretLast = *p == '^';
            if (plainCaretLast) {
                caretStep = chars;
            }
            buffer[out++] = *p++;
            chars++;
            cursor++;
            continue;
        }
        if (!join) {
            // Only the bad bits are trusted, a cleared or reused entry reads as all good.
            bool ok = !(replay && (entry->bad[icon / 8] & (1 << (icon % 8)))) &&
                      af_icon_ok(p, end, cached);
            if (!ok && !replay && entry) {
                entry->bad[icon / 8] |= 1 << (icon % 8);
            }
            icon++;
            if (ok) {
                if (out + AF_ICON_SIZE > size - 1) {
                    break;
                }
                memcpy(&buffer[out], p, AF_ICON_SIZE);
                out += AF_ICON_SIZE;
                p += AF_ICON_SIZE;
                chars++;
                cursor++;
                plainCaretLast = false;
                continue;
            }
        }
        // A step past maxChars or the cursor was never reached, it changes neither.
        if (chars < maxCharsIn) {
            (*maxChars)--;
        }
        if (cursor < cursorPosIn) {
            (*cursorPos)--;
        }
        chars++;
        cursor++;
        if (join) {
            p++;
            continue;
        }
        // Skip the whole icon, or what is left of it.
        p = end - p < AF_ICON_SIZE ? end : p + AF_ICON_SIZE;
    }
    buffer[out] = 0;
    *outLength = (int)out;
    return buffer;
}

/** Argc of a CmdArgs (T5_CmdArgsSlot or t5o(SvCmdArgs)) at its current nesting. */
static int af_args_argc(int base) {
    return *(int*)(base + T5_CmdArgsArgcOffset + *(int*)base * 4);
}

/** Argv of a CmdArgs at its current nesting, "" past argc like the game. */
static const char* af_args_argv(int base, int arg) {
    if (arg >= af_args_argc(base)) {
        return "";
    }
    return (*(const char***)(base + T5_CmdArgsArgvOffset + *(int*)base * 4))[arg];
}

/** Cmd_Argv of the command the game tokenized last. */
static const char* af_cmd_argv(int arg) {
    return af_args_argv((int)Sys_GetValue(T5_CmdArgsSlot), arg);
}

/** strtol(argv) the way the game reads numbers, truncated to the int the game keeps. */
static int af_cmd_arg_number(int arg) {
    return (int)game_strtol(af_cmd_argv(arg), NULL, 10);
}

/**
 * Whether the "<hex index> <hex length> <text>" entries of a zombies "d" are valid, read
 * like the game does: the next entry starts right behind the text. A too big index is a
 * Com_Error, the length goes unchecked into a memcpy.
 */
static bool af_configstring_list_ok(const char* p) {
    const char* listEnd = p + strlen(p);
    while (*p) {
        char* end;
        if ((uint32_t)game_strtol(p, &end, 16) >= T5_MaxConfigstrings_ZM) {
            return false;
        }
        int length = (int)game_strtol(end, &end, 16);
        // The game skips the character behind the length.
        if (length < 0 || !*end || length > listEnd - (end + 1)) {
            return false;
        }
        p = end + 1 + length;
    }
    return true;
}

/** Arguments the game splits "d" and its pieces into, the last one takes the rest. */
#define AF_CONFIGSTRING_TOKENS (isMultiplayer ? 3 : 2)

/** "d <index> <value>" in MP, "d <list>" in zombies. */
static bool af_configstring_ok(const char* cmd) {
    Cmd_TokenizeStringWithLimit(cmd, AF_CONFIGSTRING_TOKENS);
    // Compared unsigned by the game, a negative index is too big as well.
    bool ok = isMultiplayer ? (uint32_t)af_cmd_arg_number(1) < T5_MaxConfigstrings
                            : af_configstring_list_ok(af_cmd_argv(1));
    Cmd_EndTokenizedString();
    return ok;
}

/**
 * "y" and "z" append their last argument to the text "x" started, "z" then runs the
 * whole. Too much text is a Com_Error. "x" always starts a "d" and cuts what is too long,
 * without an "x" the text could be any command, "z" itself included. After a rejected
 * piece the rest is rejected too, up to the next "x".
 */
static bool af_configstring_piece_ok(const char* cmd, bool last) {
    char* text = (char*)t5o(BigConfigstring);
    size_t length = strlen(text);

    Cmd_TokenizeStringWithLimit(cmd, AF_CONFIGSTRING_TOKENS);
    const char* piece = af_cmd_argv(AF_CONFIGSTRING_TOKENS - 1);
    size_t pieceLength = strlen(piece);
    bool ok = length + pieceLength < T5_BigConfigstringSize - 1;
    if (ok && last) {
        memcpy(text + length, piece, pieceLength + 1);
    }
    // Before the whole is split, like the game: the arguments share a buffer.
    Cmd_EndTokenizedString();

    if (ok && last) {
        ok = text[0] == 'd' && af_configstring_ok(text);
        // The game appends the piece itself.
        text[length] = 0;
    }
    if (!ok) {
        // Not empty: a later piece starting with 'd' would then pass as a command.
        strcpy(text, "!");
    }
    return ok;
}

/** Zombies only, "3 <first> <count>" clears configstrings without checking either. */
static bool af_configstring_clear_ok(const char* cmd) {
    Cmd_TokenizeStringWithLimit(cmd, 3);
    int first = af_cmd_arg_number(1);
    int count = af_cmd_arg_number(2);
    Cmd_EndTokenizedString();
    return count <= 0 || (first >= 0 && first < T5_MaxConfigstrings_ZM &&
                          count <= T5_MaxConfigstrings_ZM - first);
}

/**
 * The commands that are run inside CL_CGameNeedsServerCommand, before it returns. The
 * game's own tokenizer calls, in the same order as the game, so argv is what it sees.
 * The game switches on argv(0)[0] alone, so "dxyz" is handled as "d" too.
 */
static bool af_client_command_ok(const char* cmd) {
    Cmd_TokenizeString(cmd);
    char command = af_cmd_argv(0)[0];
    Cmd_EndTokenizedString();

    bool ok = true;
    if (command == 'd') {
        ok = af_configstring_ok(cmd);
    } else if (command == 'y' || command == 'z') {
        ok = af_configstring_piece_ok(cmd, command == 'z');
    } else if (command == '3' && !isMultiplayer) {
        ok = af_configstring_clear_ok(cmd);
    }

    if (!ok) {
        af_report("a server command with an invalid configstring");
    }
    return ok;
}

/**
 * "C <weapon>" and "a <weapon>" are run by CG_ServerCommand after
 * CL_CGameNeedsServerCommand returned, with the arguments it left tokenized. Like "d",
 * they're matched on argv(0)[0] alone.
 */
static bool af_weapon_ok() {
    char command = af_cmd_argv(0)[0];
    if (command != 'C' && command != 'a') {
        return true;
    }

    // 0 is the weapon "none". "C" skips the lookup, "a" does it, which is safe: the entry
    // is set when the table is built, while the client loads (0xC0EF8 in
    // CG_RegisterGraphics) or the server starts, and the reset (0xC0CD8) only clears the
    // count. BG_GetWeaponDef takes the index unsigned.
    int weapon = af_cmd_arg_number(1);
    if (weapon == 0 || (uint32_t)weapon < (uint32_t)BG_GetNumWeapons()) {
        return true;
    }

    af_report("a server command with an invalid weapon");
    return false;
}

/** Far outside any map, a position or direction beyond it is no real one. */
#define AF_DYN_ENT_MAX_COORD 131072.0

/**
 * Whether the position and direction of "j" (argv 3 to 8) are sane. The game turns them
 * into the impulse on the pieces of a breakable without a check, so NaN and infinity
 * would get into the physics. Whether that crashes is unverified. A zero direction (also
 * from missing arguments) is fine: 0x542988 guards against length 0 when it normalizes.
 */
static bool af_dyn_ent_floats_ok() {
    for (int arg = 3; arg <= 8; arg++) {
        double value = game_atof(af_cmd_argv(arg), NULL, 0);
        // Written so that NaN, for which every comparison is false, is rejected.
        if (!(value >= -AF_DYN_ENT_MAX_COORD && value <= AF_DYN_ENT_MAX_COORD)) {
            return false;
        }
    }
    return true;
}

/**
 * "j <id> <drawType> <position> <direction>" is run by CG_ServerCommand like "C", see
 * af_weapon_ok.
 */
static bool af_dyn_ent_ok() {
    if (af_cmd_argv(0)[0] != 'j') {
        return true;
    }

    // The game cuts the id to 16 bits.
    uint32_t drawType = (uint32_t)af_cmd_arg_number(2);
    if (drawType < T5_DynEntDrawTypes &&
        (uint16_t)af_cmd_arg_number(1) < ((const uint16_t*)t5o(DynEntCounts))[drawType] &&
        af_dyn_ent_floats_ok()) {
        return true;
    }

    af_report("a server command with an invalid dynamic entity");
    return false;
}

/** Value of an upper case hex digit, -1 for any other character. */
static int af_hex_digit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    return c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/** Characters in front of the data in "N": 4 for the position, 1 for the length. */
#define AF_STATS_HEADER 5

/**
 * "N <changes>" writes into the stats buffer of the player. A change is the position (4
 * hex digits), the number of bytes - 1 (1 hex digit) and 2 digits per byte. The game
 * checks neither the position nor the digits, and a length digit above 'F' overflows its
 * stack buffers. The digits of the data are masked, any character is safe there.
 */
static bool af_stats_ok() {
    if (af_cmd_argv(0)[0] != 'N') {
        return true;
    }

    const char* p = af_cmd_argv(1);
    int remaining = (int)strlen(p);
    // The game ignores a change that is cut off, but not its length digit.
    while (remaining >= AF_STATS_HEADER) {
        int position = 0;
        for (int i = 0; i < AF_STATS_HEADER; i++) {
            int digit = af_hex_digit(p[i]);
            if (digit < 0) {
                af_report("a server command with invalid stats");
                return false;
            }
            position = position << 4 | digit;
        }
        int length = (position & 0xF) + 1;
        position >>= 4;
        if (T5_StatsDataOffset + position + length > t5o(StatsSize)) {
            af_report("a server command with invalid stats");
            return false;
        }
        p += AF_STATS_HEADER + 2 * length;
        remaining -= AF_STATS_HEADER + 2 * length;
    }
    return true;
}

/**
 * Commands of CG_ServerCommand that only zombies has, or that mean something else in MP.
 * The limits are from the client's code, not from captured commands.
 */
static bool af_zm_index_ok() {
    if (isMultiplayer) {
        return true;
    }

    bool ok = true;
    uint32_t index = (uint32_t)af_cmd_arg_number(1);
    switch (af_cmd_argv(0)[0]) {
        case '?':  // clears the client's clientinfo
            ok = index < T5_CgMaxClients_ZM;
            break;
        case '=':  // writes to the entity
            ok = index < T5_MaxGentities_ZM;
            break;
        case '7':  // leaderboard and its values, which are copied to the stack
            ok = index < T5_LeaderboardCount_ZM &&
                 af_args_argc((int)Sys_GetValue(T5_CmdArgsSlot)) - 2 <=
                     T5_LeaderboardMaxValues_ZM;
            break;
        case '^':  // Com_Error for a client that doesn't exist
            ok = (uint32_t)af_cmd_arg_number(2) <
                 (uint32_t)(*(dvar_s**)T5_DvarPtr_com_maxclients_ZM)->current.integer;
            break;
        default:
            break;
    }
    if (!ok) {
        af_report("a server command with an invalid index");
    }
    return ok;
}

int CL_CGameNeedsServerCommand_Hook(int localClientNum, int serverCommandNumber) {
    int clc = *(int*)t5o(ClientConnection);
    bool checked = false;
    if (clc) {
        clc += localClientNum * t5o(ClientConnectionSize);
        int sequence = *(int*)(clc + t5o(ServerCommandSequenceOffset));

        // Outside of this window the game raises its own error, leave that to it.
        if (serverCommandNumber <= sequence &&
            serverCommandNumber > sequence - T5_MaxReliableCommands) {
            char* cmd = (char*)(clc + t5o(ServerCommandsOffset) +
                                (serverCommandNumber & (T5_MaxReliableCommands - 1)) *
                                    t5o(ServerCommandSize));

            // No server command needs a text icon, the game only builds them locally. The
            // rest of the command still runs, e.g. a configstring with a player name.
            if (isMultiplayer ? af_strip_icons(cmd) : af_mask_icons(cmd)) {
                af_report("a text icon in a server command");
            }

            // 0 makes CG_ExecuteNewServerCommands go on with the next command.
            if (!af_client_command_ok(cmd)) {
                *(int*)(clc + t5o(LastExecutedServerCommandOffset)) = serverCommandNumber;
                return 0;
            }
            checked = true;
        }
    }

    int res = CL_CGameNeedsServerCommand_Trampoline(localClientNum, serverCommandNumber);
    // On 1 the command is still tokenized for CG_ServerCommand. Returning 0 instead, the
    // caller doesn't end it, so end it here. The game already set the last executed one.
    if (checked && res &&
        !(af_weapon_ok() && af_dyn_ent_ok() && af_stats_ok() && af_zm_index_ok())) {
        Cmd_EndTokenizedString();
        return 0;
    }
    return res;
}

/**
 * The game matches "relay" case-insensitively, the index is the int it keeps. 1 tells
 * CL_ConnectionlessPacket the packet was handled.
 */
int CL_RelayPacket_Hook(int localClientNum, void* msg) {
    if (I_stricmp(af_cmd_argv(0), "relay") == 0 &&
        (uint32_t)af_cmd_arg_number(1) >= t5o(PartyMaxMembers)) {
        af_report("a relay packet with an invalid member index");
        return 1;
    }
    return CL_RelayPacket_Trampoline(localClientNum, msg);
}

#define MSG_INT(msg, offset) (*(const int*)((msg) + (offset)))
#define MSG_BYTES(msg, offset) ((const uint8_t*)*(const uint32_t*)((msg) + (offset)))
#define NETCHAN_INT(chan, offset) (*(const int*)((chan) + (offset)))

#define AF_FRAGMENT_BIT 0x80000000u
#define AF_FRAGMENT_ACK_BIT 0x20000000u

/** The byte at pos like MSG_ReadByte reads it, -1 past the end. */
static int af_msg_byte(uint32_t msg, int pos) {
    int cursize = MSG_INT(msg, T5_MsgCursizeOffset);
    if (pos < cursize) {
        return MSG_BYTES(msg, T5_MsgDataOffset)[pos];
    }
    if (pos < cursize + MSG_INT(msg, T5_MsgSplitSizeOffset)) {
        return MSG_BYTES(msg, T5_MsgSplitDataOffset)[pos - cursize];
    }
    return -1;
}

/** Big-endian signed short at pos, -1 like MSG_ReadShort if it is cut off. */
static int af_msg_short(uint32_t msg, int pos) {
    int high = af_msg_byte(msg, pos);
    int low = af_msg_byte(msg, pos + 1);
    if (high < 0 || low < 0) {
        return -1;
    }
    return (int16_t)(high << 8 | low);
}

/** The fragment header fields, for the log. */
typedef struct {
    int index;
    int last;  ///< index of the last fragment (the game's "count" byte)
    int size;  ///< fragment size, the offset of a fragment is index * size
    int length;
    int sequence;      ///< the fragment's message
    int chanSequence;  ///< the message the chan reassembles
} FragmentHeader;

/** What Netchan_Process_Hook does with a packet. */
typedef enum {
    AF_FRAGMENT_PASS,   ///< not a fragment, or one the game handles safely
    AF_FRAGMENT_STALE,  ///< a fragment of an older message, dropped without a report
    AF_FRAGMENT_BAD,    ///< dropped and reported, the reason says why
} FragmentVerdict;

/** Whether the chan already holds fragment index of the message it is reassembling. */
static bool af_fragment_received(uint32_t chan, int index) {
    uint32_t word =
        *(const uint32_t*)(chan + T5_NetchanFragmentMaskOffset + (index >> 5) * 4);
    return (word >> (index & 31)) & 1;
}

/**
 * Reads the header like Netchan_Process does and checks everything the game uses
 * unchecked: the copy into the fragment buffer, the bit in the 128-bit received mask and
 * the total that the reassembly copies into the message. Sets reason for
 * AF_FRAGMENT_BAD.
 *
 * Netchan_Process calls MSG_BeginReading before its first read (0x3C7CB0, 0x3C7D94,
 * confirmed in the disassembly), so the header starts at byte 0 whatever the read
 * position is. Netchan_Process and a fragmented Netchan_Transmit change the chan's
 * fragment state. A reset between this check and the game's copy is harmless: it only
 * lowers the total, the copy's bounds don't depend on it.
 */
static FragmentVerdict af_fragment_check(uint32_t chan, uint32_t msg,
                                         FragmentHeader* header, const char** reason) {
    uint32_t sequence = 0;
    for (int i = 0; i < 4; i++) {
        int b = af_msg_byte(msg, i);
        if (b < 0) {
            return AF_FRAGMENT_PASS;  // read as -1, the fragment ack path
        }
        sequence = sequence << 8 | (uint32_t)b;
    }
    // Bit 30 (ack requested, set by the game's own sender) still copies. The ack path
    // (bit 29, 0x3C80F4) ignores the header and ORs four whole words from the packet into
    // the mask (0x3C8150), no index: nothing to check there.
    if (!(sequence & AF_FRAGMENT_BIT) || (sequence & AF_FRAGMENT_ACK_BIT)) {
        return AF_FRAGMENT_PASS;
    }

    int pos = NETCHAN_INT(chan, T5_NetchanSockOffset) == T5_NetchanSockServer ? 6 : 4;
    header->index = af_msg_byte(msg, pos);
    header->last = af_msg_byte(msg, pos + 1);
    header->size = af_msg_short(msg, pos + 2);
    header->length = af_msg_short(msg, pos + 4);
    int dataStart = pos + 6;
    int bufferSize = NETCHAN_INT(chan, T5_NetchanFragmentBufferSizeOffset);

    if (header->index < 0 || header->last < 0 || header->size < 0 || header->length < 0) {
        *reason = "a negative field";
        return AF_FRAGMENT_BAD;
    }
    // last < 128 also keeps the completion loop (bits 0..last) inside the mask.
    if (header->last >= T5_NetchanMaxFragments || header->index > header->last) {
        *reason = "an index outside the fragments";
        return AF_FRAGMENT_BAD;
    }
    // index <= 0x7F and size <= 0x7FFF, the product fits an int. Total: see below.
    if (header->index * header->size + header->length > bufferSize) {
        *reason = "a fragment outside the buffer";
        return AF_FRAGMENT_BAD;
    }
    // The game copies from data + read position, bytes past cursize are left from earlier
    // packets.
    if (dataStart + header->length > MSG_INT(msg, T5_MsgCursizeOffset)) {
        *reason = "a length past the packet";
        return AF_FRAGMENT_BAD;
    }

    int fragmentSequence = (int)(sequence & T5_NetchanSequenceMask);
    int chanSequence = NETCHAN_INT(chan, T5_NetchanFragmentSequenceOffset);
    header->sequence = fragmentSequence;
    header->chanSequence = chanSequence;
    // The game doesn't skip a fragment of an older message: it copies it into the newer
    // one it reassembles (0x3C7E64 only resets for a newer sequence). The older message
    // can never complete, and a late resend is no attack.
    if (fragmentSequence < chanSequence) {
        return AF_FRAGMENT_STALE;
    }
    bool newMessage = chanSequence < fragmentSequence;
    if (!newMessage && af_fragment_received(chan, header->index)) {
        return AF_FRAGMENT_PASS;  // the game skips the copy and the total
    }
    // Every reset of the mask also resets the total (new sequence 0x3C7E78, reassembly
    // 0x3C81CC, a fragmented Netchan_Transmit 0x3C8928), an ack only sets mask bits: the
    // total never counts a fragment twice, an honest sender can't exceed it.
    int total = (newMessage ? 0 : NETCHAN_INT(chan, T5_NetchanFragmentTotalOffset)) +
                header->length;
    // The reassembly reads total bytes from the fragment buffer and writes the sequence
    // and them to the message: 4 + total bytes, it only checks total <= maxsize. The
    // server's message has maxsize 0x10000 (MSG_Init at 0x39FB7C), so on the host the
    // 0x800 buffer limits the total, the maxsize only matters on a client.
    if (total > bufferSize || 4 + total > MSG_INT(msg, T5_MsgMaxsizeOffset)) {
        *reason = "a reassembled message too large";
        return AF_FRAGMENT_BAD;
    }
    return AF_FRAGMENT_PASS;
}

/**
 * Reports a client to the host with the name from its userinfo: on connect the host's
 * cgame client info doesn't hold this client yet, it's empty or still has the previous
 * one's name.
 */
static void af_report_client(int clientNum, const char* userinfo) {
    char name[64];
    userinfo_name(userinfo, name, sizeof(name));
    host_menu_report_client(clientNum, name, HOST_MENU_REPORT_FREEZE);
}

/**
 * Client number of a server netchan, -1 for the client's own netchan or one outside the
 * client slots.
 */
static int af_netchan_client(uint32_t chan) {
    if (NETCHAN_INT(chan, T5_NetchanSockOffset) != T5_NetchanSockServer || !SV_CLIENTS) {
        return -1;
    }
    int offset = (int)chan - t5o(ClientNetchanOffset) - SV_CLIENTS;
    if (offset < 0 || offset % t5o(ClientSize) != 0) {
        return -1;
    }
    int clientNum = offset / t5o(ClientSize);
    return clientNum < HOST_MENU_MAX_CLIENTS ? clientNum : -1;
}

/** Writes who sent a fragment on chan, for the log. */
static void af_fragment_sender(uint32_t chan, int clientNum, char* buffer, size_t size) {
    if (clientNum >= 0) {
        snprintf(buffer, size, "client %i", clientNum);
    } else if (NETCHAN_INT(chan, T5_NetchanSockOffset) == T5_NetchanSockServer) {
        snprintf(buffer, size, "an unknown client");
    } else {
        snprintf(buffer, size, "the host");
    }
}

/** Runs on the server thread for client packets, on the main thread for the server's. */
int Netchan_Process_Hook(void* chan, void* msg) {
    FragmentHeader header;
    const char* reason = NULL;
    FragmentVerdict verdict =
        af_fragment_check((uint32_t)chan, (uint32_t)msg, &header, &reason);
    if (verdict == AF_FRAGMENT_PASS) {
        return Netchan_Process_Trampoline(chan, msg);
    }
    if (verdict == AF_FRAGMENT_STALE) {
#ifdef SILINIUM_DEBUG
        static uint32_t skippedFragments = 0;
        uint32_t skipped = af_log_due(&skippedFragments);
        if (skipped) {
            char from[24];
            af_fragment_sender((uint32_t)chan, af_netchan_client((uint32_t)chan), from,
                               sizeof(from));
            printf(T5INFO
                   "Anti-Freeze: skipped a fragment of an older message from %s (%i, now "
                   "at %i) (%u so far).",
                   from, header.sequence, header.chanSequence, skipped);
        }
#endif
        return 0;
    }

    // Own counter: easy to flood, and other drops must not hide it.
    static uint32_t droppedFragments = 0;
    int clientNum = af_netchan_client((uint32_t)chan);
    uint32_t count = af_log_due(&droppedFragments);
    if (count) {
        char from[24];
        af_fragment_sender((uint32_t)chan, clientNum, from, sizeof(from));
        printf(T5WARNING
               "Anti-Freeze: dropped a packet fragment from %s (%s: index %i, "
               "last %i, size %i, length %i) (%u so far).",
               from, reason, header.index, header.last, header.size, header.length,
               count);
    }
    if (clientNum >= 0) {
        af_report_client(clientNum,
                         (const char*)SV_CLIENT(clientNum) + T5_ClientUserinfoOffset);
    }
    return 0;
}

/**
 * af_sanitize_text with the caches when no zone is loading, text as is if the material
 * lookup is broken.
 */
static const char* af_filter_text(const char* text, int length, char* buffer, size_t size,
                                  int* outLength, int* cursorPos, int* maxChars) {
    sys_lwmutex_lock(&cacheMutex, 0);
    if (!af_lookup_works()) {
        sys_lwmutex_unlock(&cacheMutex);
        *outLength = length;
        return text;
    }

    // After af_lookup_works, a load can have started while it tested.
    bool cached = loadingDepth == 0;
    if (!cached) {
        sys_lwmutex_unlock(&cacheMutex);
    }
    text = af_sanitize_text(text, length, buffer, size, outLength, cursorPos, maxChars,
                            cached);
    if (cached) {
        sys_lwmutex_unlock(&cacheMutex);
    }
    return text;
}

void* AddBaseDrawTextCmd_Hook(const char* text, int maxChars, void* font, float x,
                              float y, float w, float xScale, float yScale,
                              float rotation, const float* color, int style,
                              int cursorPos, char cursor) {
    // The game copies the text into the render command, a copy on the stack is enough.
    char buffer[AF_MAX_TEXT];
    // Most texts have no icon and never take the lock.
    if (text && af_has_icon(text)) {
        // The game copies the text with strlen, the result is NUL-terminated as well.
        int length;
        text = af_filter_text(text, (int)strlen(text), buffer, sizeof(buffer), &length,
                              &cursorPos, &maxChars);
    }
    return AddBaseDrawTextCmd_Trampoline(text, maxChars, font, x, y, w, xScale, yScale,
                                         rotation, color, style, cursorPos, cursor);
}

/**
 * Byte i of the charCount bytes R_AddCmdDrawConsoleText copies, which wrap at poolSize.
 */
static char af_pool_char(const char* pool, int poolSize, int firstChar, int i) {
    int index = firstChar + i;
    return pool[index < poolSize ? index : index - poolSize];
}

static bool af_pool_has_icon(const char* pool, int poolSize, int firstChar,
                             int charCount) {
    for (int i = 0; i + 1 < charCount; i++) {
        char type = af_pool_char(pool, poolSize, firstChar, i + 1);
        if (af_pool_char(pool, poolSize, firstChar, i) == '^' &&
            (type == 1 || type == 2)) {
            return true;
        }
    }
    return false;
}

/**
 * The console's message windows draw from their ring buffer through here, not through
 * AddBaseDrawTextCmd. A name that reached the kill feed unstripped (gamestate, partystate
 * on a client) would freeze in here.
 */
void* R_AddCmdDrawConsoleText_Hook(const char* textPool, int poolSize, int firstChar,
                                   int charCount, void* font, float x, float y,
                                   float xScale, float yScale, const float* color,
                                   int style) {
    if (!textPool || poolSize <= 0 || firstChar < 0 || firstChar >= poolSize ||
        charCount <= 0 || charCount > poolSize ||
        !af_pool_has_icon(textPool, poolSize, firstChar, charCount)) {
        return R_AddCmdDrawConsoleText_Trampoline(textPool, poolSize, firstChar,
                                                  charCount, font, x, y, xScale, yScale,
                                                  color, style);
    }

    // The filter only sees the text up to a NUL outside of an icon (a real icon's pointer
    // holds one) and the size of the copy. Whether the renderer stops at a NUL is
    // unverified, so only the copy is drawn, never the pool.
    char linear[AF_MAX_TEXT];
    int limit = charCount < (int)sizeof(linear) - 1 ? charCount : (int)sizeof(linear) - 1;
    int length = 0;
    while (length < limit) {
        char c = af_pool_char(textPool, poolSize, firstChar, length);
        char type = length + 1 < limit
                        ? af_pool_char(textPool, poolSize, firstChar, length + 1)
                        : 0;
        if (c == '^' && (type == 1 || type == 2)) {
            for (int i = 0; i < AF_ICON_SIZE && length < limit; i++) {
                linear[length] = af_pool_char(textPool, poolSize, firstChar, length);
                length++;
            }
            continue;
        }
        if (!c) {
            break;
        }
        linear[length++] = c;
    }
    linear[length] = 0;

    // The builder sets maxChars and the cursor itself, these only satisfy the filter.
    int maxChars = 0x7FFFFFFF;
    int cursorPos = -1;
    char buffer[AF_MAX_TEXT];
    int textLength;
    const char* text = af_filter_text(linear, length, buffer, sizeof(buffer), &textLength,
                                      &cursorPos, &maxChars);
    // linear and buffer are both AF_MAX_TEXT long.
    return R_AddCmdDrawConsoleText_Trampoline(text, AF_MAX_TEXT, 0, textLength, font, x,
                                              y, xScale, yScale, color, style);
}

/**
 * Assumed unmapped: the crash's value 0x875cd2dc faulted in this region. The code
 * sys_dbg_process_read returns for it is taken as "bad address". Measured on a console:
 * the read fails with 0x8001000D (CELL_EFAULT).
 */
#define AF_UNMAPPED_ADDRESS 0x87000000

/** Error of a read at AF_UNMAPPED_ADDRESS, set once before the dvar hook is installed. */
static int badAddressError = 0;

/** A value of this module the self-tests read back. */
static volatile const uint32_t readProbe = 0x5AF3E7C1;

/**
 * Self-test of the string dvar check, which reads single bytes at any address, and
 * measures badAddressError. Logs why and returns false if the check can't work.
 */
static bool af_calibrate_bad_address() {
    uint8_t byte = 0;
    if (sys_dbg_process_read((uint32_t)&readProbe + 1, &byte, sizeof(byte)) != 0 ||
        byte != (uint8_t)(readProbe >> 16)) {
        printf(T5ERROR
               "Anti-Freeze: a single byte read failed, string dvars are not checked.");
        return false;
    }
    badAddressError = sys_dbg_process_read(AF_UNMAPPED_ADDRESS, &byte, sizeof(byte));
    if (badAddressError == 0) {
        printf(T5ERROR
               "Anti-Freeze: a read at 0x%X succeeded, string dvars are not checked.",
               AF_UNMAPPED_ADDRESS);
        return false;
    }
    printf(T5INFO "Anti-Freeze: a bad address reads as 0x%08X.", badAddressError);
    return true;
}

// dvar_s must match the pool stride (C99 has no _Static_assert).
typedef char af_dvar_size_check[sizeof(dvar_s) == T5_DvarSize ? 1 : -1];

/** Index of dvar in the dvar pool, -1 outside of it. */
static int af_dvar_index(const dvar_s* dvar) {
    uint32_t offset = (uint32_t)dvar - t5o(DvarPool);
    if (offset >= T5_DvarPoolSize * T5_DvarSize || offset % T5_DvarSize != 0) {
        return -1;
    }
    return (int)(offset / T5_DvarSize);
}

/** Lines about invalid string dvars in total, in case much of the pool is overwritten. */
#define AF_MAX_DVAR_REPORTS 32

/**
 * Whether the dvar wasn't reported yet, then marks it. A menu reads a dvar every frame, a
 * shared rate limit would let one bad dvar hide another. Atomic, the main and the server
 * thread both get here.
 */
static bool af_dvar_newly_reported(const dvar_s* dvar) {
    static uint32_t reportedDvars[T5_DvarPoolSize / 32];
    int index = af_dvar_index(dvar);
    if (index >= 0) {
        uint32_t bit = 1u << (index % 32);
        if (cellAtomicOr32(&reportedDvars[index / 32], bit) & bit) {
            return false;
        }
    }
    static uint32_t reports = 0;
    uint32_t report = cellAtomicIncr32(&reports);  // returns the old value
    if (report == AF_MAX_DVAR_REPORTS) {
        printf(T5WARNING "Anti-Freeze: further invalid string dvars are not logged.");
    }
    return report < AF_MAX_DVAR_REPORTS;
}

/** The dvar's name for the log, "?" if it can't be read. */
static void af_dvar_name(const dvar_s* dvar, char* name, int size) {
    if (!af_read_name((uint32_t)dvar->name, name, size)) {
        strcpy(name, "?");
    }
}

/**
 * Logs a string dvar whose value can't be read for another reason than a bad address,
 * once per dvar. Called before the game gets the value: if it freezes on it, the log
 * still names the dvar.
 */
static void af_report_unread_dvar(const dvar_s* dvar, uint32_t string, int error) {
    if (!af_dvar_newly_reported(dvar)) {
        return;
    }
    char name[64];
    af_dvar_name(dvar, name, (int)sizeof(name));
    printf(T5WARNING
           "Anti-Freeze: dvar %s (pool index %i) has a string 0x%08X that reads "
           "with error 0x%08X, passed to the game.",
           name, af_dvar_index(dvar), string, error);
}

/**
 * Logs a string dvar whose value is read as "", once per dvar. The value passed in can
 * be a new one being set (Dvar_SetVariant), the stored ones show whether the dvar itself
 * was already bad.
 */
static void af_report_invalid_dvar(const dvar_s* dvar, uint32_t string) {
    if (!af_dvar_newly_reported(dvar)) {
        return;
    }
    char name[64];
    af_dvar_name(dvar, name, (int)sizeof(name));
    printf(T5WARNING
           "Anti-Freeze: dvar %s (pool index %i) was formatted with an invalid string "
           "0x%08X (current 0x%08X, latched 0x%08X), read as \"\".",
           name, af_dvar_index(dvar), string, (uint32_t)dvar->current.string,
           (uint32_t)dvar->latched.string);
}

/**
 * A string dvar whose value points to unmapped memory crashes va("%s") in here (see
 * offsets.h), a NULL value may too (unverified: the game's vsnprintf may print it as
 * "(null)"). Only the first byte is checked: a string running into an unmapped page is
 * unlikely and not covered.
 */
const char* Dvar_ValueToString_Hook(const dvar_s* dvar, uint64_t value0,
                                    uint64_t value1) {
    uint32_t string = (uint32_t)(value0 >> 32);  // value.string, the first word
    if (!dvar || dvar->type != DVAR_TYPE_STRING) {
        return Dvar_ValueToString_Trampoline(dvar, value0, value1);
    }
    // NULL is read as "" too.
    if (string) {
        // Only the bad address code blanks it: another error says nothing about the
        // pointer, and a wrongly blanked dvar would affect the whole game.
        char first;
        int error = sys_dbg_process_read(string, &first, sizeof(first));
        if (error != badAddressError) {
            if (error != 0) {
                af_report_unread_dvar(dvar, string, error);
            }
            return Dvar_ValueToString_Trampoline(dvar, value0, value1);
        }
    }
    af_report_invalid_dvar(dvar, string);
    return "";
}

/**
 * Whether setting dvar to value0 (the first half of a DvarValue) would change the 3D mode
 * when it must not: the mode away from what the frame buffers are laid out for, or the
 * game's option while connected to a server. Before the renderer starts the height is 0
 * and the layout still follows the mode. Both directions are refused: the game's code
 * only registers and reads the mode, it never sets it, not for split screen either.
 * Whether a menu or config sets it by name is unverified.
 *
 * The zombies menus are a level with a local server, where the client presumably counts
 * as connected too (not measured), so there the option is only refused without a server
 * of its own.
 */
static bool af_3d_change_blocked(const dvar_s* dvar, uint64_t value0) {
    if (dvar == *(dvar_s**)t5o(DvarPtr_r_stereo3DMode)) {
        int mode = (int)(value0 >> 32);  // value.integer, the first word
        int height = *(const int*)t5o(RendererSceneHeight);
        return mode != dvar->current.integer &&
               ((height == T5_RendererSceneHeight2D && mode != 0) ||
                (height == T5_RendererSceneHeight3D && mode != 1));
    }
    if (dvar == *(dvar_s**)t5o(DvarPtr_r_stereo3DOn)) {
        // Read through its pointer: Dvar_GetBool waits for the dvar lock, which a caller
        // of Dvar_SetVariant may hold.
        if (!isMultiplayer) {
            const dvar_s* svRunning = *(dvar_s**)T5_DvarPtr_sv_running_ZM;
            if (svRunning && svRunning->current.enabled) {
                return false;
            }
        }
        bool on = (value0 >> 56) != 0;  // value.enabled, the first byte
        return on != dvar->current.enabled && *(const int*)t5o(ClientConnectionState) >=
                                                  T5_ClientConnectionStateConnected;
    }
    return false;
}

void Dvar_SetVariant_Hook(dvar_s* dvar, uint64_t value0, uint64_t value1, int source) {
    if (dvar && af_3d_change_blocked(dvar, value0)) {
        af_report("a change to the 3D mode");
        return;
    }
    Dvar_SetVariant_Trampoline(dvar, value0, value1, source);
}

bool anti_freeze_client_command_ok(int clientNum, const char* cmd) {
    if (I_stricmp(cmd, "say") != 0 && I_stricmp(cmd, "say_team") != 0) {
        return true;
    }

    // All arguments, an empty one ("") doesn't end the command.
    int argc = af_args_argc(t5o(SvCmdArgs));
    for (int i = 1; i < argc; i++) {
        if (af_has_icon(af_args_argv(t5o(SvCmdArgs), i))) {
            af_report("chat with a text icon");
            printf(T5WARNING "Anti-Freeze: the chat came from client %i.", clientNum);
            host_menu_report_client(clientNum, NULL, HOST_MENU_REPORT_FREEZE);
            return false;
        }
    }
    return true;
}

static void af_report_name(int clientNum, const char* userinfo) {
    af_report("a text icon in a player name");
    printf(T5WARNING "Anti-Freeze: the name came from client %i.", clientNum);
    af_report_client(clientNum, userinfo);
}

/**
 * The host sends names and clan tags to every client. Both hooks only run on the host:
 * SV_UserinfoChanged cleans the stored userinfo, SV_GetUserinfo covers the game reading
 * it before SV_UserinfoChanged ran.
 */
void SV_UserinfoChanged_Hook(void* cl) {
    char* userinfo = (char*)cl + T5_ClientUserinfoOffset;
    if (af_strip_icons(userinfo)) {
        af_report_name(SV_CLIENT_NUM(cl), userinfo);
    }
    SV_UserinfoChanged_Trampoline(cl);
}

void SV_GetUserinfo_Hook(int index, char* buffer, int bufferSize) {
    SV_GetUserinfo_Trampoline(index, buffer, bufferSize);
    if (bufferSize > 0 && af_strip_icons(buffer)) {
        af_report_name(index, buffer);
    }
}

/** af_strip_icons on a party member field, it may not be NUL-terminated. */
static bool af_strip_field(char* field, int size) {
    char buffer[T5_PartyMemberNameSize + 1];  // the bigger field
    memcpy(buffer, field, size);
    buffer[size] = 0;
    if (!af_strip_icons(buffer)) {
        return false;
    }
    // Shorter than the field now, it fits with its NUL.
    strcpy(field, buffer);
    return true;
}

/**
 * Lobby names and clan tags don't go through userinfo, the host sends them in partystate.
 * Only the host's partystate sender calls this. Cleans the party struct in place, so the
 * host's lobby list and every later partystate are clean too.
 */
void Party_WriteMembers_Hook(int party, int unknown, int firstMember, int targetMember,
                             void* msg) {
    for (int i = 0; i < t5o(PartyMaxMembers); i++) {
        if (!PARTY_MEMBER_USED(party, i)) {
            continue;
        }
        char* member = (char*)PARTY_MEMBER(party, i);
        bool name =
            af_strip_field(member + T5_PartyMemberNameOffset, T5_PartyMemberNameSize);
        bool clan =
            af_strip_field(member + T5_PartyMemberClanOffset, T5_PartyMemberClanSize);
        if (name || clan) {
            // No host_menu_report_client: there is no clientNum in the lobby, and the
            // kill feed only shows in game.
            af_report("a text icon in a party member name");
            printf(T5WARNING "Anti-Freeze: the name came from party member %i.", i);
        }
    }
    Party_WriteMembers_Trampoline(party, unknown, firstMember, targetMember, msg);
}

/**
 * Fails if syscall 904 is missing or refused, which may depend on the setup (unverified
 * for the HEN build). Reads a value of this module back, so a call that returns 0 without
 * reading anything fails too.
 */
static bool af_debug_read_works() {
    uint32_t value = 0;
    return sys_dbg_process_read((uint32_t)&readProbe, &value, sizeof(value)) == 0 &&
           value == readProbe;
}

int anti_freeze_init() {
    t5ni(BG_GetNumWeapons);
    t5ni(Cmd_TokenizeString);
    t5ni(Cmd_TokenizeStringWithLimit);
    t5ni(Cmd_EndTokenizedString);
    t5ni(Sys_GetValue);
    t5ni(game_strtol);
    t5ni(game_atof);
    t5nhi(CL_CGameNeedsServerCommand);
    t5nhi(CL_RelayPacket);
    t5nhi(Netchan_Process);
    t5nhi(AddBaseDrawTextCmd);
    t5nhi(R_AddCmdDrawConsoleText);
    t5nhi(SV_UserinfoChanged);
    t5nhi(SV_GetUserinfo);
    t5nhi(Party_WriteMembers);
    t5nhi(DB_LoadXAssets);
    t5nhi(Dvar_ValueToString);
    t5nhi(Dvar_SetVariant);

    sys_lwmutex_attribute_t attr;
    sys_lwmutex_attribute_initialize(attr);
    sys_lwmutex_attribute_name_set(attr.name, "afCache");
    int res;
    if ((res = sys_lwmutex_create(&cacheMutex, &attr)) != 0) {
        return res;
    }
    // Before the text filter, so its caches are always cleared once it runs.
    if ((res = cs_hook_install(DB_LoadXAssets, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(CL_CGameNeedsServerCommand, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(CL_RelayPacket, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(Netchan_Process, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(Dvar_SetVariant, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    // The text filter reads material pointers and the string dvar check value pointers
    // with sys_dbg_process_read. Without it every icon would fail the check and be
    // stripped, button prompts included, and every string dvar would read as "".
    if (af_debug_read_works()) {
        if ((res = cs_hook_install(AddBaseDrawTextCmd, CS_HOOK_TYPE_CTR)) < 0) {
            return res;
        }
        if ((res = cs_hook_install(R_AddCmdDrawConsoleText, CS_HOOK_TYPE_CTR)) < 0) {
            return res;
        }
        if (af_calibrate_bad_address()) {
            if ((res = cs_hook_install(Dvar_ValueToString, CS_HOOK_TYPE_CTR)) < 0) {
                return res;
            }
        }
    } else {
        printf(
            T5ERROR
            "Anti-Freeze: sys_dbg_process_read failed, text icons and string dvars are "
            "not checked.");
    }
    if ((res = cs_hook_install(SV_UserinfoChanged, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(SV_GetUserinfo, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    if ((res = cs_hook_install(Party_WriteMembers, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    // The chat filter runs from the ClientCommand hook.
    if ((res = client_command_init()) < 0) {
        return res;
    }

    return 0;
}
