#include "region_lock.h"

#include <stdio.h>

#include "defines.h"
#include "offsets.h"

#define PROTOCOL_VERSION 0x440
#define PROTOCOL_VERSION_GERMAN 0xC40

void region_lock_set(bool locked) {
    int version = locked ? PROTOCOL_VERSION_GERMAN : PROTOCOL_VERSION;
    *(volatile int*)T5_NetProtocol_ZM = version;
    printf(T5INFO "Protocol version set to 0x%X.", version);
}

bool region_lock_active() {
    return *(volatile int*)T5_NetProtocol_ZM == PROTOCOL_VERSION_GERMAN;
}
