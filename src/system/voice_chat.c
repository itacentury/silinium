#include "voice_chat.h"

#include <stdint.h>
#include <stdio.h>

#include "defines.h"
#include "offsets.h"
#include "t5.h"
#include "utils.h"

/** The flag patches, the popup skip, two per cellVoice stub and the load skip. */
#define VOICE_PATCH_COUNT (2 + 1 + 2 * T5_CellVoice_StubCount + 1)

/**
 * In write order: the flag can no longer be cleared, the menu no longer reports it as a
 * chat restriction, every stub becomes li r3,0 / blr (CELL_OK without touching the out
 * parameters), and only then the init skips the load.
 */
static int build_patches(InstructionPatch* patches) {
    int count = 0;
    patches[count++] = (InstructionPatch){
        t5o(Voice_SetDisabled), isMultiplayer ? 0x3D2001B3 : 0x3D20011E, PPC_BLR};
    patches[count++] = (InstructionPatch){
        t5o(Voice_Init_DisabledStore), isMultiplayer ? 0x9BE69451 : 0x9BE65E89, PPC_NOP};
    patches[count++] = (InstructionPatch){
        t5o(Voice_RestrictedPopupCheck), 0x419AFFA4,
        PPC_B(t5o(Voice_RestrictedPopupCheck), t5o(Voice_RestrictedPopupSkip))};
    count += import_stub_return_zero_patches(t5o(CellVoice_Stubs), T5_CellVoice_StubCount,
                                             t5o(CellVoice_StubOris), &patches[count]);
    patches[count++] = (InstructionPatch){
        t5o(Voice_Init_LoadModule), isMultiplayer ? 0x4BFFA8D1 : 0x4BFFA5F1, PPC_LI_R3_0};
    return count;
}

int voice_chat_remove() {
    if (*(volatile uint8_t*)t5o(Voice_Initialized)) {
        printf(T5WARNING "The voice init already ran, voice chat stays loaded.");
        return 0;
    }
    // The init sets Initialized last, but the stubs resolve as soon as its load returns:
    // patching in between would leave libvoice loaded and feed the rest of the init stubs
    // that don't fill its out parameters. A load still inside the loader is not caught;
    // init_boot() runs before the game's main, so neither happens with Silinium's EBOOT.
    if (resolve_import_stub(t5o(CellVoice_Stubs))) {
        printf(T5WARNING "libvoice is already loaded, voice chat stays loaded.");
        return 0;
    }

    InstructionPatch patches[VOICE_PATCH_COUNT];
    int count = build_patches(patches);
    // All or nothing: a partly applied set would let the init skip the load while a stub
    // still jumps into the missing libvoice.
    int res = apply_instruction_patch_set(patches, count);
    if (res == 1) {
        printf(T5WARNING "Voice chat stays loaded.");
        return 0;
    }
    if (res < 0) {
        return res;
    }
    // After the patches, so a skipped set leaves the game's flag alone; the setter and
    // the init's store can no longer clear it.
    *(volatile uint8_t*)t5o(Voice_Disabled) = 1;
    return 0;
}
