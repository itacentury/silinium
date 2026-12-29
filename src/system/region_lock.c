#include "region_lock.h"

#include <stdio.h>

#include "defines.h"
#include "offsets.h"
#include "utils.h"

int region_lock_remove() {
    // li r8,0xC40 -> li r8,0x440
    const InstructionPatch patch = {T5_NetProtocol_GermanValue_ZM, 0x39000C40,
                                    0x39000440};
    // As a set of one, which unlike the single patch reports a skip.
    int res = apply_instruction_patch_set(&patch, 1);
    if (res == 1) {
        printf(T5WARNING "The region lock stays on.");
        return 0;
    }
    return res;
}
