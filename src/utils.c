#include "utils.h"

#include <cell/cell_fs.h>
#include <stdio.h>
#include <string.h>
#include <sys/process.h>
#include <sys/tty.h>

#include "defines.h"
#include "offsets.h"

#define PPC_ORIS_R12_R12 0x658C0000
#define PPC_LWZ_R12_R12 0x818C0000
#define PPC_LI_R12_0 0x39800000
/**
 * Size of a PRX import stub (li, oris, lwz, std, mflr, std, lwz, lwz, mtctr, bctrl, ld,
 * mtlr, ld, blr).
 */
#define IMPORT_STUB_SIZE 0x38

int sys_dbg_process_write(uint64_t address, const void* data, size_t size) {
    system_call_4(905, sys_process_getpid(), address, size, (uintptr_t)data);
    return_to_user_prog(int);
}

int sys_dbg_process_read(uint64_t address, void* data, size_t size) {
    system_call_4(904, sys_process_getpid(), address, size, (uintptr_t)data);
    return_to_user_prog(int);
}

int apply_instruction_patch(const InstructionPatch* patch, bool apply) {
    int from = apply ? patch->original : patch->patched;
    int to = apply ? patch->patched : patch->original;
    int current = *(int*)patch->address;
    if (current == to) {
        return 0;
    }
    if (current != from) {
        printf(T5WARNING "Skipped patch at 0x%X: found 0x%08X, expected 0x%08X.",
               patch->address, current, from);
        return 0;
    }
    return sys_dbg_process_write(patch->address, &to, 4);
}

int apply_instruction_patch_set(const InstructionPatch* patches, int count) {
    for (int i = 0; i < count; i++) {
        int current = *(volatile int*)patches[i].address;
        if (current != patches[i].original && current != patches[i].patched) {
            printf(T5WARNING "Skipped patch set: found 0x%08X at 0x%X, expected 0x%08X.",
                   current, patches[i].address, patches[i].original);
            return 1;
        }
    }
    int res;
    for (int i = 0; i < count; i++) {
        if ((res = apply_instruction_patch(&patches[i], true)) < 0) {
            return res;
        }
    }
    return 0;
}

int import_stub_return_zero_patches(int firstStub, int count, int oris,
                                    InstructionPatch* out) {
    int written = 0;
    for (int i = 0; i < count; i++) {
        int stub = firstStub + i * IMPORT_STUB_SIZE;
        out[written++] = (InstructionPatch){stub + 4, oris, PPC_BLR};
        out[written++] = (InstructionPatch){stub, PPC_LI_R12_0, PPC_LI_R3_0};
    }
    return written;
}

popd32 resolve_import_stub(uint32_t stub) {
    uint32_t high = *(uint32_t*)(stub + 4);
    uint32_t low = *(uint32_t*)(stub + 8);
    if ((high & 0xFFFF0000) != PPC_ORIS_R12_R12 ||
        (low & 0xFFFF0000) != PPC_LWZ_R12_R12) {
        return NULL;
    }
    popd32 opd = *(popd32*)(((high & 0xFFFF) << 16) + (short)(low & 0xFFFF));
    if (!opd || !opd->function) {
        return NULL;
    }
    return opd;
}

size_t get_file_size(char* filePath) {
    int size = 0;
    CellFsStat fstat;
    CellFsErrno err = cellFsStat(filePath, &fstat);
    if (err != CELL_FS_SUCCEEDED) {
        return err;
    }
    return fstat.st_size;
}

void hex_str_to_padded_hex_str(char* out, char* hexStr) {
    char* outPtr;
    char* tmp = hexStr;

    if (!tmp || !out) {
        return;
    }

    if (tmp[1] == 'x') {
        tmp += 2;
    }

    int hexLen = strlen(tmp);

    if ((hexLen % 2) != 0)  // must be even
    {
        hexLen++;
        out[0] = '0';
        outPtr = &out[1];
    } else {
        outPtr = out;
    }

    strcpy(outPtr, tmp);
}

void hex_str_to_buffer(char* out, char* hexStr, size_t hexLen) {
    if (!out || !hexStr || hexLen < 1) {
        return;
    }

    size_t index = 0;
    while (index < (hexLen * 2)) {
        char c = hexStr[index];
        int value = 0;
        if (c >= '0' && c <= '9') {
            value = (c - '0');
        } else if (c >= 'A' && c <= 'F') {
            value = (10 + (c - 'A'));
        } else if (c >= 'a' && c <= 'f') {
            value = (10 + (c - 'a'));
        } else {
            return;
        }

        out[(index / 2)] += (value << (((index + 1) % 2) * 4));
        index++;
    }
}

int hex_str_to_int32(char* hexStr, size_t hexLen) {
    char out[4];
    memset(out, 0, 4);
    int start = (4 - hexLen);
    if (start < 0) {
        start = 0;
    }

    hex_str_to_buffer((char*)(out + start), hexStr, hexLen);

    return *(int*)(&out);
}

/**
 * key (length chars, not NUL-terminated) equals the lowercase lower, A-Z folded like
 * I_stricmp.
 */
static bool key_equals(const char* key, size_t length, const char* lower) {
    for (size_t i = 0; i < length; i++) {
        char c = key[i];
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
        if (!lower[i] || c != lower[i]) {
            return false;
        }
    }
    return !lower[length];
}

void userinfo_name(const char* info, char* out, size_t size) {
    out[0] = 0;
    while (*info) {
        if (*info == '\\') {
            info++;
        }
        const char* key = info;
        while (*info && *info != '\\') {
            info++;
        }
        bool match = key_equals(key, info - key, "name");
        if (*info) {
            info++;
        }
        size_t length = 0;
        while (*info && *info != '\\') {
            if (match && length < size - 1) {
                out[length++] = *info;
            }
            info++;
        }
        if (match) {
            out[length] = 0;
            return;
        }
    }
}

int ddl_read_bits(const uint8_t* buffer, int bit, int count) {
    int value = 0;
    for (int i = 0; i < count; i++, bit++) {
        value |= ((buffer[bit >> 3] >> (bit & 7)) & 1) << i;
    }
    return value;
}

void ddl_write_bits(uint8_t* buffer, int bit, int count, int value) {
    for (int i = 0; i < count; i++, bit++) {
        uint8_t mask = 1 << (bit & 7);
        if ((value >> i) & 1) {
            buffer[bit >> 3] |= mask;
        } else {
            buffer[bit >> 3] &= ~mask;
        }
    }
}

int write_all(int fd, const void* data, uint64_t size) {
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

CellFsErrno replace_file(const char* tempPath, const char* path) {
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
