#include "region_lock.h"

#include "offsets.h"
#include "utils.h"

int region_lock_remove() {
    // li r8,0xC40 -> li r8,0x440
    const InstructionPatch patch = {T5_NetProtocol_GermanValue_ZM, 0x39000C40,
                                    0x39000440};
    return apply_instruction_patch(&patch, true);
}
