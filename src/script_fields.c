#include "script_fields.h"

#include <stdbool.h>
#include <stddef.h>

#include "cshook.h"
#include "host_menu/host_menu.h"

typedef struct {
    const char* string;
    unsigned int name;
    bool seen;
} ScriptField;

static ScriptField scriptFields[SCRIPT_FIELD_COUNT] = {
    [SCRIPT_FIELD_CAC_INITIALIZED] = {"cac_initialized"},
    [SCRIPT_FIELD_CAC_BODY_TYPE] = {"cac_body_type"},
    [SCRIPT_FIELD_MAX_PLAYER_COUNT] = {"maxPlayerCount"},
#ifdef SILINIUM_DEBUG
    [SCRIPT_FIELD_PERS] = {"pers"},
#endif
};

static ScriptField* find_script_field(unsigned int inst, const char* str) {
    if (inst != SCRIPTINSTANCE_SERVER || !str) {
        return NULL;
    }
    for (int i = 0; i < SCRIPT_FIELD_COUNT; i++) {
        // Whether the compiler lowercases the names before this is unverified.
        if (I_stricmp(str, scriptFields[i].string) == 0) {
            return &scriptFields[i];
        }
    }
    return NULL;
}

unsigned int SL_TransferToCanonicalString_Hook(unsigned int inst,
                                               unsigned int stringValue) {
    // Before the trampoline, while the compiler still holds its ref.
    ScriptField* field = find_script_field(inst, SL_ConvertToString(stringValue, inst));
    unsigned int name = SL_TransferToCanonicalString_Trampoline(inst, stringValue);
    if (field) {
        field->name = name;
        field->seen = true;
    }
    return name;
}

unsigned int script_field_name(ScriptFieldId field) { return scriptFields[field].name; }

void script_fields_on_server_scripts_loaded() {
    // A load that didn't compile a field leaves an id that may name another string now.
    for (int i = 0; i < SCRIPT_FIELD_COUNT; i++) {
        if (!scriptFields[i].seen) {
            scriptFields[i].name = 0;
        }
        scriptFields[i].seen = false;
    }
}

int script_fields_init() {
    t5nmi(FindVariable);
    t5nmi(RemoveVariable);
    t5nmhi(SL_TransferToCanonicalString);
    return cs_hook_install(SL_TransferToCanonicalString, CS_HOOK_TYPE_CTR);
}
