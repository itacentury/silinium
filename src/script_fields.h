#ifndef SCRIPT_FIELDS_H
#define SCRIPT_FIELDS_H

/**
 * @file script_fields.h
 * @brief Finds the fields of server script objects by name (MP only).
 *
 * Object fields are keyed by canonical strings, which can't be looked up by name after
 * the load, so the ids are taken from the compile. Scr_BeginLoadScripts clears the
 * canonical strings, so an id is only valid for the load that compiled it.
 */

#include <stdint.h>

#include "defines.h"
#include "offsets.h"
#include "t5.h"

/** Only for the server instance, the child offset differs for the client one. */
#define SERVER_VARIABLE(id)                                                      \
    (*(uint32_t*)(T5_ScrVarGlob + SCRIPTINSTANCE_SERVER * T5_ScrVarGlobStride) + \
     (T5_VariableChildBegin + (id)) * T5_VariableSize)
#define SERVER_VARIABLE_VALUE(id) \
    (*(uint32_t*)(SERVER_VARIABLE(id) + T5_VariableValueOffset))
#define SERVER_VARIABLE_TYPE(id) \
    (*(uint32_t*)(SERVER_VARIABLE(id) + T5_VariableStatusOffset) & T5_VariableTypeMask)

typedef enum {
    SCRIPT_FIELD_CAC_INITIALIZED,
    SCRIPT_FIELD_CAC_BODY_TYPE,
    SCRIPT_FIELD_MAX_PLAYER_COUNT,
#ifdef SILINIUM_DEBUG
    SCRIPT_FIELD_PERS,
#endif
    SCRIPT_FIELD_COUNT
} ScriptFieldId;

t5nd(unsigned int, FindVariable,
     (unsigned int inst, unsigned int parentId, unsigned int name));
t5nd(void, RemoveVariable, (unsigned int inst, unsigned int parentId, unsigned int name));
t5nhd(unsigned int, SL_TransferToCanonicalString,
      (unsigned int inst, unsigned int stringValue));

/** Installs the compile hook, without it no field is found. */
int script_fields_init();

/** Drops the ids of the fields this load didn't compile. */
void script_fields_on_server_scripts_loaded();

/** @return the name for FindVariable, 0 if the current scripts didn't compile it */
unsigned int script_field_name(ScriptFieldId field);

#endif /* SCRIPT_FIELDS_H */
