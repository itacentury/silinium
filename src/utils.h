#ifndef UTILS_H
#define UTILS_H

#include <cell/cell_fs.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/prx.h>
#include <types.h>

#include "defines.h"

// Fixing the define only to remove the annoying intellisense issue..
#ifdef SYS_MODULE_INFO_SECTION
#undef SYS_MODULE_INFO_SECTION
#define SYS_MODULE_INFO_SECTION \
    __attribute__((section(SYS_MODINFO_SECTION_NAME ", \"a\",@progbits#")))
#endif

int sys_dbg_process_write(uint64_t address, const void* data, size_t size);
/** Returns an error code instead of crashing on unmapped memory. */
int sys_dbg_process_read(uint64_t address, void* data, size_t size);

typedef struct InstructionPatch {
    int address;
    int original;
    int patched;
} InstructionPatch;

/**
 * Writes the patched (apply) or the original instruction, but only over the other one of
 * the two. Anything else at the address (wrong offset, other game version) is left alone
 * and logged.
 *
 * @return the negative sys_dbg_process_write error on a failed write, otherwise 0: a
 *         written, already-applied and skipped patch all return 0, so a < 0 check (t5.c)
 *         only catches failed writes, not skips
 */
int apply_instruction_patch(const InstructionPatch* patch, bool apply);
/**
 * Applies all patches or none: first checks that every address holds its original or
 * patched instruction, for sets where a partly applied state would crash.
 *
 * @return 1 when a mismatch (logged) left everything unwritten, else like
 *         apply_instruction_patch
 */
int apply_instruction_patch_set(const InstructionPatch* patches, int count);
/**
 * Writes 2 * count patches to out that turn count consecutive import stubs into
 * li r3,0 / blr, so callers get 0 (CELL_OK) without the library and out parameters stay
 * unwritten.
 *
 * @param oris the stubs' second word (oris r12,r12,<slot high>)
 * @return 2 * count
 */
int import_stub_return_zero_patches(int firstStub, int count, int oris,
                                    InstructionPatch* out);
/**
 * The function an import stub calls, read from the import slot the stub loads like
 * cs_hook_resolve_import_opd does. The stub itself can't be called from the plugin: it
 * saves r2 into the caller's TOC save slot, so the caller would restore the game's TOC
 * instead of its own.
 *
 * @return NULL if the stub doesn't have the expected form or the import is not resolved
 *         yet (its library is not loaded)
 */
popd32 resolve_import_stub(uint32_t stub);
/** The character after '^' in a color code, as the draw loop reads it ('F': 0x798FD8). */
static inline bool is_color_char(char c) { return (c >= '0' && c <= '9') || c == 'F'; }
size_t get_file_size(char* filePath);
void hex_str_to_padded_hex_str(char* out, char* hexStr);
void hex_str_to_buffer(char* out, char* hexStr, size_t hexLen);
int hex_str_to_int32(char* hexStr, size_t hexLen);
/** The "name" value of a `\key\value\...` userinfo, truncated to size, "" if missing. */
void userinfo_name(const char* info, char* out, size_t size);
/**
 * DDL fields are packed from the lowest bit of each byte up. Reads or writes count bits
 * starting at bit, the first one is the lowest bit of the value.
 */
int ddl_read_bits(const uint8_t* buffer, int bit, int count);
void ddl_write_bits(uint8_t* buffer, int bit, int count, int value);
/**
 * Writes everything, also if cellFsWrite only takes a part.
 *
 * @return 0 or the file system error, CELL_FS_EIO if nothing more could be written
 */
int write_all(int fd, const void* data, uint64_t size);
/** Moves a complete temporary file to path, replacing an existing file. */
CellFsErrno replace_file(const char* tempPath, const char* path);

#endif /* UTILS_H */