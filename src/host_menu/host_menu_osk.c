/**
 * @file host_menu_osk.c
 * @brief The system's on-screen keyboard for zombies.
 *
 * The zombies EBOOT has no UI_OpenKeyboard, so this opens the dialog itself, with the
 * parameters MP's UI_OpenKeyboard (0x56A118) uses. Everything runs in the Menu_PaintAll
 * hook, sysutil callbacks included. How much memory the dialog needs and whether it is
 * free in a match isn't measured; if it can't be opened, only the text input is missing.
 *
 * Not for MP: its sysutil callback (0x565978) passes the events of any dialog on to its
 * own keyboard's handler (0x56A070), so the game would unload this dialog and run its
 * last stored callback (read from the disassembly, not tried).
 */

#include <stdio.h>
#include <string.h>
#include <sys/memory.h>
#include <sys/sys_time.h>
#include <sysutil/sysutil_common.h>
#include <sysutil/sysutil_oskdialog.h>

#include "host_menu_internal.h"

/** The game only registers a callback in slot 0 (0x37A2F8). */
#define OSK_CALLBACK_SLOT 1
#define OSK_TEXT_MAX 32
/**
 * How long a finished dialog may take to unload, as for MP's keyboard. Counts from the
 * first attempt: Menu_PaintAll doesn't run during a map load, which can take longer.
 */
#define OSK_UNLOAD_TIMEOUT_US (2 * 1000 * 1000)

typedef enum OskState { OSK_IDLE, OSK_OPEN, OSK_FINISHED, OSK_UNLOADING } OskState;

static OskState oskState;
/** Time of the first unload attempt, 0 before it. */
static system_time_t oskUnloadSince;
/** The last error of the unload call, so a retry every frame doesn't fill the log. */
static int oskUnloadError;
static KeyboardCallback_t oskCallback;
/** Filled by the unload call, as in the game. */
static char16 oskText[OSK_TEXT_MAX + 1];

static void osk_sysutil_callback(uint64_t status, uint64_t param, void* userdata) {
    if (status == CELL_SYSUTIL_OSKDIALOG_FINISHED && oskState == OSK_OPEN) {
        oskUnloadSince = 0;
        oskUnloadError = CELL_OK;
        oskState = OSK_FINISHED;
    } else if (status == CELL_SYSUTIL_OSKDIALOG_UNLOADED && oskState == OSK_UNLOADING) {
        // Only then: after the time limit a late one could hit a newly opened dialog.
        oskState = OSK_IDLE;
    }
}

bool host_menu_ui_osk_idle() { return oskState == OSK_IDLE; }

/** callback only runs if a text was entered, maxLength is at most OSK_TEXT_MAX. */
static void osk_open(const char16* title, const char16* preset, int maxLength,
                     KeyboardCallback_t callback) {
    static bool registered;
    int res = CELL_OK;
    if (!registered) {
        res = cellSysutilRegisterCallback(OSK_CALLBACK_SLOT, osk_sysutil_callback, NULL);
        registered = res == CELL_OK;
    }
    if (res == CELL_OK) {
        cellOskDialogSetLayoutMode(CELL_OSKDIALOG_LAYOUTMODE_X_ALIGN_CENTER |
                                   CELL_OSKDIALOG_LAYOUTMODE_Y_ALIGN_TOP);
        cellOskDialogSetKeyLayoutOption(CELL_OSKDIALOG_FULLKEY_PANEL);
        const CellOskDialogParam dialog = {
            .allowOskPanelFlg = CELL_OSKDIALOG_PANELMODE_ALPHABET,
            .firstViewPanel = CELL_OSKDIALOG_PANELMODE_ALPHABET,
            .controlPoint = {0, 0},
            .prohibitFlgs = CELL_OSKDIALOG_NO_RETURN,
        };
        const CellOskDialogInputFieldInfo field = {
            .message = (uint16_t*)title,
            .init_text = (uint16_t*)preset,
            .limit_length = maxLength,
        };
        res = cellOskDialogLoadAsync(SYS_MEMORY_CONTAINER_ID_INVALID, &dialog, &field);
    }
    if (res != CELL_OK) {
        printf(T5ERROR "On-screen keyboard not opened (0x%08X).", res);
        show_status("Keyboard could not be opened");
        return;
    }
    oskCallback = callback;
    oskState = OSK_OPEN;
}

/**
 * The dialog stays loaded until its text was fetched, this also unloads it. If that fails
 * the state stays finished, so the next frame tries again.
 */
static void osk_finish() {
    memset(oskText, 0, sizeof(oskText));
    CellOskDialogCallbackReturnParam output = {
        .result = CELL_OSKDIALOG_INPUT_FIELD_RESULT_OK,
        .numCharsResultString = OSK_TEXT_MAX,
        .pResultString = oskText,
    };
    if (!oskUnloadSince) {
        oskUnloadSince = sys_time_get_system_time();
    }
    int res = cellOskDialogUnloadAsync(&output);
    if (res != CELL_OK) {
        if (res != oskUnloadError) {
            printf(T5ERROR "On-screen keyboard not unloaded (0x%08X).", res);
            oskUnloadError = res;
        }
        return;
    }
    oskState = OSK_UNLOADING;
    if (output.result == CELL_OSKDIALOG_INPUT_FIELD_RESULT_OK) {
        oskCallback(0, oskText, OSK_TEXT_MAX);
    }
}

/** Without a limit a dialog that never unloads would keep every later one pending. */
static void osk_check_timeout() {
    if ((oskState != OSK_FINISHED && oskState != OSK_UNLOADING) ||
        sys_time_get_system_time() - oskUnloadSince < OSK_UNLOAD_TIMEOUT_US) {
        return;
    }
    printf(T5WARNING "On-screen keyboard stuck in state %i, treated as closed.",
           oskState);
    if (oskState == OSK_FINISHED) {
        show_status("Keyboard could not be closed");
    }
    oskState = OSK_IDLE;
}

void host_menu_ui_osk_update() {
    if (oskState == OSK_IDLE) {
        return;
    }
    cellSysutilCheckCallback();
    if (oskState == OSK_FINISHED) {
        osk_finish();
    }
    osk_check_timeout();
}
