#include "region_lock.h"

#include <stdio.h>

#include "defines.h"
#include "offsets.h"
#include "utils.h"

#define PROTOCOL_VERSION 0x440
#define PROTOCOL_VERSION_GERMAN 0xC40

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

void region_lock_set(bool locked) {
    int version = locked ? PROTOCOL_VERSION_GERMAN : PROTOCOL_VERSION;
    *(volatile int*)T5_NetProtocol_ZM = version;
    printf(T5INFO "Protocol version set to 0x%X.", version);
}

bool region_lock_active() {
    return *(volatile int*)T5_NetProtocol_ZM == PROTOCOL_VERSION_GERMAN;
}
