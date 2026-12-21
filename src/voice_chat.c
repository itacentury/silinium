#include "voice_chat.h"

#include <stdint.h>
#include <stdio.h>

#include "defines.h"
#include "offsets.h"
#include "t5.h"
#include "utils.h"

#define PPC_LI_R12_0 0x39800000
// The flag patches, the popup skip, two per cellVoice stub and the load skip.
#define VOICE_PATCH_COUNT (2 + 1 + 2 * T5_CellVoice_StubCount + 1)

// In write order: the flag can no longer be cleared, the menu no longer reports it as a
// chat restriction, every stub becomes li r3,0 / blr (CELL_OK without touching the out
// parameters), and only then the init skips the load.
static int build_patches(InstructionPatch* patches) {
    int count = 0;
    patches[count++] = (InstructionPatch){t5o(Voice_SetDisabled), 0x3D2001B3, PPC_BLR};
    patches[count++] = (InstructionPatch){
        t5o(Voice_Init_DisabledStore), isMultiplayer ? 0x9BE69451 : 0x9BE65E89, PPC_NOP};
    patches[count++] = (InstructionPatch){
        t5o(Voice_RestrictedPopupCheck), 0x419AFFA4,
        PPC_B(t5o(Voice_RestrictedPopupCheck), t5o(Voice_RestrictedPopupSkip))};
    for (int i = 0; i < T5_CellVoice_StubCount; i++) {
        int stub = t5o(CellVoice_Stubs) + i * T5_CellVoice_StubSize;
        patches[count++] = (InstructionPatch){stub + 4, t5o(CellVoice_StubOris), PPC_BLR};
        patches[count++] = (InstructionPatch){stub, PPC_LI_R12_0, PPC_LI_R3_0};
    }
    patches[count++] = (InstructionPatch){
        t5o(Voice_Init_LoadModule), isMultiplayer ? 0x4BFFA8D1 : 0x4BFFA5F1, PPC_LI_R3_0};
    return count;
}

// apply_instruction_patch skips a mismatch on its own, but a partly applied set would
// let the init skip the load while a stub still jumps into the missing libvoice.
static bool patches_match(const InstructionPatch* patches, int count) {
    for (int i = 0; i < count; i++) {
        int current = *(volatile int*)patches[i].address;
        if (current != patches[i].original && current != patches[i].patched) {
            printf(T5WARNING
                   "Voice chat stays loaded: found 0x%08X at 0x%X, expected 0x%08X.",
                   current, patches[i].address, patches[i].original);
            return false;
        }
    }
    return true;
}

int voice_chat_remove() {
    if (*(volatile uint8_t*)t5o(Voice_Initialized)) {
        printf(T5WARNING "The voice init already ran, voice chat stays loaded.");
        return 0;
    }

    InstructionPatch patches[VOICE_PATCH_COUNT];
    int count = build_patches(patches);
    if (!patches_match(patches, count)) {
        return 0;
    }

    *(volatile uint8_t*)t5o(Voice_Disabled) = 1;
    int res;
    for (int i = 0; i < count; i++) {
        if ((res = apply_instruction_patch(&patches[i], true)) < 0) {
            return res;
        }
    }
    return 0;
}
