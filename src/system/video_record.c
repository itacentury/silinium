#include "video_record.h"

#include <stdio.h>

#include "defines.h"
#include "offsets.h"
#include "utils.h"

/** Two per cellRec stub, the load id and the tail call. */
#define VIDEO_RECORD_PATCH_COUNT (2 * T5_CellRec_StubCount + 2)

int video_record_remove() {
    if (resolve_import_stub(T5_CellRec_Stubs)) {
        printf(T5WARNING "cellRec is already loaded, video recording stays loaded.");
        return 0;
    }

    // Stubs first, so nothing can call into the missing library once the load is gone.
    // 0x567390 then returns 0 like a successful load.
    InstructionPatch patches[VIDEO_RECORD_PATCH_COUNT];
    int count = import_stub_return_zero_patches(T5_CellRec_Stubs, T5_CellRec_StubCount,
                                                T5_CellRec_StubOris, patches);
    patches[count++] = (InstructionPatch){T5_Rec_Init_LoadId, 0x38600035, PPC_LI_R3_0};
    patches[count++] = (InstructionPatch){T5_Rec_Init_LoadModule, 0x4BFFE348, PPC_BLR};

    int res = apply_instruction_patch_set(patches, count);
    if (res == 1) {
        printf(T5WARNING "Video recording stays loaded.");
        return 0;
    }
    return res;
}
