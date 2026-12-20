/* SPDX-License-Identifier: Apache-2.0 */

#include <inttypes.h>
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <furnace_hmi/operator_screens.h>
#include <furnace_hmi/operator_theme.h>

#include <furnace_hmi/hmi_fonts.h>
#include <furnace_hmi/hmi_icons.h>
#include <furnace_hmi/support_qr.h>

#include <furnace_hmi/ui_strings.h>

#include "operator_diagnostics.h"

/* Colours are theme roles (operator_theme.h, app/hmi/presentation/theme);
 * never write a colour value here. */
#define OPERATOR_BACKGROUND OPERATOR_THEME_PAGE
#define OPERATOR_DIVIDER operator_color(FURNACE_HMI_COLOR_DIVIDER)
#define OPERATOR_TEXT OPERATOR_THEME_TEXT
#define OPERATOR_MUTED OPERATOR_THEME_MUTED
#define OPERATOR_PLANNED operator_color(FURNACE_HMI_COLOR_GRAPH_PLAN)
#define OPERATOR_COOLING_ESTIMATE operator_color(FURNACE_HMI_COLOR_GRAPH_COOLING_PLAN)
/* WI-A06: a Heating stage's duration before the controller's plan has given it. */
#define OPERATOR_MINUTES_UNKNOWN (-1)
#define OPERATOR_COOLING_DASH 6.0
#define OPERATOR_COOLING_GAP 4.0
#define OPERATOR_RUNNING operator_color(FURNACE_HMI_COLOR_STATE_RUNNING)
#define OPERATOR_PAUSED operator_color(FURNACE_HMI_COLOR_STATE_PAUSED)
#define OPERATOR_MANUAL operator_color(FURNACE_HMI_COLOR_STATE_MANUAL)
#define OPERATOR_IDLE operator_color(FURNACE_HMI_COLOR_STATE_IDLE)
#define OPERATOR_FAULT OPERATOR_THEME_RED
#define OPERATOR_STALE operator_color(FURNACE_HMI_COLOR_STALE_TEXT)
#define OPERATOR_UNAVAILABLE operator_color(FURNACE_HMI_COLOR_STATE_UNAVAILABLE)
#define OPERATOR_BUTTON_MIN_HEIGHT 56
#define OPERATOR_RADIUS 0
#define OPERATOR_SPACE 8
#define OPERATOR_PANEL_PADDING 12
#define OPERATOR_PROGRAM_DELETE_TEXT operator_color(FURNACE_HMI_COLOR_DELETE_TEXT)
/* Graph panel geometry (web programGraph): a caption row inside a 9 px inset,
 * then the plot with a 46 px degree gutter and a 20 px minute gutter. */
#define OPERATOR_GRAPH_INSET 9
#define OPERATOR_GRAPH_LEFT (OPERATOR_GRAPH_INSET + 46)
#define OPERATOR_GRAPH_RIGHT (OPERATOR_GRAPH_INSET + 6)
#define OPERATOR_GRAPH_TOP (OPERATOR_GRAPH_INSET + 36)
#define OPERATOR_GRAPH_BOTTOM (OPERATOR_GRAPH_INSET + 20)
#define OPERATOR_GRAPH_GRID operator_color(FURNACE_HMI_COLOR_GRAPH_GRID)
/* M21-7d: the controller's program limits in effect (furnace_hmi_operator_program_limits_t). */
#define OPERATOR_TARGET_MIN_C(e) ((e)->program_limits.target_min_c)
#define OPERATOR_TARGET_MAX_C(e) ((e)->program_limits.target_max_c)
#define OPERATOR_RATE_MIN(e) ((e)->program_limits.rate_min_tenths)
#define OPERATOR_RATE_MAX(e) ((e)->program_limits.rate_max_tenths)
#define OPERATOR_STAGES_MAX(e) ((e)->program_limits.max_stages)
/* The graphs' upper bound without the controller's limits, and the cooling model's scale (the
 * screens' own estimate, independent of any controller limit). */
#define OPERATOR_GRAPH_DEFAULT_MAX_C 180
/* SETTING_RESULT results (controller interface, Settings). */
#define OPERATOR_SETTING_RESULT_OUT_OF_RANGE 1U
#define OPERATOR_SETTING_RESULT_SESSION_ACTIVE 2U
#define OPERATOR_SETTING_RESULT_BUSY 3U
#define OPERATOR_COOLING_MODEL_SCALE_C 180
/* Touch keyboards: keys fill their row height but never drop below the touch minimum. */
#define OPERATOR_KEY_MIN_HEIGHT 48
/* Numeric keypad panel width: narrower, taller keys instead of wide slabs. */
#define OPERATOR_NUMERIC_KEYPAD_WIDTH 460
/* Names: the controller's 31 code points (PROG-09; REQ-FUN-020), counted by character. */
#define OPERATOR_KEYBOARD_TEXT_LIMIT 31U
#define OPERATOR_DIALOG_WIDTH 430
#define OPERATOR_DIALOG_PADDING 25
#define OPERATOR_DIALOG_GAP 14
#define OPERATOR_DIALOG_BUTTON_HEIGHT 48

/* Text keyboard rows come from the catalogue (one key per UTF-8 character) so
 * a language can bring its own layout; Shift uses the catalogue's upper-case
 * rows rather than an ASCII-only case conversion. */
static const furnace_hmi_ui_string_id_t keyboard_rows[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_NUMBERS,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_TOP,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_MIDDLE,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_BOTTOM,
};
static const furnace_hmi_ui_string_id_t keyboard_shift_rows[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_NUMBERS,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_TOP_SHIFT,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_MIDDLE_SHIFT,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_BOTTOM_SHIFT,
};
/* WI-H10: the Cyrillic (Bulgarian BDS 5237:2006) layout, offered only when the build or the
 * commissioning configuration enables it (CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD, default off). */
static const furnace_hmi_ui_string_id_t keyboard_cyrillic_rows[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_NUMBERS_CYRILLIC,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_TOP_CYRILLIC,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_MIDDLE_CYRILLIC,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_BOTTOM_CYRILLIC,
};
static const furnace_hmi_ui_string_id_t keyboard_cyrillic_shift_rows[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_NUMBERS_CYRILLIC,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_TOP_CYRILLIC_SHIFT,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_MIDDLE_CYRILLIC_SHIFT,
    FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ROW_BOTTOM_CYRILLIC_SHIFT,
};
#if defined(CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD) && CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD
#define OPERATOR_CYRILLIC_KEYBOARD_BUILD true
#else
#define OPERATOR_CYRILLIC_KEYBOARD_BUILD false
#endif

typedef enum {
    OPERATOR_ACTION_HOME = 0,
    OPERATOR_ACTION_MANUAL,
    OPERATOR_ACTION_PROGRAM_EDITOR,
    OPERATOR_ACTION_PROGRAMS,
    OPERATOR_ACTION_PROGRAM_LOADING,
    OPERATOR_ACTION_CONFIRM_START,
    OPERATOR_ACTION_RUNNING,
    OPERATOR_ACTION_PROGRAM_DETAIL,
    OPERATOR_ACTION_PROGRAM_STAGES,
    OPERATOR_ACTION_STAGE_EDITOR,
    OPERATOR_ACTION_DEVICE,
    OPERATOR_ACTION_SETTINGS,
    OPERATOR_ACTION_BACK_PROGRAMS,
    /* WI-H13: Programs > Run history, Refresh, a record opened, its view, a stage row. */
    OPERATOR_ACTION_RUN_HISTORY,
    OPERATOR_ACTION_RUN_HISTORY_REFRESH,
    OPERATOR_ACTION_OPEN_RUN_RECORD,
    OPERATOR_ACTION_RUN_RECORD_VIEW,
    OPERATOR_ACTION_RUN_REUSE,
    OPERATOR_ACTION_RUN_STAGE_ROW,
    OPERATOR_ACTION_BACK_PROGRAM_DETAIL,
    OPERATOR_ACTION_PREVIOUS_PROGRAM_PAGE,
    OPERATOR_ACTION_NEXT_PROGRAM_PAGE,
    OPERATOR_ACTION_PREVIOUS_STAGE_PAGE,
    OPERATOR_ACTION_NEXT_STAGE_PAGE,
    OPERATOR_ACTION_PREVIOUS_STAGE,
    OPERATOR_ACTION_NEXT_STAGE,
    OPERATOR_ACTION_SHOW_NOTICES,
    OPERATOR_ACTION_SHOW_SERVICE,
    OPERATOR_ACTION_SHOW_DELETE,
    OPERATOR_ACTION_SHOW_SAVE,
    OPERATOR_ACTION_SHOW_DISCARD,
    OPERATOR_ACTION_LEAVE_PROGRAM_EDITOR,
    OPERATOR_ACTION_SHOW_RUN_DETAILS,
    OPERATOR_ACTION_ADD_STAGE,
    OPERATOR_ACTION_NEW_DRAFT,
    OPERATOR_ACTION_PAUSE_PREVIEW,
    OPERATOR_ACTION_RESUME_PREVIEW,
    OPERATOR_ACTION_STOP_PREVIEW,
    OPERATOR_ACTION_DECREMENT_TARGET,
    OPERATOR_ACTION_INCREMENT_TARGET,
    OPERATOR_ACTION_DECREMENT_RATE,
    OPERATOR_ACTION_INCREMENT_RATE,
    OPERATOR_ACTION_DECREMENT_DURATION,
    OPERATOR_ACTION_INCREMENT_DURATION,
    OPERATOR_ACTION_SET_DRAFT_HEATING,
    OPERATOR_ACTION_SET_DRAFT_HOLD,
    OPERATOR_ACTION_TOGGLE_FAVOURITE,
    OPERATOR_ACTION_SHOW_GRAPH_VIEW,
    OPERATOR_ACTION_SHOW_SPLIT_VIEW,
    OPERATOR_ACTION_SHOW_VISUAL_VIEW,
    OPERATOR_ACTION_CLOSE_MODAL,
    OPERATOR_ACTION_ACKNOWLEDGE_PREVIEW,
    OPERATOR_ACTION_DELETE_REQUESTED,
    OPERATOR_ACTION_CONFIRM_DISCARD,
    OPERATOR_ACTION_SHOW_RENAME,
    OPERATOR_ACTION_SHOW_STAGE_RENAME,
    OPERATOR_ACTION_CONFIRM_SAVE_ALL,
    OPERATOR_ACTION_SETTINGS_TAB,
    OPERATOR_ACTION_SETTINGS_BRIGHTNESS_SET,
    OPERATOR_ACTION_SETTINGS_BRIGHTNESS_STEP,
    OPERATOR_ACTION_SETTINGS_TOGGLE_MOTION,
    OPERATOR_ACTION_SETTINGS_SHOW_CHOICE,
    OPERATOR_ACTION_SETTINGS_CHOOSE,
    OPERATOR_ACTION_SETTINGS_TOGGLE_TIME_FORMAT,
    OPERATOR_ACTION_SETTINGS_SHOW_CLOCK,
    /* M21-7d: Settings > Programs, the planning reference's keypad. */
    OPERATOR_ACTION_SETTINGS_EDIT_REFERENCE,
    /* WI-H13: Settings > Recording, a stream's interval keypad and its on/off. */
    OPERATOR_ACTION_SETTINGS_EDIT_RECORDING,
    OPERATOR_ACTION_SETTINGS_TOGGLE_RECORDING,
    /* Furnace WI-J12-b: the Recording tab's pages. */
    OPERATOR_ACTION_SETTINGS_RECORDING_PREVIOUS,
    OPERATOR_ACTION_SETTINGS_RECORDING_NEXT,
    OPERATOR_ACTION_SETTINGS_CLOCK_STEP,
    OPERATOR_ACTION_SETTINGS_CLOCK_SET,
    OPERATOR_ACTION_SETTINGS_SHOW_CONNECTION_SETUP,
    OPERATOR_ACTION_SETTINGS_SAVE,
    OPERATOR_ACTION_SETTINGS_DISCARD,
    OPERATOR_ACTION_SETTINGS_UNSAVED_STAY,
    OPERATOR_ACTION_SETTINGS_DISCARD_TO_TAB,
    OPERATOR_ACTION_SETTINGS_SAVE_TO_TAB,
    OPERATOR_ACTION_SETTINGS_SHOW_RESET,
    OPERATOR_ACTION_SETTINGS_RESET_SCOPE,
    OPERATOR_ACTION_SETTINGS_RESET_CONFIRM,
    OPERATOR_ACTION_SETTINGS_SHOW_DELETE_PROGRAMS,
    OPERATOR_ACTION_SETTINGS_DELETE_CONFIRM,
    OPERATOR_ACTION_SETTINGS_SHOW_RESTART_DISPLAY,
    OPERATOR_ACTION_SETTINGS_RESTART_DISPLAY_CONFIRM,
    OPERATOR_ACTION_SETTINGS_ASSESS_RESTART,
    OPERATOR_ACTION_SETTINGS_RESTART_CONFIRM,
    OPERATOR_ACTION_STAGE_EDIT_VALUE,
    OPERATOR_ACTION_SHOW_DELETE_STAGE,
    OPERATOR_ACTION_DELETE_STAGE,
    OPERATOR_ACTION_ADD_STAGE_AFTER,
    OPERATOR_ACTION_EDIT_STAGE_POSITION,
    OPERATOR_ACTION_DEVICE_TAB,
    OPERATOR_ACTION_DEVICE_FILTER,
    OPERATOR_ACTION_DEVICE_PREVIOUS,
    OPERATOR_ACTION_DEVICE_NEXT,
    OPERATOR_ACTION_DEVICE_COMPONENT,
    OPERATOR_ACTION_DEVICE_BACK,
    /* WI-H13-c2: a health section opened from the dashboard (value: the section). */
    OPERATOR_ACTION_HEALTH_SECTION,
    OPERATOR_ACTION_DEVICE_PART_INFO,
    OPERATOR_ACTION_DEVICE_TASK,
    OPERATOR_ACTION_DEVICE_NOTICE,
    OPERATOR_ACTION_DEVICE_INFO,
    OPERATOR_ACTION_DEVICE_HISTORY,
    OPERATOR_ACTION_DEVICE_MAINTENANCE_DONE,
    OPERATOR_ACTION_LOG_FILTER,
    OPERATOR_ACTION_DEVICE_LOG_ALARMS,
    OPERATOR_ACTION_CONTROLLER_LOG_ENTRY,
    OPERATOR_ACTION_HISTORY_REFRESH,
    /* WI-H13-c: the Device log's Filters dialog, Clear, the Summary view and a summarized event. */
    OPERATOR_ACTION_LOG_FILTERS_OPEN,
    OPERATOR_ACTION_LOG_FILTER_CHOOSE,
    OPERATOR_ACTION_LOG_FILTERS_APPLY,
    OPERATOR_ACTION_LOG_FILTERS_CLEAR,
    OPERATOR_ACTION_LOG_SUMMARY,
    OPERATOR_ACTION_LOG_SUMMARY_ENTRY,
    OPERATOR_ACTION_LOG_SUMMARY_SHOW,
    OPERATOR_ACTION_MANUAL_START,
    OPERATOR_ACTION_MANUAL_STOP,
    OPERATOR_ACTION_MANUAL_EXIT,
    OPERATOR_ACTION_MANUAL_NEW,
    OPERATOR_ACTION_MANUAL_PAUSE,
    OPERATOR_ACTION_MANUAL_EDIT_TARGET,
    OPERATOR_ACTION_MANUAL_EDIT_RATE,
    OPERATOR_ACTION_MANUAL_DECREMENT_TARGET,
    OPERATOR_ACTION_MANUAL_INCREMENT_TARGET,
    OPERATOR_ACTION_MANUAL_DECREMENT_RATE,
    OPERATOR_ACTION_MANUAL_INCREMENT_RATE,
    OPERATOR_ACTION_TOGGLE_LIGHT,
    OPERATOR_ACTION_TOGGLE_COOLING,
    OPERATOR_ACTION_RETURN_HOME,
    OPERATOR_ACTION_START_AGAIN,
    /* M21-5c: the Faults dialog, an entry's Acknowledge and Recover (value: the entry), the decision. */
    OPERATOR_ACTION_SHOW_FAULTS,
    OPERATOR_ACTION_FAULT_ACKNOWLEDGE,
    OPERATOR_ACTION_FAULT_RECOVER,
    OPERATOR_ACTION_DECISION_CONTINUE,
    OPERATOR_ACTION_DECISION_STOP,
    /* M21-7b: save again with the acknowledged curing estimate. */
    OPERATOR_ACTION_SAVE_ACKNOWLEDGED,
    /* M21-7b: the proposal panel's Confirm and Cancel, and Cancel of a waiting transaction. */
    OPERATOR_ACTION_PROPOSAL_CONFIRM,
    OPERATOR_ACTION_PROPOSAL_CANCEL,
    OPERATOR_ACTION_START_WAITING_CANCEL,
} operator_action_t;

typedef struct {
    furnace_hmi_ui_string_id_t name;
    furnace_hmi_ui_string_id_t kind;
    int32_t target_c;
    int32_t delta_c_per_minute;
    int32_t duration_minutes;
} operator_stage_fixture_t;


typedef enum {
    OPERATOR_DRAFT_STAGE_HEATING = 0,
    OPERATOR_DRAFT_STAGE_HOLD,
    OPERATOR_DRAFT_STAGE_COOL,
} operator_draft_stage_kind_t;

static operator_draft_stage_kind_t fixture_stage_kind(const operator_stage_fixture_t *stage)
{
    if (stage == NULL || stage->kind == FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HEATING) {
        return OPERATOR_DRAFT_STAGE_HEATING;
    }
    if (stage->kind == FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HOLD) {
        return OPERATOR_DRAFT_STAGE_HOLD;
    }
    return OPERATOR_DRAFT_STAGE_COOL;
}

static lv_color_t stage_kind_color(operator_draft_stage_kind_t kind)
{
    switch (kind) {
    case OPERATOR_DRAFT_STAGE_HEATING:
        return OPERATOR_THEME_HEAT;
    case OPERATOR_DRAFT_STAGE_HOLD:
        return OPERATOR_THEME_HOLD;
    case OPERATOR_DRAFT_STAGE_COOL:
        return OPERATOR_THEME_COOL;
    }
    return OPERATOR_MUTED;
}

/* Faint background of a stage number badge in the kind's colour. */
static furnace_hmi_color_role_t stage_kind_tint(operator_draft_stage_kind_t kind)
{
    return kind == OPERATOR_DRAFT_STAGE_HOLD ? FURNACE_HMI_COLOR_HOLD_TINT
        : kind == OPERATOR_DRAFT_STAGE_COOL ? FURNACE_HMI_COLOR_COOL_GLOW : FURNACE_HMI_COLOR_HEAT_GLOW;
}

static operator_tone_t stage_kind_tone(operator_draft_stage_kind_t kind)
{
    switch (kind) {
    case OPERATOR_DRAFT_STAGE_HEATING:
        return OPERATOR_TONE_HEAT;
    case OPERATOR_DRAFT_STAGE_HOLD:
        return OPERATOR_TONE_HOLD;
    case OPERATOR_DRAFT_STAGE_COOL:
        return OPERATOR_TONE_COOL;
    }
    return OPERATOR_TONE_NEUTRAL;
}

static const char *ui_string(furnace_hmi_ui_string_id_t id);

/* A stored program the operator can open: present, and a delivered library
 * program only while the library is listed. */
static bool program_listed(const furnace_hmi_operator_screens_t *explorer, size_t index)
{
    return explorer != NULL && index < FURNACE_HMI_OPERATOR_MAX_PROGRAMS &&
        explorer->programs[index].present &&
        (!explorer->programs[index].library || explorer->library_count > 0U);
}

static size_t listed_program_count(const furnace_hmi_operator_screens_t *explorer)
{
    size_t count = 0U;
    for (size_t index = 0U; index < FURNACE_HMI_OPERATOR_MAX_PROGRAMS; ++index) {
        count += program_listed(explorer, index) ? 1U : 0U;
    }
    return count;
}

/* Storage index of the n-th listed program, or FURNACE_HMI_OPERATOR_MAX_PROGRAMS. */
static size_t listed_program_at(const furnace_hmi_operator_screens_t *explorer, size_t position)
{
    for (size_t index = 0U; index < FURNACE_HMI_OPERATOR_MAX_PROGRAMS; ++index) {
        if (program_listed(explorer, index) && position-- == 0U) {
            return index;
        }
    }
    return FURNACE_HMI_OPERATOR_MAX_PROGRAMS;
}

/* The selected program; while the editor is open, the program it was made from, as it was then
 * (M21-7b review: a listing that changes meanwhile changes nothing in the draft). */
static const furnace_hmi_operator_program_t *selected_program_entry(const furnace_hmi_operator_screens_t *explorer)
{
    if (explorer->program_editor_active && explorer->editor_base_valid) {
        return &explorer->editor_base;
    }
    return &explorer->programs[explorer->selected_program % FURNACE_HMI_OPERATOR_MAX_PROGRAMS];
}

static bool run_was_stopped(const furnace_hmi_operator_screens_t *explorer);

/*
 * The controller holds the screens on Running: it reports navigation as not
 * permitted (interface: Lifecycle; a faulted run included). Not where no
 * controller reports it (the UI lab's own containment applies there).
 */
static bool navigation_locked(const furnace_hmi_dashboard_state_t *state)
{
    return state != NULL && state->navigation_permitted.validity != FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE &&
           !state->navigation_permitted.value && state->mode != FURNACE_HMI_MACHINE_MODE_IDLE;
}

/*
 * The running screen the controller holds: Manual for a controller Manual
 * session (the UX baseline, M21-5b), Running otherwise. The UI lab's simulated
 * Manual scenario keeps Running.
 */
static furnace_hmi_operator_page_t held_page(const furnace_hmi_operator_screens_t *explorer)
{
    return (!explorer->simulated_responses && explorer->state != NULL &&
            explorer->state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL)
               ? FURNACE_HMI_OPERATOR_PAGE_MANUAL
               : FURNACE_HMI_OPERATOR_PAGE_RUNNING;
}

static void copy_text_bounded(char *destination, size_t capacity, const char *source)
{
    if (destination == NULL || capacity == 0U) {
        return;
    }
    const char *value = source == NULL ? "" : source;
    size_t length = strlen(value);
    if (length >= capacity) {
        length = capacity - 1U;
        /* Never cut a UTF-8 character: back up over its continuation bytes. */
        while (length > 0U && ((unsigned char)value[length] & 0xC0U) == 0x80U) {
            length--;
        }
    }
    memcpy(destination, value, length);
    destination[length] = 0;
}

static const char *program_name_text(
    const furnace_hmi_operator_screens_t *explorer,
    size_t index
)
{
    if (explorer == NULL || index >= FURNACE_HMI_OPERATOR_MAX_PROGRAMS) {
        return "";
    }
    if (explorer->program_name_overrides[index][0] != 0) {
        return explorer->program_name_overrides[index];
    }
    if (explorer->programs[index].name[0] != 0) {
        return explorer->programs[index].name;
    }
    return explorer->programs[index].library
        ? ui_string((furnace_hmi_ui_string_id_t)explorer->programs[index].name_string) : "";
}

static bool program_is_favourite(
    const furnace_hmi_operator_screens_t *explorer,
    uint8_t program_index
)
{
    if (explorer == NULL) {
        return false;
    }
    for (size_t index = 0; index < explorer->favourite_count; ++index) {
        if (explorer->quick_launch_favourites[index] == program_index) {
            return true;
        }
    }
    return false;
}

static void record_recent_program(furnace_hmi_operator_screens_t *explorer, uint8_t program_index)
{
    if (explorer == NULL || !program_listed(explorer, program_index)) {
        return;
    }
    uint8_t values[FURNACE_HMI_OPERATOR_MAX_RECENT_PROGRAMS];
    size_t count = 0U;
    values[count++] = program_index;
    for (size_t index = 0; index < explorer->recent_count &&
                           count < FURNACE_HMI_OPERATOR_MAX_RECENT_PROGRAMS; ++index) {
        if (explorer->quick_launch_recent[index] != program_index) {
            values[count++] = explorer->quick_launch_recent[index];
        }
    }
    memcpy(explorer->quick_launch_recent, values, count);
    explorer->recent_count = (uint8_t)count;
}

static bool toggle_program_favourite(
    furnace_hmi_operator_screens_t *explorer,
    uint8_t program_index
)
{
    if (explorer == NULL || !program_listed(explorer, program_index)) {
        return false;
    }
    for (size_t index = 0; index < explorer->favourite_count; ++index) {
        if (explorer->quick_launch_favourites[index] == program_index) {
            for (size_t move = index + 1U; move < explorer->favourite_count; ++move) {
                explorer->quick_launch_favourites[move - 1U] = explorer->quick_launch_favourites[move];
            }
            explorer->favourite_count--;
            return true;
        }
    }
    if (explorer->favourite_count >= FURNACE_HMI_OPERATOR_MAX_QUICK_LAUNCH_ITEMS) {
        return false;
    }
    explorer->quick_launch_favourites[explorer->favourite_count++] = program_index;
    return true;
}

static operator_stage_fixture_t program_stage(const furnace_hmi_operator_screens_t *explorer, size_t index);
static size_t program_authored_stage_count(const furnace_hmi_operator_program_t *program);
static int32_t reference_start_c(const furnace_hmi_operator_screens_t *explorer, int32_t otherwise);
static void format_decicelsius(int32_t decicelsius, char *buffer, size_t capacity);
static void post_request(furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_request_kind_t kind);
static void format_keyboard_value(char *buffer, size_t capacity, int32_t value, bool rate_tenths);
static bool rebuild_page_keeping_modal(furnace_hmi_operator_screens_t *explorer);
static void manual_within_limits(furnace_hmi_operator_screens_t *explorer);

static void program_check_reset(furnace_hmi_operator_screens_t *explorer);
static void drop_fill(furnace_hmi_operator_screens_t *explorer);

static void clear_staged_session(furnace_hmi_operator_screens_t *explorer)
{
    memset(explorer->staged_valid, 0, sizeof(explorer->staged_valid));
    memset(explorer->staged_name_valid, 0, sizeof(explorer->staged_name_valid));
    memset(explorer->staged_names, 0, sizeof(explorer->staged_names));
    explorer->staged_program = UINT8_MAX;
    explorer->staged_stage_count = 0U;
    explorer->staged_session_active = false;
    explorer->program_editor_active = false;
    explorer->program_editor_new = false;
    explorer->program_editor_dirty = false;
    explorer->program_editor_name[0] = '\0';
    explorer->editor_base_valid = false;
    program_check_reset(explorer);
}

static void store_selected_stage_draft(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->selected_stage >= FURNACE_HMI_OPERATOR_MAX_STAGES) {
        return;
    }
    const uint8_t index = explorer->selected_stage;
    explorer->staged_targets[index] = explorer->draft_target_c;
    explorer->staged_rates[index] = explorer->draft_rate_tenths_c_per_minute;
    explorer->staged_durations[index] = explorer->draft_duration_minutes;
    explorer->staged_kinds[index] = explorer->draft_stage_kind;
    explorer->staged_program = explorer->selected_program;
    explorer->staged_valid[index] = true;
}

static void load_stage_draft(furnace_hmi_operator_screens_t *explorer, uint8_t index)
{
    const operator_stage_fixture_t stage = program_stage(explorer, index);
    if (index != explorer->selected_stage) {
        drop_fill(explorer); /* WI-A06: a fill and its note are the stage's that asked (review D1, D4) */
    }
    explorer->selected_stage = index;
    if (explorer->staged_valid[index]) {
        explorer->draft_target_c = explorer->staged_targets[index];
        explorer->draft_rate_tenths_c_per_minute = explorer->staged_rates[index];
        explorer->draft_duration_minutes = explorer->staged_durations[index];
        explorer->draft_stage_kind = explorer->staged_kinds[index];
    } else {
        explorer->draft_target_c = stage.target_c;
        explorer->draft_rate_tenths_c_per_minute = stage.delta_c_per_minute;
        explorer->draft_duration_minutes = stage.duration_minutes;
        explorer->draft_stage_kind = (uint8_t)fixture_stage_kind(&stage);
    }
    /* Cooling is controller-owned and is never an authored stage. Normalize
     * legacy fixture/draft data before it reaches the editor. */
    if (explorer->draft_stage_kind == OPERATOR_DRAFT_STAGE_COOL) {
        explorer->draft_stage_kind = OPERATOR_DRAFT_STAGE_HEATING;
        explorer->draft_rate_tenths_c_per_minute = 10;
    }
}


/* One source for summaries, nodes and stage cards: the stored stage, or the
 * open edit session's copy of it. Nothing here reaches the controller until
 * the operator saves the program. */
static int32_t planned_minutes(const furnace_hmi_operator_screens_t *explorer, size_t index);

static operator_stage_fixture_t program_stage(const furnace_hmi_operator_screens_t *explorer, size_t index)
{
    const furnace_hmi_operator_program_t *program = selected_program_entry(explorer);
    size_t count = program_authored_stage_count(program);
    if (explorer->staged_session_active &&
        explorer->staged_program == explorer->selected_program &&
        explorer->staged_stage_count > 0U) {
        count = explorer->staged_stage_count;
    }
    operator_stage_fixture_t stage = {
        FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HEATING, FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HEATING, 120, 10, 1
    };
    if (count == 0U) {
        return stage;
    }
    if (index >= count) { index = count - 1U; }
    if (index < program->stage_count) {
        const furnace_hmi_operator_program_stage_t *stored = &program->stages[index];
        stage.kind = stored->kind == FURNACE_HMI_OPERATOR_STAGE_HOLD
            ? FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HOLD : FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HEATING;
        stage.name = stage.kind;
        stage.target_c = stored->target_c;
        stage.delta_c_per_minute = stored->rate_tenths_c_per_minute;
        /* A Hold's duration is the operator's; a Heating stage's is the controller's plan of the
         * draft shown, unknown until it comes (WI-A06 slice 3: no duration math in the HMI). */
        stage.duration_minutes = stored->kind == FURNACE_HMI_OPERATOR_STAGE_HOLD ? stored->minutes
                                                                                : planned_minutes(explorer, index);
    }
    if (explorer->staged_program == explorer->selected_program &&
        index < FURNACE_HMI_OPERATOR_MAX_STAGES && explorer->staged_valid[index]) {
        stage.target_c = explorer->staged_targets[index];
        stage.delta_c_per_minute = explorer->staged_rates[index];
        stage.duration_minutes = explorer->staged_durations[index];
        stage.kind = explorer->staged_kinds[index] == OPERATOR_DRAFT_STAGE_HOLD ? FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HOLD :
            FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HEATING;
        stage.name = stage.kind;
    }
    return stage;
}

static const char *stage_name_text(
    const furnace_hmi_operator_screens_t *explorer,
    size_t index
)
{
    if (explorer != NULL && index < FURNACE_HMI_OPERATOR_MAX_STAGES &&
        explorer->staged_program == explorer->selected_program &&
        explorer->staged_name_valid[index]) {
        return explorer->staged_names[index];
    }
    const operator_stage_fixture_t stage = program_stage(explorer, index);
    return ui_string(stage.name);
}
static int32_t program_curing_minutes(const furnace_hmi_operator_program_t *program)
{
    /* The controller's planning estimate, never one from an assumed start temperature (PROG-14). */
    if (program != NULL && program->curing_estimate_s > 0U) {
        return (int32_t)((program->curing_estimate_s + 59U) / 60U);
    }
    int64_t minutes = 0;
    for (size_t index = 0U; program != NULL && index < program->stage_count; ++index) {
        minutes += program->stages[index].minutes > 0 ? program->stages[index].minutes : 0;
    }
    return minutes > INT32_MAX ? INT32_MAX : (int32_t)minutes;
}

/* Highest target (30 C for a program without stages). */
static int32_t program_peak_c(const furnace_hmi_operator_program_t *program)
{
    int32_t peak = 30;
    for (size_t index = 0U; program != NULL && index < program->stage_count; ++index) {
        if (program->stages[index].target_c > peak) { peak = program->stages[index].target_c; }
    }
    return peak;
}

static const char *program_duration(const furnace_hmi_operator_program_t *program)
{
    static char text[32];
    snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES),
             (long)program_curing_minutes(program));
    return text;
}

/* The maximum without its unit, for the Max. temp fact whose label carries the unit. */
static const char *program_maximum_number(const furnace_hmi_operator_program_t *program)
{
    static char text[16];
    snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER),
             (long)program_peak_c(program));
    return text;
}

static const char *program_maximum(const furnace_hmi_operator_program_t *program)
{
    static char text[32];
    snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_C),
             (long)program_peak_c(program));
    return text;
}

static size_t program_authored_stage_count(const furnace_hmi_operator_program_t *program)
{
    return program != NULL ? program->stage_count : 0U;
}

static size_t editor_stage_count(const furnace_hmi_operator_screens_t *explorer)
{
    if (explorer != NULL && explorer->program_editor_active &&
        explorer->staged_program == explorer->selected_program) {
        return explorer->staged_stage_count;
    }
    return program_authored_stage_count(selected_program_entry(explorer));
}

/* ---- Stage editor session (web stageSession) -------------------------------
 * Opening the stage editor copies every stage of the program into the staged
 * arrays and snapshots them. Edits, moves, inserts and deletes work on that
 * copy; Discard restores the snapshot and Save keeps it. Nothing here reaches
 * the controller: a saved program remains a local draft until submitted. */

typedef struct {
    int32_t target;
    int32_t rate;
    int32_t duration;
    uint8_t kind;
    bool valid;
    bool name_valid;
    char name[FURNACE_HMI_OPERATOR_NAME_CAPACITY];
} operator_stage_slot_t;

static operator_stage_slot_t stage_slot_get(const furnace_hmi_operator_screens_t *explorer, size_t index)
{
    operator_stage_slot_t slot;
    slot.target = explorer->staged_targets[index];
    slot.rate = explorer->staged_rates[index];
    slot.duration = explorer->staged_durations[index];
    slot.kind = explorer->staged_kinds[index];
    slot.valid = explorer->staged_valid[index];
    slot.name_valid = explorer->staged_name_valid[index];
    memcpy(slot.name, explorer->staged_names[index], sizeof(slot.name));
    return slot;
}

static void stage_slot_set(furnace_hmi_operator_screens_t *explorer, size_t index,
                           const operator_stage_slot_t *slot)
{
    explorer->staged_targets[index] = slot->target;
    explorer->staged_rates[index] = slot->rate;
    explorer->staged_durations[index] = slot->duration;
    explorer->staged_kinds[index] = slot->kind;
    explorer->staged_valid[index] = slot->valid;
    explorer->staged_name_valid[index] = slot->name_valid;
    memcpy(explorer->staged_names[index], slot->name, sizeof(slot->name));
}

static void stage_set_take(const furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_stage_set_t *set)
{
    memcpy(set->targets, explorer->staged_targets, sizeof(set->targets));
    memcpy(set->rates, explorer->staged_rates, sizeof(set->rates));
    memcpy(set->durations, explorer->staged_durations, sizeof(set->durations));
    memcpy(set->kinds, explorer->staged_kinds, sizeof(set->kinds));
    memcpy(set->valid, explorer->staged_valid, sizeof(set->valid));
    memcpy(set->name_valid, explorer->staged_name_valid, sizeof(set->name_valid));
    memcpy(set->names, explorer->staged_names, sizeof(set->names));
    set->program = explorer->staged_program;
    set->count = explorer->staged_stage_count;
    set->active = explorer->staged_session_active;
}

static void stage_set_restore(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_operator_stage_set_t *set)
{
    memcpy(explorer->staged_targets, set->targets, sizeof(set->targets));
    memcpy(explorer->staged_rates, set->rates, sizeof(set->rates));
    memcpy(explorer->staged_durations, set->durations, sizeof(set->durations));
    memcpy(explorer->staged_kinds, set->kinds, sizeof(set->kinds));
    memcpy(explorer->staged_valid, set->valid, sizeof(set->valid));
    memcpy(explorer->staged_name_valid, set->name_valid, sizeof(set->name_valid));
    memcpy(explorer->staged_names, set->names, sizeof(set->names));
    explorer->staged_program = set->program;
    explorer->staged_stage_count = set->count;
    explorer->staged_session_active = set->active;
}

/* Whether the stages differ from the session's starting point. */
static bool stage_set_changed(const furnace_hmi_operator_screens_t *explorer, const furnace_hmi_operator_stage_set_t *set)
{
    if (explorer->staged_stage_count != set->count) {
        return true;
    }
    for (size_t index = 0U; index < set->count; ++index) {
        if (explorer->staged_targets[index] != set->targets[index] ||
            explorer->staged_rates[index] != set->rates[index] ||
            /* A Heating duration is the controller's plan (WI-A06), not the operator's. */
            (explorer->staged_kinds[index] == OPERATOR_DRAFT_STAGE_HOLD &&
             explorer->staged_durations[index] != set->durations[index]) ||
            explorer->staged_kinds[index] != set->kinds[index]) {
            return true;
        }
    }
    return false;
}

/* Number of stages the editor works on for the selected program. */
static size_t stage_session_count(const furnace_hmi_operator_screens_t *explorer)
{
    size_t count = program_authored_stage_count(selected_program_entry(explorer));
    if (explorer->staged_session_active && explorer->staged_program == explorer->selected_program &&
        explorer->staged_stage_count > 0U) {
        count = explorer->staged_stage_count;
    }
    return count > FURNACE_HMI_OPERATOR_MAX_STAGES ? FURNACE_HMI_OPERATOR_MAX_STAGES : count;
}

static int32_t stage_start_temperature(const furnace_hmi_operator_screens_t *explorer, size_t index)
{
    return index == 0U ? reference_start_c(explorer, explorer->staged_targets[0])
                       : explorer->staged_targets[index - 1U];
}

/* Web inheritTargets: a Hold shows the temperature it holds, the previous target. A Heating
 * stage's duration is the controller's plan (WI-A06): the next check gives it. */
static void stage_session_reflow(furnace_hmi_operator_screens_t *explorer)
{
    for (size_t index = 0U; index < explorer->staged_stage_count; ++index) {
        if (explorer->staged_kinds[index] == OPERATOR_DRAFT_STAGE_HOLD) {
            explorer->staged_targets[index] = stage_start_temperature(explorer, index);
        }
    }
}

/* Fold the open draft into the session, reflow, and reload the draft. */
static void stage_session_sync(furnace_hmi_operator_screens_t *explorer)
{
    store_selected_stage_draft(explorer);
    stage_session_reflow(explorer);
    load_stage_draft(explorer, explorer->selected_stage);
}

static void begin_stage_session(furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_page_t origin)
{
    explorer->stage_editor_origin =
        origin == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR ? FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES : origin;
    stage_set_take(explorer, &explorer->stage_backup);
    const size_t count = stage_session_count(explorer);
    store_selected_stage_draft(explorer);
    for (size_t index = 0U; index < count; ++index) {
        if (!explorer->staged_valid[index]) {
            const operator_stage_fixture_t stage = program_stage(explorer, index);
            explorer->staged_targets[index] = stage.target_c;
            explorer->staged_rates[index] = stage.delta_c_per_minute;
            explorer->staged_durations[index] = stage.duration_minutes;
            explorer->staged_kinds[index] = fixture_stage_kind(&stage) == OPERATOR_DRAFT_STAGE_HOLD
                ? (uint8_t)OPERATOR_DRAFT_STAGE_HOLD : (uint8_t)OPERATOR_DRAFT_STAGE_HEATING;
            explorer->staged_valid[index] = true;
        }
    }
    explorer->staged_program = explorer->selected_program;
    explorer->staged_stage_count = (uint8_t)count;
    explorer->staged_session_active = true;
    stage_session_reflow(explorer);
    stage_set_take(explorer, &explorer->stage_baseline);
    explorer->stage_session_open = true;
    load_stage_draft(explorer, explorer->selected_stage);
}

static void stage_session_move(furnace_hmi_operator_screens_t *explorer, size_t to)
{
    store_selected_stage_draft(explorer);
    const size_t count = explorer->staged_stage_count;
    const size_t from = explorer->selected_stage;
    if (count == 0U || from >= count) {
        return;
    }
    if (to >= count) {
        to = count - 1U;
    }
    if (to != from) {
        drop_fill(explorer); /* WI-A06: the stages move under a fill's index (review D1) */
        const operator_stage_slot_t moving = stage_slot_get(explorer, from);
        if (from < to) {
            for (size_t index = from; index < to; ++index) {
                const operator_stage_slot_t slot = stage_slot_get(explorer, index + 1U);
                stage_slot_set(explorer, index, &slot);
            }
        }
        else {
            for (size_t index = from; index > to; --index) {
                const operator_stage_slot_t slot = stage_slot_get(explorer, index - 1U);
                stage_slot_set(explorer, index, &slot);
            }
        }
        stage_slot_set(explorer, to, &moving);
        explorer->selected_stage = (uint8_t)to;
    }
    stage_session_reflow(explorer);
    load_stage_draft(explorer, explorer->selected_stage);
}

/* Web addStageAfter: a heating stage 20 C above the current target at 1 C/min. */
static void stage_session_add_after(furnace_hmi_operator_screens_t *explorer)
{
    store_selected_stage_draft(explorer);
    const size_t count = explorer->staged_stage_count;
    if (count >= OPERATOR_STAGES_MAX(explorer) || explorer->selected_stage >= count) {
        return;
    }
    const size_t at = (size_t)explorer->selected_stage + 1U;
    for (size_t index = count; index > at; --index) {
        const operator_stage_slot_t slot = stage_slot_get(explorer, index - 1U);
        stage_slot_set(explorer, index, &slot);
    }
    const int32_t start = explorer->staged_targets[explorer->selected_stage];
    const int32_t target = start + 20 > OPERATOR_TARGET_MAX_C(explorer)
        ? OPERATOR_TARGET_MAX_C(explorer) : start + 20;
    operator_stage_slot_t slot;
    memset(&slot, 0, sizeof(slot));
    slot.target = target;
    slot.rate = 10;
    slot.duration = OPERATOR_MINUTES_UNKNOWN; /* the controller's plan gives it (WI-A06) */
    slot.kind = (uint8_t)OPERATOR_DRAFT_STAGE_HEATING;
    slot.valid = true;
    stage_slot_set(explorer, at, &slot);
    explorer->staged_stage_count = (uint8_t)(count + 1U);
    drop_fill(explorer); /* WI-A06: the stages after it move under a fill's index (review D1) */
    explorer->selected_stage = (uint8_t)at;
    stage_session_reflow(explorer);
    load_stage_draft(explorer, explorer->selected_stage);
}

static void stage_session_delete(furnace_hmi_operator_screens_t *explorer)
{
    store_selected_stage_draft(explorer);
    const size_t count = explorer->staged_stage_count;
    if (count < 2U || explorer->selected_stage >= count) {
        return;
    }
    drop_fill(explorer); /* WI-A06: another stage takes this place (review D1) */
    for (size_t index = explorer->selected_stage; index + 1U < count; ++index) {
        const operator_stage_slot_t slot = stage_slot_get(explorer, index + 1U);
        stage_slot_set(explorer, index, &slot);
    }
    explorer->staged_valid[count - 1U] = false;
    explorer->staged_name_valid[count - 1U] = false;
    explorer->staged_stage_count = (uint8_t)(count - 1U);
    if (explorer->selected_stage >= explorer->staged_stage_count) {
        explorer->selected_stage = (uint8_t)(explorer->staged_stage_count - 1U);
    }
    stage_session_reflow(explorer);
    load_stage_draft(explorer, explorer->selected_stage);
}

/* ---- M21-7d and WI-A06: the controller's limits, and its check of the editors' draft ----------
 * The editors keep only the field ranges the controller reported (CAPABILITIES). Everything
 * else is the controller's answer to PROGRAM_CHECK (furnace core/program): the draft's first
 * error, its curing estimate, the Heating durations of its plan, and the rate for a typed
 * Heating duration. The labs' simulated controller answers the same; a check stores nothing, and
 * the controller validates every save anyway. */

/* The planning reference in whole degrees (nearest); without one, `otherwise`: no assumed
 * temperature is invented (interface, PROG-14). */
static int32_t reference_start_c(const furnace_hmi_operator_screens_t *explorer, int32_t otherwise)
{
    if (!explorer->planning_reference.known) {
        return otherwise;
    }
    const int64_t d = explorer->planning_reference.decicelsius;
    return (int32_t)((d + (d >= 0 ? 5 : -5)) / 10);
}

/* The editors and Manual are offered only with the controller's limits and reference. */
static bool editing_offered(const furnace_hmi_operator_screens_t *explorer)
{
    return explorer->program_limits.known && explorer->planning_reference.known;
}

static bool text_is_blank(const char *text);

/*
 * A stored program is shown with its plan: Program detail or Program stages, nothing edited
 * (WI-A06 slice 3, owner 2026-12-03: its graph and Heating durations come from the controller's
 * check when it opens).
 */
static bool stored_program_shown(const furnace_hmi_operator_screens_t *explorer)
{
    return !explorer->program_editor_active && !explorer->stage_session_open &&
           (explorer->page == FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL ||
            explorer->page == FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES) &&
           program_authored_stage_count(selected_program_entry(explorer)) > 0U;
}

/* A draft is checked: the program editor's, the stage dialog's, or a stored program shown. */
static bool editing_draft_shown(const furnace_hmi_operator_screens_t *explorer)
{
    return explorer->program_editor_active || explorer->stage_session_open || stored_program_shown(explorer);
}

/* The name the draft is checked with: the program editor's as typed, else the stored program's. */
static const char *editing_name(const furnace_hmi_operator_screens_t *explorer)
{
    return explorer->program_editor_active ? explorer->program_editor_name
                                           : program_name_text(explorer, explorer->selected_program);
}

/* The draft as the controller checks it. A blank name is the editor's own error and is sent
 * empty (not checked), so the stages are still checked: the controller reports the name first. */
static void editing_draft(const furnace_hmi_operator_screens_t *explorer, furnace_hmi_program_draft_t *draft)
{
    (void)memset(draft, 0, sizeof(*draft));
    const char *name = editing_name(explorer);
    if (!text_is_blank(name)) {
        copy_text_bounded(draft->name, sizeof(draft->name), name);
    }
    size_t count = explorer->stage_session_open ? stage_session_count(explorer) : editor_stage_count(explorer);
    count = count > FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES ? FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES : count;
    draft->stage_count = (uint8_t)count;
    for (size_t index = 0U; index < count; ++index) {
        const operator_stage_fixture_t stage = program_stage(explorer, index);
        furnace_hmi_program_check_stage_t *out = &draft->stages[index];
        if (fixture_stage_kind(&stage) == OPERATOR_DRAFT_STAGE_HOLD) {
            out->kind = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_STAGE_HOLD;
            out->duration_minutes = stage.duration_minutes > 0 ? (uint32_t)stage.duration_minutes : 0U;
        }
        else {
            out->kind = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING;
            out->target_decicelsius = stage.target_c * 10;
            out->rate_decicelsius_per_min = stage.delta_c_per_minute;
        }
    }
    draft->fill_stage = explorer->fill_stage;
    draft->fill_minutes = explorer->fill_stage == FURNACE_HMI_PROGRAM_CHECK_NO_FILL ? 0U : explorer->fill_minutes;
}

/* The check's answer when it is of the draft shown; NULL while that draft is not yet checked. */
static const furnace_hmi_program_check_answer_t *current_answer(const furnace_hmi_operator_screens_t *explorer)
{
    if (!explorer->check_draft_valid || explorer->check_untaken || !explorer->check_current ||
        explorer->check.state != (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED || !explorer->check.answer_known ||
        explorer->check.answer.number != explorer->check.asked) {
        return NULL;
    }
    return &explorer->check.answer;
}

static int32_t minutes_of_seconds(uint32_t seconds);

/* A Heating stage's planned minutes from the answer of the draft shown; unknown without one. */
static int32_t planned_minutes(const furnace_hmi_operator_screens_t *explorer, size_t index)
{
    const furnace_hmi_program_check_answer_t *a = editing_draft_shown(explorer) ? current_answer(explorer) : NULL;
    if (a == NULL || index >= a->plan_count) {
        return OPERATOR_MINUTES_UNKNOWN;
    }
    const uint32_t from = index == 0U ? 0U : a->plan[index - 1U].end_s;
    const uint32_t end = a->plan[index].end_s;
    return minutes_of_seconds(end > from ? end - from : 0U);
}

/* A stage of the draft not yet copied into the session is copied as it is shown. */
static void stage_shown_stage(furnace_hmi_operator_screens_t *explorer, size_t index)
{
    if (index >= FURNACE_HMI_OPERATOR_MAX_STAGES || explorer->staged_valid[index] ||
        !explorer->staged_session_active || explorer->staged_program != explorer->selected_program) {
        return;
    }
    const operator_stage_fixture_t stage = program_stage(explorer, index);
    explorer->staged_targets[index] = stage.target_c;
    explorer->staged_rates[index] = stage.delta_c_per_minute;
    explorer->staged_durations[index] = stage.duration_minutes;
    explorer->staged_kinds[index] = (uint8_t)fixture_stage_kind(&stage);
    explorer->staged_valid[index] = true;
}

/* A stage of the open session (or the stage dialog's draft) takes a value from the answer. */
static void set_stage_minutes(furnace_hmi_operator_screens_t *explorer, size_t index, int32_t minutes)
{
    stage_shown_stage(explorer, index);
    if (index < FURNACE_HMI_OPERATOR_MAX_STAGES && explorer->staged_valid[index]) {
        explorer->staged_durations[index] = minutes;
    }
    if (explorer->stage_session_open && index == explorer->selected_stage) {
        explorer->draft_duration_minutes = minutes;
    }
}

static void set_stage_rate(furnace_hmi_operator_screens_t *explorer, size_t index, int32_t rate)
{
    stage_shown_stage(explorer, index);
    if (index < FURNACE_HMI_OPERATOR_MAX_STAGES && explorer->staged_valid[index]) {
        explorer->staged_rates[index] = rate;
    }
    if (explorer->stage_session_open && index == explorer->selected_stage) {
        explorer->draft_rate_tenths_c_per_minute = rate;
    }
}

static int32_t minutes_of_seconds(uint32_t seconds)
{
    return (int32_t)((seconds + 59U) / 60U);
}

/* The rate fill the controller answered (owner 2026-12-02): an exact rate, or the closer of the
 * two nearest (equally close: the slower, HMI-A06-FILL-TIE), applied with a note saying so. */
static void apply_fill(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_program_check_answer_t *a)
{
    const uint8_t stage = explorer->check_draft.fill_stage;
    const uint32_t wanted_s = explorer->check_draft.fill_minutes * 60U;
    explorer->fill_note[0] = '\0';
    if ((a->fill_result == (uint8_t)FURNACE_HMI_PROGRAM_FILL_EXACT ||
         a->fill_result == (uint8_t)FURNACE_HMI_PROGRAM_FILL_NEAREST) &&
        a->fill_option_count > 0U && a->fill_option_count <= 2U) {
        const furnace_hmi_program_rate_option_t *chosen = &a->fill_options[0];
        if (a->fill_option_count == 2U) {
            const furnace_hmi_program_rate_option_t *other = &a->fill_options[1];
            const uint32_t d0 = chosen->stage_s > wanted_s ? chosen->stage_s - wanted_s : wanted_s - chosen->stage_s;
            const uint32_t d1 = other->stage_s > wanted_s ? other->stage_s - wanted_s : wanted_s - other->stage_s;
            if (d1 < d0 || (d1 == d0 && other->rate_decicelsius_per_min < chosen->rate_decicelsius_per_min)) {
                chosen = other;
            }
        }
        set_stage_rate(explorer, stage, chosen->rate_decicelsius_per_min);
        set_stage_minutes(explorer, stage, minutes_of_seconds(chosen->stage_s));
        if (a->fill_result == (uint8_t)FURNACE_HMI_PROGRAM_FILL_NEAREST) {
            char rate[24];
            format_decicelsius(chosen->rate_decicelsius_per_min, rate, sizeof(rate));
            (void)snprintf(explorer->fill_note, sizeof(explorer->fill_note),
                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_FILL_NEAREST_FORMAT),
                           (long)explorer->check_draft.fill_minutes, rate,
                           (long)minutes_of_seconds(chosen->stage_s));
        }
        return;
    }
    copy_text_bounded(explorer->fill_note, sizeof(explorer->fill_note),
                      ui_string(a->fill_result == (uint8_t)FURNACE_HMI_PROGRAM_FILL_NO_RISE
                                    ? FURNACE_HMI_UI_STRING_UI_LAB_STAGE_FILL_NO_RISE
                                    : FURNACE_HMI_UI_STRING_UI_LAB_STAGE_FILL_UNAVAILABLE));
}

/* Take what the current answer gives the draft: the Heating durations of its plan and a rate
 * fill. True when that changed the draft (a fill), which is then checked again. */
static bool apply_check(furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_program_check_answer_t *a = current_answer(explorer);
    if (a == NULL) {
        return false;
    }
    const furnace_hmi_program_draft_t *draft = &explorer->check_draft;
    for (size_t index = 0U; index < draft->stage_count && index < a->plan_count; ++index) {
        if (draft->stages[index].kind == (uint8_t)FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING) {
            const uint32_t from = index == 0U ? 0U : a->plan[index - 1U].end_s;
            const uint32_t end = a->plan[index].end_s;
            set_stage_minutes(explorer, index, minutes_of_seconds(end > from ? end - from : 0U));
        }
    }
    if (draft->fill_stage == FURNACE_HMI_PROGRAM_CHECK_NO_FILL || draft->fill_stage != explorer->fill_stage) {
        return false;
    }
    apply_fill(explorer, a);
    explorer->fill_stage = FURNACE_HMI_PROGRAM_CHECK_NO_FILL;
    explorer->fill_minutes = 0U;
    return true;
}

/* Hand the draft shown to the check when it changed (before the editors are drawn). With the
 * labs' checker the answer comes at once, and a fill it applied is checked again. */
static void program_check_refresh(furnace_hmi_operator_screens_t *explorer)
{
    if (!editing_draft_shown(explorer)) {
        return;
    }
    for (size_t pass = 0U; pass < 3U; ++pass) {
        furnace_hmi_program_draft_t draft;
        editing_draft(explorer, &draft);
        if (explorer->check_draft_valid && memcmp(&draft, &explorer->check_draft, sizeof(draft)) == 0) {
            /* Checked already: what the answer gives is shown (also on a stage copied since). */
            if (!apply_check(explorer)) {
                return;
            }
            continue;
        }
        explorer->check_draft = draft;
        explorer->check_draft_valid = true;
        if (explorer->program_checker == NULL) {
            explorer->check_untaken = true;
            explorer->check_current = false;
            return;
        }
        explorer->check_number++;
        explorer->check.asked = explorer->check_number;
        explorer->check.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED;
        explorer->check.answer_known = true;
        explorer->program_checker(explorer->program_checker_context, &draft, &explorer->program_limits,
                                  &explorer->planning_reference, explorer->check_number, &explorer->check.answer);
        explorer->check_untaken = false;
        explorer->check_current = true;
        if (!apply_check(explorer)) {
            return;
        }
    }
}

/* A typed Heating duration (the selected stage's): the controller's check finds its rate. */
static void request_fill(furnace_hmi_operator_screens_t *explorer, int32_t minutes)
{
    explorer->draft_duration_minutes = minutes < 1 ? 1 : minutes;
    explorer->fill_stage = explorer->selected_stage;
    explorer->fill_minutes = (uint32_t)explorer->draft_duration_minutes;
    explorer->fill_note[0] = '\0';
}

/* A fill not yet answered, and the note of one, go when the operator changes the stages: the
 * answer would otherwise overwrite what the operator chose, or land on another stage. */
static void drop_fill(furnace_hmi_operator_screens_t *explorer)
{
    explorer->fill_stage = FURNACE_HMI_PROGRAM_CHECK_NO_FILL;
    explorer->fill_minutes = 0U;
    explorer->fill_note[0] = '\0';
}

/* Forget the check of a draft no longer edited. */
static void program_check_reset(furnace_hmi_operator_screens_t *explorer)
{
    explorer->check_draft_valid = false;
    explorer->check_untaken = false;
    explorer->check_current = false;
    explorer->fill_stage = FURNACE_HMI_PROGRAM_CHECK_NO_FILL;
    explorer->fill_minutes = 0U;
    explorer->fill_note[0] = '\0';
}

/* The controller's error as the editors' text; false when it is not one the editor shows (the
 * stage dialog leaves the name to the program editor). Ranges are the controller's limits. */
static bool check_error_text(const furnace_hmi_operator_screens_t *explorer,
                             const furnace_hmi_program_check_answer_t *a, bool editor, char *buffer,
                             size_t capacity)
{
    const furnace_hmi_operator_program_limits_t *limits = &explorer->program_limits;
    const unsigned int stage = a->error_stage == FURNACE_HMI_PROGRAM_CHECK_NO_STAGE ? 0U
                                                                                   : (unsigned int)a->error_stage + 1U;
    const long hours = (long)(limits->curing_max_minutes / 60);
    const long minutes = (long)(limits->curing_max_minutes % 60);
    const uint8_t reason = a->error_reason;
    char low[24];
    char high[24];

    switch (a->error_field) {
    case FURNACE_HMI_PROGRAM_FIELD_NAME:
        if (!editor) {
            return false;
        }
        if (reason == FURNACE_HMI_PROGRAM_REASON_EMPTY || reason == FURNACE_HMI_PROGRAM_REASON_BLANK) {
            copy_text_bounded(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_NAME));
        }
        else if (reason == FURNACE_HMI_PROGRAM_REASON_TOO_LONG || reason == FURNACE_HMI_PROGRAM_REASON_EXCEEDS_LIMIT ||
                 reason == FURNACE_HMI_PROGRAM_REASON_EXCEEDS_CAPACITY) {
            (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_NAME_LONG_FORMAT),
                           (unsigned int)limits->name_max_code_points);
        }
        else {
            copy_text_bounded(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_NAME_CHARACTERS));
        }
        return true;
    case FURNACE_HMI_PROGRAM_FIELD_STAGE_COUNT:
        if (reason == FURNACE_HMI_PROGRAM_REASON_EMPTY) {
            copy_text_bounded(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_NO_STAGES));
        }
        else {
            (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_STAGES),
                           (unsigned int)limits->max_stages);
        }
        return true;
    case FURNACE_HMI_PROGRAM_FIELD_STAGE_KIND:
        (void)snprintf(buffer, capacity,
                       ui_string(reason == FURNACE_HMI_PROGRAM_REASON_NO_PRECEDING_HEATING
                                     ? FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_HOLD_FIRST_FORMAT
                                     : FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_KIND_FORMAT),
                       stage);
        return true;
    case FURNACE_HMI_PROGRAM_FIELD_TARGET:
        if (reason == FURNACE_HMI_PROGRAM_REASON_NOT_INCREASING) {
            (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_START_FORMAT), stage);
        }
        else {
            (void)snprintf(buffer, capacity,
                           ui_string(editor ? FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_TARGET_FORMAT
                                            : FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_TARGET_FORMAT),
                           stage, (long)limits->target_min_c, (long)limits->target_max_c);
        }
        return true;
    case FURNACE_HMI_PROGRAM_FIELD_RATE:
        format_decicelsius(limits->rate_min_tenths, low, sizeof(low));
        format_decicelsius(limits->rate_max_tenths, high, sizeof(high));
        (void)snprintf(buffer, capacity,
                       ui_string(editor ? FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_RATE_FORMAT
                                        : FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_RATE_FORMAT),
                       stage, low, high);
        return true;
    case FURNACE_HMI_PROGRAM_FIELD_HOLD_DURATION:
        if (reason == FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM) {
            (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_HOLD_LONG_FORMAT),
                           stage, hours, minutes);
        }
        else {
            (void)snprintf(buffer, capacity,
                           ui_string(editor ? FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_DURATION_FORMAT
                                            : FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_DURATION_FORMAT),
                           stage);
        }
        return true;
    case FURNACE_HMI_PROGRAM_FIELD_CURING_DURATION:
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_TOTAL_FORMAT), hours,
                       minutes);
        return true;
    default:
        copy_text_bounded(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_NOT_ACCEPTED));
        return true;
    }
}

/*
 * What the editors say of the draft: true with its error (Save is then refused), else false with
 * the fill note, the curing estimate, or where the check stands (owner 2026-12-02: while it is
 * pending or unanswered the editors stay usable and say that what they show is not yet checked).
 */
static bool program_check_note(const furnace_hmi_operator_screens_t *explorer, bool editor, char *buffer,
                               size_t capacity)
{
    buffer[0] = '\0';
    if (editor && text_is_blank(editing_name(explorer))) {
        copy_text_bounded(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_NAME));
        return true;
    }
    const furnace_hmi_program_check_answer_t *a = current_answer(explorer);
    if (a == NULL) {
        furnace_hmi_ui_string_id_t state = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECKING;
        if (!explorer->check_untaken && explorer->check_current) {
            if (explorer->check.state == (uint8_t)FURNACE_HMI_PROGRAM_CHECK_UNANSWERED) {
                state = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECK_UNANSWERED;
            }
            else if (explorer->check.state == (uint8_t)FURNACE_HMI_PROGRAM_CHECK_REFUSED) {
                state = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECK_REFUSED;
            }
        }
        copy_text_bounded(buffer, capacity, ui_string(state));
        return false;
    }
    if (!a->valid && check_error_text(explorer, a, editor, buffer, capacity)) {
        return true;
    }
    if (!editor && explorer->fill_note[0] != '\0') {
        copy_text_bounded(buffer, capacity, explorer->fill_note);
        return false;
    }
    const uint32_t minutes = (a->curing_estimate_s + 59U) / 60U;
    char estimate[32];
    (void)snprintf(estimate, sizeof(estimate), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_HOURS_MINUTES_LONG_FORMAT),
                   (int)(minutes / 60U), (int)(minutes % 60U));
    (void)snprintf(buffer, capacity,
                   ui_string(a->exceeds_recommended ? FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ESTIMATE_LONG_FORMAT
                                                    : FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ESTIMATE_FORMAT),
                   estimate);
    return false;
}

/* Web stageErrors: the stage dialog's note; true when it is an error of the stages. */
static bool stage_session_error(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity)
{
    return program_check_note(explorer, false, buffer, capacity);
}

/* Leave the dialog for the page it was opened from; `keep` saves the session. */
static bool rebuild_page(furnace_hmi_operator_screens_t *explorer);
static void clear_modal(furnace_hmi_operator_screens_t *explorer);

static void close_stage_session(furnace_hmi_operator_screens_t *explorer, bool keep)
{
    clear_modal(explorer);
    if (keep) {
        stage_session_sync(explorer);
        /* A fill not yet answered goes with the dialog (WI-A06); the stage keeps its rate, and the
         * duration typed is not its planned one (review D3). */
        if (explorer->fill_stage < FURNACE_HMI_OPERATOR_MAX_STAGES && explorer->staged_valid[explorer->fill_stage] &&
            explorer->staged_kinds[explorer->fill_stage] != OPERATOR_DRAFT_STAGE_HOLD) {
            explorer->staged_durations[explorer->fill_stage] = OPERATOR_MINUTES_UNKNOWN;
        }
        if (explorer->program_editor_active && stage_set_changed(explorer, &explorer->stage_baseline)) {
            explorer->program_editor_dirty = true;
        }
    }
    else {
        stage_set_restore(explorer, &explorer->stage_backup);
    }
    drop_fill(explorer);
    explorer->stage_session_open = false;
    if (!explorer->program_editor_active) {
        /* No draft is edited any more: a late answer is of nothing shown (review D2). */
        program_check_reset(explorer);
    }
    explorer->page = explorer->stage_editor_origin;
    (void)rebuild_page(explorer);
}

static int32_t program_cooling_minutes(const furnace_hmi_operator_program_t *program)
{
    const int32_t maximum = program_peak_c(program);
    const int32_t delta = maximum > 30 ? maximum - 30 : 0;
    const int32_t estimate = (delta * 5 + 5) / 6;
    return estimate < 20 ? 20 : estimate;
}

static const char *program_cooling(const furnace_hmi_operator_program_t *program)
{
    static char text[32];
    snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES),
             (long)program_cooling_minutes(program));
    return text;
}

static const char *program_total(const furnace_hmi_operator_program_t *program)
{
    static char text[32];
    snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES),
             (long)(program_curing_minutes(program) + program_cooling_minutes(program)));
    return text;
}

static void prepare_program_preview(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_operator_program_t *program)
{
    furnace_hmi_dashboard_state_initialize(&explorer->preview_graph_state);
    explorer->preview_graph_state.availability = FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    const size_t authored = program_authored_stage_count(program);
    explorer->preview_graph_state.graph_sample_count = authored + 2U;
    explorer->preview_graph_state.graph_samples[0].planned_temperature_c =
        reference_start_c(explorer, authored > 0U ? program_stage(explorer, 0U).target_c : 30);
    uint32_t minutes = 0;
    for (size_t i = 0; i < authored; ++i) {
        operator_stage_fixture_t stage = program_stage(explorer, i);
        minutes += stage.duration_minutes > 0 ? (uint32_t)stage.duration_minutes : 0U;
        explorer->preview_graph_state.graph_samples[i + 1U].elapsed_seconds = minutes * 60U;
        explorer->preview_graph_state.graph_samples[i + 1U].planned_temperature_c = stage.target_c;
    }
    /* A preview shows only the start of automatic cooling (at most a quarter
     * of the curing time) so the authored stages keep most of the width. The
     * segment follows the estimated cooling slope toward 30 C. */
    const uint32_t cooling = (uint32_t)program_cooling_minutes(program);
    uint32_t shown = minutes / 4U;
    if (shown < 1U) { shown = 1U; }
    if (shown > cooling) { shown = cooling; }
    const int32_t cooling_from = explorer->preview_graph_state.graph_samples[authored].planned_temperature_c;
    minutes += shown;
    explorer->preview_graph_state.graph_samples[authored + 1U].elapsed_seconds = minutes * 60U;
    explorer->preview_graph_state.graph_samples[authored + 1U].planned_temperature_c =
        cooling_from + (int32_t)(((int64_t)30 - cooling_from) * (int64_t)shown / (int64_t)cooling);
    explorer->trajectory_uses_program_preview = true;
    explorer->preview_graph_state.graph_samples[authored + 1U].planned_cooling = true;
    explorer->trajectory_domain_initialized = false;
}

static const char *ui_string(furnace_hmi_ui_string_id_t id)
{
    const char *text = furnace_hmi_ui_string(id);
    return text == NULL ? "" : text;
}

/* Decimal separator of the selected language (one character). */
static char decimal_separator(void)
{
    const char *separator = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECIMAL_SEPARATOR);
    return separator[0] != '\0' ? separator[0] : '.';
}

/* Fill a catalogue pattern such as "{weekday} {day} {month} {year}": each
 * {name} takes the value of that name, so a language can reorder the parts.
 * Unknown names are dropped; the output is always terminated. */
static void format_pattern(char *buffer, size_t capacity, const char *pattern,
                           const char *const *names, const char *const *values, size_t count)
{
    if (buffer == NULL || capacity == 0U) {
        return;
    }
    size_t used = 0U;
    const char *at = pattern != NULL ? pattern : "";
    while (*at != '\0' && used + 1U < capacity) {
        const char *close = *at == '{' ? strchr(at, '}') : NULL;
        if (close == NULL) {
            buffer[used++] = *at++;
            continue;
        }
        const size_t length = (size_t)(close - at - 1);
        for (size_t index = 0U; index < count; ++index) {
            if (strlen(names[index]) == length && strncmp(at + 1, names[index], length) == 0) {
                const size_t value_length = strlen(values[index]);
                if (used + value_length < capacity) {
                    memcpy(buffer + used, values[index], value_length);
                    used += value_length;
                }
                break;
            }
        }
        at = close + 1;
    }
    buffer[used] = '\0';
}

static void format_clock_time(char *buffer, size_t capacity, const furnace_hmi_operator_clock_t *clock,
                              bool twenty_four_hour);




static void remove_scroll(lv_obj_t *object)
{
    if (object == NULL) {
        return;
    }
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(object, LV_SCROLLBAR_MODE_OFF);
}

static lv_obj_t *create_label(
    lv_obj_t *parent,
    const char *text,
    const lv_font_t *font,
    lv_color_t color
)
{
    lv_obj_t *label = lv_label_create(parent);
    if (label == NULL) {
        return NULL;
    }
    lv_label_set_text(label, text == NULL ? "" : text);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN);
    lv_obj_remove_flag(label, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    return label;
}

static lv_obj_t *create_panel(lv_obj_t *parent, bool raised)
{
    lv_obj_t *panel = lv_obj_create(parent);
    if (panel == NULL) {
        return NULL;
    }
    /* Raised panels are information tiles; everything else is a flat panel. */
    if (raised) {
        operator_theme_info_tile(panel);
    }
    else {
        operator_theme_panel(panel);
    }
    lv_obj_set_style_pad_all(panel, OPERATOR_PANEL_PADDING, LV_PART_MAIN);
    lv_obj_set_style_pad_row(panel, OPERATOR_SPACE, LV_PART_MAIN);
    remove_scroll(panel);
    return panel;
}

static lv_obj_t *create_transparent_container(lv_obj_t *parent)
{
    lv_obj_t *container = lv_obj_create(parent);
    if (container == NULL) {
        return NULL;
    }
    lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(container, 0, LV_PART_MAIN);
    remove_scroll(container);
    return container;
}

/* Quick launch entry (web .quick-launch button): 14 px, 6/10 px padding, a
 * long program name wraps to a second line inside the 48 px tile. */
static void style_quick_item(lv_obj_t *button)
{
    lv_obj_set_style_pad_ver(button, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(button, 10, LV_PART_MAIN);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != NULL && lv_obj_check_type(label, &lv_label_class)) {
        lv_obj_set_style_text_font(label, &furnace_hmi_font_regular_14, LV_PART_MAIN);
        lv_obj_set_width(label, lv_pct(100));
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_center(label);
    }
}

/* Width of one bottom-navigation tab. Rails and the Home Quick launch column
 * use it so their edges line up with the tabs below (web: (100% - 24px) / 4). */
static int32_t nav_column_width(const furnace_hmi_operator_screens_t *explorer)
{
    const int32_t width = lv_obj_get_content_width(explorer->root);
    return width > 3 * OPERATOR_SPACE ? (width - 3 * OPERATOR_SPACE) / 4 : width;
}

static bool state_is_current(const furnace_hmi_dashboard_state_t *state)
{
    return state != NULL && state->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
}

static lv_color_t state_color(const furnace_hmi_dashboard_state_t *state)
{
    if (state == NULL || state->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE) {
        return OPERATOR_UNAVAILABLE;
    }
    if (state->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE) {
        return OPERATOR_STALE;
    }
    if (state->run_state == FURNACE_HMI_RUN_STATE_FAULT) {
        return OPERATOR_FAULT;
    }
    if (state->run_state == FURNACE_HMI_RUN_STATE_PAUSED) {
        return OPERATOR_PAUSED;
    }
    if (state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL &&
        state->run_state == FURNACE_HMI_RUN_STATE_RUNNING) {
        return OPERATOR_MANUAL;
    }
    if (state->run_state == FURNACE_HMI_RUN_STATE_RUNNING) {
        return OPERATOR_RUNNING;
    }
    return OPERATOR_IDLE;
}

static const char *state_text(const furnace_hmi_dashboard_state_t *state)
{
    if (state == NULL || state->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE) {
        return ui_string(FURNACE_HMI_UI_STRING_STATE_UNAVAILABLE_BADGE);
    }
    if (state->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE) {
        return ui_string(FURNACE_HMI_UI_STRING_STATE_STALE_BADGE);
    }
    if (state->run_state == FURNACE_HMI_RUN_STATE_FAULT) {
        return ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_FAULT);
    }
    if (state->awaiting_decision) {
        return ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_AWAITING_DECISION);
    }
    if (state->run_state == FURNACE_HMI_RUN_STATE_PAUSED) {
        return ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_PAUSED);
    }
    if (state->run_state == FURNACE_HMI_RUN_STATE_COMPLETE) {
        /* Still cooling is not complete (M21-2b review). */
        return ui_string(state->run_phase == FURNACE_HMI_RUN_PHASE_COOLING
                             ? FURNACE_HMI_UI_STRING_UI_LAB_AUTOMATIC_COOLING
                             : FURNACE_HMI_UI_STRING_UI_LAB_COOLING_COMPLETE);
    }
    if (state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL &&
        state->run_state == FURNACE_HMI_RUN_STATE_RUNNING) {
        return ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_MANUAL);
    }
    if (state->run_state == FURNACE_HMI_RUN_STATE_RUNNING) {
        return ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_RUNNING);
    }
    return ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_IDLE);
}


static void format_observation_value(
    char *buffer,
    size_t capacity,
    const furnace_hmi_i32_value_t *value,
    furnace_hmi_ui_string_id_t format_id
)
{
    if (value == NULL || value->validity == FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE) {
        (void)snprintf(buffer, capacity, "%s", ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
    }
    else if (value->validity == FURNACE_HMI_VALUE_VALIDITY_STALE) {
        (void)snprintf(buffer, capacity, "%s", ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_STALE_VALUE));
    }
    else if (format_id == FURNACE_HMI_UI_STRING_DASHBOARD_FAN_FORMAT && value->value >= 1000) {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAN_THOUSANDS_FORMAT),
                       (long)(value->value / 1000),
                       (long)(value->value % 1000), ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNIT_RPM));
    }
    else {
        (void)snprintf(buffer, capacity, ui_string(format_id), (long)value->value);
    }
}

static void format_remaining(
    char *buffer,
    size_t capacity,
    const furnace_hmi_i32_value_t *value
)
{
    if (value == NULL || value->validity != FURNACE_HMI_VALUE_VALIDITY_CURRENT ||
        value->value < 0) {
        (void)snprintf(buffer, capacity, "%s", ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
        return;
    }
    (void)snprintf(
        buffer,
        capacity,
        ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_DURATION_FORMAT),
        value->value / 3600,
        (value->value / 60) % 60
    );
}

static void action_callback(lv_event_t *event);
static bool rebuild_page(furnace_hmi_operator_screens_t *explorer);
static bool update_manual_prediction(furnace_hmi_operator_screens_t *explorer);
static bool update_manual_run_state(furnace_hmi_operator_screens_t *explorer);
static void manual_value_changed(furnace_hmi_operator_screens_t *explorer);
static bool settings_show_message(
    furnace_hmi_operator_screens_t *explorer,
    const char *title_text,
    const char *detail_text
);

static uint8_t nav_destination_for_page(furnace_hmi_operator_page_t page)
{
    switch (page) {
    case FURNACE_HMI_OPERATOR_PAGE_MANUAL:
        return 0U;
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_LOADING:
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAMS:
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL:
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES:
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR:
    case FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR:
    case FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY:
    case FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD:
        return 1U;
    case FURNACE_HMI_OPERATOR_PAGE_DEVICE:
        return 2U;
    case FURNACE_HMI_OPERATOR_PAGE_SETTINGS:
        return 3U;
    case FURNACE_HMI_OPERATOR_PAGE_HOME:
    case FURNACE_HMI_OPERATOR_PAGE_RUNNING:
    case FURNACE_HMI_OPERATOR_PAGE_COUNT:
        return 0U;
    }
    return 0U;
}

/* Bottom navigation: label and icon of each destination. */
static const furnace_hmi_ui_string_id_t nav_texts[] = {
    FURNACE_HMI_UI_STRING_DASHBOARD_HOME,
    FURNACE_HMI_UI_STRING_DASHBOARD_PROGRAMS,
    FURNACE_HMI_UI_STRING_DASHBOARD_DEVICE,
    FURNACE_HMI_UI_STRING_DASHBOARD_SETTINGS,
};

static void configure_nav_button(lv_obj_t *button, bool active)
{
    if (button == NULL) {
        return;
    }
    operator_theme_button(button, active ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET, OPERATOR_EDGE_TOP);
}

static void update_nav_selection(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->nav == NULL) {
        return;
    }
    const uint8_t selected = nav_destination_for_page(explorer->page);
    for (uint8_t index = 0U; index < 4U; ++index) {
        configure_nav_button(lv_obj_get_child(explorer->nav, index), index == selected);
    }
}

/* A row declares which side its tiles carry their edge on: the side facing
 * away from where the row sits (bottom action rows up, left rails right). The
 * mark is an LVGL user flag, so it costs no storage and dies with the row. */
static void mark_edge_row(lv_obj_t *row, operator_edge_t edge)
{
    if (row == NULL) {
        return;
    }
    lv_obj_add_flag(row, edge == OPERATOR_EDGE_TOP ? LV_OBJ_FLAG_USER_1
                       : edge == OPERATOR_EDGE_RIGHT ? LV_OBJ_FLAG_USER_2
                       : edge == OPERATOR_EDGE_LEFT ? LV_OBJ_FLAG_USER_3 : 0);
}

static operator_edge_t edge_for_parent(const lv_obj_t *button)
{
    const lv_obj_t *row = lv_obj_get_parent(button);
    if (row != NULL && lv_obj_has_flag(row, LV_OBJ_FLAG_USER_1)) {
        return OPERATOR_EDGE_TOP;
    }
    if (row != NULL && lv_obj_has_flag(row, LV_OBJ_FLAG_USER_2)) {
        return OPERATOR_EDGE_RIGHT;
    }
    if (row != NULL && lv_obj_has_flag(row, LV_OBJ_FLAG_USER_3)) {
        return OPERATOR_EDGE_LEFT;
    }
    return OPERATOR_EDGE_BOTTOM;
}

/* Geometry shared by every tile; call after the label exists so the tone
 * also colours it. */
static void configure_button(lv_obj_t *button, operator_tone_t tone)
{
    lv_obj_set_style_pad_all(button, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_min_height(button, 48, LV_PART_MAIN);
    lv_obj_set_height(button, 48);
    lv_obj_set_width(button, 0);
    remove_scroll(button);
    operator_theme_button(button, tone, edge_for_parent(button));
}

static furnace_hmi_operator_screens_t *action_owner(lv_event_t *event)
{
    const furnace_hmi_operator_action_slot_t *slot = lv_event_get_user_data(event);
    return slot == NULL ? NULL : slot->explorer;
}

typedef enum {
    OPERATOR_ICON_START = 0,  /**< Icon before the label. */
    OPERATOR_ICON_END,        /**< Icon after the label. */
    OPERATOR_ICON_ONLY,       /**< Icon replaces the label (label kept, hidden). */
} operator_icon_place_t;

#define OPERATOR_ICON_SIZE 20
#define OPERATOR_ICON_ONLY_SIZE 22
#define OPERATOR_RAIL_ICON_SIZE 18

/* The label stays child 0 so existing label lookups hold; the icon is appended
 * and a reversed row puts it before the label when it leads. */
static bool add_button_icon(
    lv_obj_t *button,
    furnace_hmi_icon_t icon,
    operator_icon_place_t place,
    int32_t size
)
{
    const lv_image_dsc_t *source = furnace_hmi_icon_image(icon, size);
    if (button == NULL || source == NULL) {
        return false;
    }
    lv_obj_t *image = lv_image_create(button);
    if (image == NULL) {
        return false;
    }
    lv_image_set_src(image, source);
    lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    /* A8 icons draw in the recolour colour: follow the tile's text colour. */
    lv_obj_set_style_image_recolor(image, lv_obj_get_style_text_color(button, LV_PART_MAIN),
                                   LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_image_recolor(image, OPERATOR_THEME_DIM,
                                   (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_DISABLED);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != NULL && !lv_obj_check_type(label, &lv_label_class)) {
        label = NULL;
    }
    if (place == OPERATOR_ICON_ONLY && label != NULL) {
        lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_flex_flow(button, place == OPERATOR_ICON_START ? LV_FLEX_FLOW_ROW_REVERSE : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(button, OPERATOR_SPACE, LV_PART_MAIN);
    return true;
}

typedef struct {
    furnace_hmi_ui_string_id_t text;
    furnace_hmi_icon_t icon;
    operator_icon_place_t place;
} operator_button_icon_t;

/* Mirrors BUTTON_ICONS in the web demo: the same labels carry the same icons. */
static const operator_button_icon_t button_icons[] = {
    { FURNACE_HMI_UI_STRING_UI_LAB_BACK, FURNACE_HMI_ICON_ARROW_LEFT, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_BACK, FURNACE_HMI_ICON_ARROW_LEFT, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_PREVIOUS, FURNACE_HMI_ICON_CHEVRON_LEFT, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_NEXT, FURNACE_HMI_ICON_CHEVRON_RIGHT, OPERATOR_ICON_END },
    { FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_MORE, FURNACE_HMI_ICON_CHEVRON_RIGHT, OPERATOR_ICON_END },
    { FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM, FURNACE_HMI_ICON_PENCIL, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_EDIT_STAGES, FURNACE_HMI_ICON_PENCIL, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT, FURNACE_HMI_ICON_TRASH, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_NEW_DRAFT, FURNACE_HMI_ICON_PLUS, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY, FURNACE_HMI_ICON_HISTORY, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_RUN_TRACE, FURNACE_HMI_ICON_CHART, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGES, FURNACE_HMI_ICON_LIST, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_VIEW_STAGES, FURNACE_HMI_ICON_LIST, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_PART_INFO, FURNACE_HMI_ICON_INFO, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM, FURNACE_HMI_ICON_PLAY, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_START_PREVIEW, FURNACE_HMI_ICON_PLAY, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_START, FURNACE_HMI_ICON_PLAY, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_START_MANUAL, FURNACE_HMI_ICON_PLAY, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_RESUME_PREVIEW, FURNACE_HMI_ICON_PLAY, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_PREVIEW, FURNACE_HMI_ICON_PAUSE, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW, FURNACE_HMI_ICON_STOP, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_RETURN_HOME, FURNACE_HMI_ICON_HOME, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_FULL_GRAPH, FURNACE_HMI_ICON_CHART, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_SHOW_COOLING, FURNACE_HMI_ICON_CHART, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_HIDE_COOLING, FURNACE_HMI_ICON_CHART, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_SPLIT_VIEW, FURNACE_HMI_ICON_SPLIT, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_FULL_VISUAL, FURNACE_HMI_ICON_FURNACE, OPERATOR_ICON_START },
    { FURNACE_HMI_UI_STRING_UI_LAB_INCREASE, FURNACE_HMI_ICON_PLUS, OPERATOR_ICON_ONLY },
    { FURNACE_HMI_UI_STRING_UI_LAB_DECREASE, FURNACE_HMI_ICON_MINUS, OPERATOR_ICON_ONLY },
};

static void apply_button_icon(lv_obj_t *button, const char *text, operator_tone_t tone)
{
    /* Value fields show data (a program may be named "New program"). */
    if (button == NULL || text == NULL || text[0] == '\0' || tone == OPERATOR_TONE_WELL) {
        return;
    }
    /* Symbol-only buttons: pencil and pager arrows. */
    if (strcmp(text, LV_SYMBOL_EDIT) == 0) {
        (void)add_button_icon(button, FURNACE_HMI_ICON_PENCIL, OPERATOR_ICON_ONLY, OPERATOR_ICON_ONLY_SIZE);
        return;
    }
    if (strcmp(text, LV_SYMBOL_LEFT) == 0 || strcmp(text, LV_SYMBOL_RIGHT) == 0) {
        (void)add_button_icon(button,
                              strcmp(text, LV_SYMBOL_LEFT) == 0 ? FURNACE_HMI_ICON_CHEVRON_LEFT
                                                                : FURNACE_HMI_ICON_CHEVRON_RIGHT,
                              OPERATOR_ICON_ONLY, OPERATOR_ICON_ONLY_SIZE);
        return;
    }
    for (size_t index = 0U; index < sizeof(button_icons) / sizeof(button_icons[0]); ++index) {
        if (strcmp(text, ui_string(button_icons[index].text)) == 0) {
            (void)add_button_icon(button, button_icons[index].icon, button_icons[index].place,
                                  button_icons[index].place == OPERATOR_ICON_ONLY
                                      ? OPERATOR_ICON_ONLY_SIZE : OPERATOR_ICON_SIZE);
            return;
        }
    }
}

static lv_obj_t *create_action_button(
    lv_obj_t *parent,
    const char *text,
    operator_tone_t tone,
    furnace_hmi_operator_action_slot_t *slot,
    furnace_hmi_operator_screens_t *explorer,
    operator_action_t action,
    int value
)
{
    if (parent == NULL || slot == NULL || explorer == NULL) {
        return NULL;
    }
    lv_obj_t *button = lv_button_create(parent);
    if (button == NULL) {
        return NULL;
    }
    slot->explorer = explorer;
    slot->action = (int)action;
    slot->value = value;
    if (text != NULL && text[0] != '\0') {
        lv_obj_t *label = create_label(button, text, &furnace_hmi_font_regular_16, OPERATOR_TEXT);
        if (label == NULL) { lv_obj_delete(button); return NULL; }
        lv_obj_center(label);
    }
    configure_button(button, tone);
    apply_button_icon(button, text, tone);
    lv_obj_add_event_cb(button, action_callback, LV_EVENT_CLICKED, slot);
    return button;
}

static lv_obj_t *create_page_button(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    const char *text,
    operator_tone_t tone,
    operator_action_t action,
    int value
)
{
    if (explorer == NULL || explorer->page_action_count >=
        sizeof(explorer->page_actions) / sizeof(explorer->page_actions[0])) {
        return NULL;
    }
    return create_action_button(
        parent,
        text,
        tone,
        &explorer->page_actions[explorer->page_action_count++],
        explorer,
        action,
        value
    );
}

static lv_obj_t *create_modal_button(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    const char *text,
    operator_tone_t tone,
    operator_action_t action,
    int value
)
{
    if (explorer == NULL || explorer->modal_action_count >=
        sizeof(explorer->modal_actions) / sizeof(explorer->modal_actions[0])) {
        return NULL;
    }
    return create_action_button(
        parent,
        text,
        tone,
        &explorer->modal_actions[explorer->modal_action_count++],
        explorer,
        action,
        value
    );
}

/* The one pager component (web .pager): previous arrow, "1 / 2", next arrow
 * on a single tile whose steel edge faces away from where it sits. The arrows
 * are disabled at the first and last page. */
static lv_obj_t *create_pager(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    size_t page,
    size_t page_count,
    operator_action_t previous_action,
    operator_action_t next_action,
    operator_edge_t edge
)
{
    lv_obj_t *pager = lv_obj_create(parent);
    if (pager == NULL) {
        return NULL;
    }
    operator_theme_info_tile(pager);
    operator_theme_edge(pager, OPERATOR_TONE_NAV, edge);
    lv_obj_set_size(pager, LV_SIZE_CONTENT, 48);
    lv_obj_set_style_pad_all(pager, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(pager, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(pager, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pager, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    remove_scroll(pager);
    char text[24];
    (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PAGE_FORMAT),
                   (unsigned int)page + 1U, (unsigned int)(page_count == 0U ? 1U : page_count));
    lv_obj_t *previous = create_page_button(explorer, pager, LV_SYMBOL_LEFT, OPERATOR_TONE_FLAT,
                                            previous_action, 0);
    lv_obj_t *label = create_label(pager, text, &furnace_hmi_font_semibold_15, OPERATOR_TEXT);
    lv_obj_t *next = create_page_button(explorer, pager, LV_SYMBOL_RIGHT, OPERATOR_TONE_FLAT,
                                        next_action, 0);
    if (previous == NULL || label == NULL || next == NULL) {
        return NULL;
    }
    lv_obj_set_size(previous, 48, 46);
    lv_obj_set_size(next, 48, 46);
    lv_obj_set_style_min_height(previous, 46, LV_PART_MAIN);
    lv_obj_set_style_min_height(next, 46, LV_PART_MAIN);
    lv_obj_set_style_min_width(label, 64, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(label, 12, LV_PART_MAIN);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    if (page == 0U) {
        lv_obj_add_state(previous, LV_STATE_DISABLED);
    }
    if (page + 1U >= page_count) {
        lv_obj_add_state(next, LV_STATE_DISABLED);
    }
    return pager;
}

static bool make_metric(
    lv_obj_t *parent,
    const char *label_text,
    const char *value_text,
    lv_obj_t **value_out
)
{
    lv_obj_t *metric = create_transparent_container(parent);
    if (metric == NULL) {
        return false;
    }
    lv_obj_set_width(metric, 0);
    lv_obj_set_flex_grow(metric, 1);
    lv_obj_set_height(metric, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(metric, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(metric, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(metric, 0, LV_PART_MAIN);
    lv_obj_t *label = create_label(metric, label_text, &furnace_hmi_font_regular_14, OPERATOR_MUTED);
    lv_obj_t *value = create_label(metric, value_text, &furnace_hmi_font_regular_23, OPERATOR_TEXT);
    if (label == NULL || value == NULL) {
        return false;
    }
    if (value_out != NULL) {
        *value_out = value;
    }
    return true;
}

static bool make_primary_metric(
    lv_obj_t *parent,
    const char *label_text,
    const char *value_text,
    lv_obj_t **value_out
)
{
    lv_obj_t *metric = create_transparent_container(parent);
    if (metric == NULL) {
        return false;
    }
    lv_obj_set_width(metric, 0);
    lv_obj_set_flex_grow(metric, 1);
    lv_obj_set_height(metric, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(metric, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(metric, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(metric, 0, LV_PART_MAIN);
    lv_obj_t *label = create_label(metric, label_text, &furnace_hmi_font_regular_14, OPERATOR_MUTED);
    lv_obj_t *value = create_label(metric, value_text, &furnace_hmi_font_regular_36, OPERATOR_TEXT);
    if (value_out != NULL) { *value_out = value; }
    return label != NULL && value != NULL;
}

static lv_obj_t *make_graph_line(
    lv_obj_t *parent,
    const lv_point_precise_t *points,
    uint32_t point_count,
    lv_color_t color,
    int32_t width,
    bool dashed
)
{
    lv_obj_t *line = lv_line_create(parent);
    if (line == NULL) {
        return NULL;
    }
    lv_line_set_points(line, points, point_count);
    lv_obj_set_size(line, lv_pct(100), lv_pct(100));
    lv_obj_set_style_line_color(line, color, LV_PART_MAIN);
    lv_obj_set_style_line_width(line, width, LV_PART_MAIN);
    lv_obj_set_style_line_rounded(line, false, LV_PART_MAIN);
    if (dashed) {
        lv_obj_set_style_line_dash_width(line, 6, LV_PART_MAIN);
        lv_obj_set_style_line_dash_gap(line, 5, LV_PART_MAIN);
    }
    remove_scroll(line);
    return line;
}

/* Running program: the visible window ends a short way into automatic cooling
 * (web coolingWindowMinutes: at most a quarter of the curing time), or at the
 * cooling measured so far while the operator shows all of it. False when the
 * observation carries no planned cooling. `overflows` reports whether the
 * measured cooling has passed the short window (the toggle is then offered). */
static bool running_cooling_window(
    const furnace_hmi_operator_screens_t *explorer,
    int64_t *window_end_seconds,
    bool *overflows
)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    if (state == NULL || explorer->trajectory_uses_program_preview ||
        state->mode != FURNACE_HMI_MACHINE_MODE_PROGRAM || state->graph_sample_count < 2U) {
        return false;
    }
    const size_t count = state->graph_sample_count;
    size_t curing_count = count;
    for (size_t index = 1U; index < count; ++index) {
        if (state->graph_samples[index].planned_cooling) {
            curing_count = index;
            break;
        }
    }
    if (curing_count >= count) {
        return false;
    }
    const int64_t curing_end = state->graph_samples[curing_count - 1U].elapsed_seconds;
    const int64_t estimate = (int64_t)state->graph_samples[count - 1U].elapsed_seconds - curing_end;
    int64_t cap = (curing_end / 60 / 4) * 60;
    if (cap < 60) {
        cap = 60;
    }
    if (cap > estimate) {
        cap = estimate > 0 ? estimate : 0;
    }
    const int64_t cooled = state->cooling_elapsed_seconds.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
                           state->cooling_elapsed_seconds.value > 0
        ? state->cooling_elapsed_seconds.value : 0;
    *overflows = cooled > cap;
    *window_end_seconds = curing_end + (explorer->running_cooling_full && cooled > cap ? cooled : cap);
    return true;
}

/* Time and temperature extent of the plotted data. With a time limit only
 * samples inside the window count, and the window end is the time extent. */
static void trajectory_domain(
    const furnace_hmi_dashboard_state_t *state,
    int64_t time_limit,
    int64_t *maximum_seconds,
    int32_t *minimum_temperature_c,
    int32_t *maximum_temperature_c
)
{
    int64_t latest_seconds = 0;
    int32_t minimum = 0;
    int32_t maximum = 100;
    bool have_temperature = false;
    if (state != NULL) {
        for (size_t index = 0; index < state->graph_sample_count; ++index) {
            const furnace_hmi_graph_sample_t *sample = &state->graph_samples[index];
            if (time_limit > 0 && (int64_t)sample->elapsed_seconds > time_limit) {
                continue;
            }
            if ((int64_t)sample->elapsed_seconds > latest_seconds) {
                latest_seconds = sample->elapsed_seconds;
            }
            const int32_t values[] = {
                sample->planned_temperature_c,
                sample->measured_temperature_c,
            };
            const size_t value_count = sample->measured_validity ==
                FURNACE_HMI_VALUE_VALIDITY_CURRENT ? 2U : 1U;
            for (size_t value_index = 0; value_index < value_count; ++value_index) {
                if (!have_temperature) {
                    minimum = values[value_index];
                    maximum = values[value_index];
                    have_temperature = true;
                }
                else {
                    if (values[value_index] < minimum) {
                        minimum = values[value_index];
                    }
                    if (values[value_index] > maximum) {
                        maximum = values[value_index];
                    }
                }
            }
        }
        if (state->elapsed_seconds.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
            state->elapsed_seconds.value > latest_seconds &&
            (time_limit <= 0 || state->elapsed_seconds.value <= time_limit)) {
            latest_seconds = state->elapsed_seconds.value;
        }
        if (state->current_temperature_c.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT) {
            const int32_t value = state->current_temperature_c.value;
            if (!have_temperature || value < minimum) {
                minimum = value;
            }
            if (!have_temperature || value > maximum) {
                maximum = value;
            }
            have_temperature = true;
        }
    }
    if (time_limit > latest_seconds) {
        latest_seconds = time_limit;
    }
    if (!have_temperature) {
        minimum = 0;
        maximum = 100;
    }
    const int64_t difference = (int64_t)maximum - minimum;
    const int64_t temperature_span = difference < 100 ? 100 : difference;
    const int64_t lower = minimum < 0 || minimum > temperature_span / 10 ? (int64_t)minimum - temperature_span / 10 : 0;
    const int64_t upper = (int64_t)maximum + temperature_span / 8;
    *minimum_temperature_c = lower < INT32_MIN ? INT32_MIN : (int32_t)lower;
    *maximum_temperature_c = upper > INT32_MAX ? INT32_MAX : (int32_t)upper;
    /* The time axis ends where the data ends (web: no trailing margin). */
    *maximum_seconds = latest_seconds < 60 ? 60 : latest_seconds;
}

static bool trajectory_measurement_outside_domain(
    const furnace_hmi_dashboard_state_t *state,
    const furnace_hmi_operator_screens_t *explorer
)
{
    if (state == NULL || explorer == NULL || !explorer->trajectory_domain_initialized) {
        return true;
    }
    const int64_t limit = explorer->trajectory_time_limit_seconds;
    if (limit > explorer->trajectory_domain_maximum_seconds) {
        return true;
    }
    if (state->elapsed_seconds.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
        (limit <= 0 || state->elapsed_seconds.value <= limit) &&
        state->elapsed_seconds.value > explorer->trajectory_domain_maximum_seconds) {
        return true;
    }
    if (state->current_temperature_c.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
        (state->current_temperature_c.value < explorer->trajectory_domain_minimum_temperature_c ||
         state->current_temperature_c.value > explorer->trajectory_domain_maximum_temperature_c)) {
        return true;
    }
    for (size_t index = 0; index < state->graph_sample_count; ++index) {
        const furnace_hmi_graph_sample_t *sample = &state->graph_samples[index];
        if (limit > 0 && (int64_t)sample->elapsed_seconds > limit) {
            continue;
        }
        if (sample->measured_validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
            (sample->elapsed_seconds > (uint32_t)explorer->trajectory_domain_maximum_seconds ||
             sample->measured_temperature_c < explorer->trajectory_domain_minimum_temperature_c ||
             sample->measured_temperature_c > explorer->trajectory_domain_maximum_temperature_c)) {
            return true;
        }
    }
    return false;
}

typedef struct {
    int32_t left;
    int32_t top;
    int32_t width;
    int32_t height;
    int64_t maximum_seconds;
    int32_t minimum_temperature_c;
    int32_t maximum_temperature_c;
} operator_plot_t;

static lv_point_precise_t plot_point(const operator_plot_t *plot, int64_t seconds, int64_t temperature_c)
{
    const int64_t x = plot->left + seconds * plot->width / plot->maximum_seconds;
    const int64_t y = plot->top + plot->height -
        (temperature_c - plot->minimum_temperature_c) * plot->height /
            ((int64_t)plot->maximum_temperature_c - plot->minimum_temperature_c);
    return (lv_point_precise_t) { (lv_value_precise_t)x, (lv_value_precise_t)y };
}

/* Value of a straight segment at `seconds` (used to clip lines at the window). */
static int64_t interpolate_at(int64_t seconds, int64_t start_seconds, int64_t start_value,
                              int64_t end_seconds, int64_t end_value)
{
    if (end_seconds <= start_seconds) {
        return end_value;
    }
    return start_value + (end_value - start_value) * (seconds - start_seconds) / (end_seconds - start_seconds);
}

static bool update_trajectory(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->trajectory == NULL || explorer->planned_line == NULL ||
        explorer->state == NULL) {
        return false;
    }
    const furnace_hmi_dashboard_state_t *graph_state = explorer->trajectory_uses_program_preview
        ? &explorer->preview_graph_state : explorer->state;
    int64_t window_end = 0;
    bool overflows = false;
    explorer->trajectory_time_limit_seconds =
        running_cooling_window(explorer, &window_end, &overflows) ? window_end : 0;
    const int64_t limit = explorer->trajectory_time_limit_seconds;
    if (!explorer->trajectory_domain_initialized ||
        (!explorer->trajectory_uses_program_preview &&
         trajectory_measurement_outside_domain(graph_state, explorer))) {
        const int64_t old_time = explorer->trajectory_domain_maximum_seconds;
        const int32_t old_min = explorer->trajectory_domain_minimum_temperature_c;
        const int32_t old_max = explorer->trajectory_domain_maximum_temperature_c;
        trajectory_domain(graph_state, limit, &explorer->trajectory_domain_maximum_seconds,
                          &explorer->trajectory_domain_minimum_temperature_c,
                          &explorer->trajectory_domain_maximum_temperature_c);
        if (explorer->trajectory_domain_initialized) {
            if (old_time > explorer->trajectory_domain_maximum_seconds) { explorer->trajectory_domain_maximum_seconds = old_time; }
            if (old_min < explorer->trajectory_domain_minimum_temperature_c) { explorer->trajectory_domain_minimum_temperature_c = old_min; }
            if (old_max > explorer->trajectory_domain_maximum_temperature_c) { explorer->trajectory_domain_maximum_temperature_c = old_max; }
        }
        explorer->trajectory_domain_initialized = true;
    }
    const int32_t graph_width = (int32_t)lv_obj_get_width(explorer->trajectory);
    const int32_t graph_height = (int32_t)lv_obj_get_height(explorer->trajectory);
    if (graph_width < 160 || graph_height <= OPERATOR_GRAPH_TOP + OPERATOR_GRAPH_BOTTOM) {
        /* Compact structural floor: no drawable plot until layout supplies room. */
        return true;
    }
    const operator_plot_t plot = {
        OPERATOR_GRAPH_LEFT,
        OPERATOR_GRAPH_TOP,
        graph_width - OPERATOR_GRAPH_LEFT - OPERATOR_GRAPH_RIGHT,
        graph_height - OPERATOR_GRAPH_TOP - OPERATOR_GRAPH_BOTTOM,
        explorer->trajectory_domain_maximum_seconds,
        explorer->trajectory_domain_minimum_temperature_c,
        explorer->trajectory_domain_maximum_temperature_c,
    };
    if (plot.width <= 0 || plot.height <= 0 || plot.maximum_seconds <= 0 ||
        plot.maximum_temperature_c <= plot.minimum_temperature_c) {
        return false;
    }
    char minimum_text[24];
    char middle_text[24];
    char maximum_text[24];
    char middle_time_text[24];
    char end_time_text[24];
    (void)snprintf(minimum_text, sizeof(minimum_text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_C),
                   (long)plot.minimum_temperature_c);
    (void)snprintf(maximum_text, sizeof(maximum_text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_C),
                   (long)plot.maximum_temperature_c);
    (void)snprintf(middle_text, sizeof(middle_text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_C),
                   (long)(plot.minimum_temperature_c +
                          ((int64_t)plot.maximum_temperature_c - plot.minimum_temperature_c) / 2));
    (void)snprintf(middle_time_text, sizeof(middle_time_text),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES),
                   (long)(plot.maximum_seconds / 120));
    (void)snprintf(end_time_text, sizeof(end_time_text),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES),
                   (long)(plot.maximum_seconds / 60));
    lv_obj_t *const temperature_labels[] = {
        explorer->trajectory_maximum_label, explorer->trajectory_middle_temperature_label,
        explorer->trajectory_minimum_label,
    };
    const char *const temperature_texts[] = { maximum_text, middle_text, minimum_text };
    for (size_t index = 0U; index < 3U; ++index) {
        if (temperature_labels[index] != NULL) {
            lv_label_set_text(temperature_labels[index], temperature_texts[index]);
            /* Degree labels sit in the left gutter, centred on their value. */
            lv_obj_set_pos(temperature_labels[index], OPERATOR_GRAPH_INSET + 2,
                           plot.top + plot.height * (int32_t)index / 2 - 9);
        }
    }
    const int32_t time_y = graph_height - OPERATOR_GRAPH_INSET - 17;
    if (explorer->trajectory_time_axis_label != NULL) {
        lv_obj_set_pos(explorer->trajectory_time_axis_label, plot.left, time_y);
    }
    if (explorer->trajectory_middle_time_label != NULL) {
        lv_label_set_text(explorer->trajectory_middle_time_label, middle_time_text);
        lv_obj_align(explorer->trajectory_middle_time_label, LV_ALIGN_TOP_MID,
                     plot.left + plot.width / 2 - graph_width / 2, time_y);
    }
    if (explorer->trajectory_end_time_label != NULL) {
        lv_label_set_text(explorer->trajectory_end_time_label, end_time_text);
        lv_obj_align(explorer->trajectory_end_time_label, LV_ALIGN_TOP_RIGHT, -OPERATOR_GRAPH_RIGHT, time_y);
    }
    for (size_t index = 0;
         index < FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_HORIZONTAL_COUNT; ++index) {
        const int32_t y = plot.top + plot.height * (int32_t)index /
            (int32_t)(FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_HORIZONTAL_COUNT - 1U);
        explorer->grid_line_points[index][0] = (lv_point_precise_t) { plot.left, y };
        explorer->grid_line_points[index][1] = (lv_point_precise_t) { plot.left + plot.width, y };
        if (explorer->grid_lines[index] != NULL) {
            lv_line_set_points(explorer->grid_lines[index], explorer->grid_line_points[index], 2U);
        }
    }
    for (size_t index = 0;
         index < FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_VERTICAL_COUNT; ++index) {
        const size_t line_index = FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_HORIZONTAL_COUNT + index;
        const int32_t x = plot.left + plot.width * (int32_t)index /
            (int32_t)(FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_VERTICAL_COUNT - 1U);
        explorer->grid_line_points[line_index][0] = (lv_point_precise_t) { x, plot.top };
        explorer->grid_line_points[line_index][1] = (lv_point_precise_t) { x, plot.top + plot.height };
        if (explorer->grid_lines[line_index] != NULL) {
            lv_line_set_points(explorer->grid_lines[line_index], explorer->grid_line_points[line_index], 2U);
        }
    }
    const size_t count = graph_state->graph_sample_count;
    for (size_t index = 0; index < count; ++index) {
        const furnace_hmi_graph_sample_t *sample = &graph_state->graph_samples[index];
        explorer->planned_points[index] = plot_point(&plot, sample->elapsed_seconds, sample->planned_temperature_c);
    }
    /* Planned samples flagged as automatic cooling form a dashed estimate that
     * continues from the last curing sample; curing stays a solid line. */
    size_t curing_count = count;
    for (size_t index = 1U; index < count; ++index) {
        if (graph_state->graph_samples[index].planned_cooling) {
            curing_count = index;
            break;
        }
    }
    const bool planned_visible = explorer->trajectory_uses_program_preview ||
                                 explorer->state->mode != FURNACE_HMI_MACHINE_MODE_MANUAL;
    const bool show_cooling = planned_visible && curing_count < count;
    explorer->cooling_point_count = 0U;
    if (show_cooling) {
        for (size_t index = curing_count - 1U; index < count; ++index) {
            const furnace_hmi_graph_sample_t *sample = &graph_state->graph_samples[index];
            if (limit > 0 && (int64_t)sample->elapsed_seconds > limit) {
                const furnace_hmi_graph_sample_t *previous = &graph_state->graph_samples[index - 1U];
                explorer->cooling_points[explorer->cooling_point_count++] = plot_point(
                    &plot, limit,
                    interpolate_at(limit, previous->elapsed_seconds, previous->planned_temperature_c,
                                   sample->elapsed_seconds, sample->planned_temperature_c));
                break;
            }
            explorer->cooling_points[explorer->cooling_point_count++] = explorer->planned_points[index];
        }
    }
    /* Planned samples beyond the window are not drawn; keep their stored
     * points on the window's end so every point stays inside the graph. */
    if (limit > 0 && explorer->cooling_point_count > 0U) {
        for (size_t index = 0; index < count; ++index) {
            if ((int64_t)graph_state->graph_samples[index].elapsed_seconds > limit) {
                explorer->planned_points[index] = explorer->cooling_points[explorer->cooling_point_count - 1U];
            }
        }
    }
    const int64_t curing_end = curing_count < count
        ? (int64_t)graph_state->graph_samples[curing_count - 1U].elapsed_seconds : INT64_MAX;
    explorer->measured_cooling_point_count = 0U;
    for (size_t index = 0; index + 1U < FURNACE_HMI_DASHBOARD_MAX_GRAPH_POINTS; ++index) {
        lv_obj_t *segment = explorer->measured_segments[index];
        if (segment == NULL) {
            continue;
        }
        lv_obj_add_flag(segment, LV_OBJ_FLAG_HIDDEN);
        if (index + 1U >= count ||
            graph_state->graph_samples[index].measured_validity != FURNACE_HMI_VALUE_VALIDITY_CURRENT ||
            graph_state->graph_samples[index + 1U].measured_validity != FURNACE_HMI_VALUE_VALIDITY_CURRENT) {
            continue;
        }
        const furnace_hmi_graph_sample_t *first = &graph_state->graph_samples[index];
        const furnace_hmi_graph_sample_t *second = &graph_state->graph_samples[index + 1U];
        if (limit > 0 && (int64_t)first->elapsed_seconds >= limit) {
            continue;
        }
        const lv_point_precise_t start = plot_point(&plot, first->elapsed_seconds, first->measured_temperature_c);
        lv_point_precise_t end = plot_point(&plot, second->elapsed_seconds, second->measured_temperature_c);
        if (limit > 0 && (int64_t)second->elapsed_seconds > limit) {
            end = plot_point(&plot, limit,
                             interpolate_at(limit, first->elapsed_seconds, first->measured_temperature_c,
                                            second->elapsed_seconds, second->measured_temperature_c));
        }
        if ((int64_t)first->elapsed_seconds >= curing_end) {
            /* Measured cooling: part of the dashed blue overlay. */
            if (explorer->measured_cooling_point_count == 0U) {
                explorer->measured_cooling_points[explorer->measured_cooling_point_count++] = start;
            }
            explorer->measured_cooling_points[explorer->measured_cooling_point_count++] = end;
            continue;
        }
        explorer->measured_segment_points[index][0] = start;
        explorer->measured_segment_points[index][1] = end;
        lv_line_set_points(segment, explorer->measured_segment_points[index], 2U);
        lv_obj_remove_flag(segment, LV_OBJ_FLAG_HIDDEN);
    }
    if (explorer->cooling_overlay != NULL) {
        if (explorer->cooling_point_count >= 2U || explorer->measured_cooling_point_count >= 2U) {
            lv_obj_remove_flag(explorer->cooling_overlay, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(explorer->cooling_overlay);
        }
        else {
            lv_obj_add_flag(explorer->cooling_overlay, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (count < 2U) {
        lv_obj_add_flag(explorer->planned_line, LV_OBJ_FLAG_HIDDEN);
        return true;
    }
    lv_obj_remove_flag(explorer->planned_line, LV_OBJ_FLAG_HIDDEN);
    /* With a cooling segment the solid planned line ends where curing ends. */
    lv_line_set_points(explorer->planned_line, explorer->planned_points,
                       (uint32_t)(show_cooling ? curing_count : count));
    if (!planned_visible) {
        lv_obj_add_flag(explorer->planned_line, LV_OBJ_FLAG_HIDDEN);
    }
    for (size_t index = 0; index < FURNACE_HMI_OPERATOR_TRAJECTORY_STAGE_NODE_COUNT; ++index) {
        lv_obj_t *node = explorer->trajectory_stage_nodes[index];
        if (node == NULL) {
            continue;
        }
        const size_t point_index = index < count ? index : count - 1U;
        lv_obj_set_pos(node, explorer->planned_points[point_index].x - 5,
                       explorer->planned_points[point_index].y - 5);
    }
    if (explorer->manual_marker != NULL && explorer->manual_marker_index >= 0 &&
        (size_t)explorer->manual_marker_index < count) {
        const lv_point_precise_t now = explorer->planned_points[explorer->manual_marker_index];
        lv_obj_set_pos(explorer->manual_marker, now.x - 5, now.y - 5);
    }
    lv_obj_invalidate(explorer->trajectory);
    return true;
}

/* LVGL's software renderer dashes only horizontal and vertical lines, so the
 * diagonal cooling estimate is drawn as a bounded run of short segments. */
static void draw_dashed_polyline(lv_layer_t *layer, const lv_area_t *coords,
                                 const lv_point_precise_t *points, uint32_t count, lv_color_t color)
{
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = color;
    line.width = 3;
    const double cycle = OPERATOR_COOLING_DASH + OPERATOR_COOLING_GAP;
    double travelled = 0.0;
    for (uint32_t index = 0U; index + 1U < count; ++index) {
        const double x0 = (double)coords->x1 + (double)points[index].x;
        const double y0 = (double)coords->y1 + (double)points[index].y;
        const double dx = (double)points[index + 1U].x - (double)points[index].x;
        const double dy = (double)points[index + 1U].y - (double)points[index].y;
        const double length = sqrt(dx * dx + dy * dy);
        double at = 0.0;
        while (at < length) {
            const double phase = fmod(travelled + at, cycle);
            const double step = phase < OPERATOR_COOLING_DASH ? OPERATOR_COOLING_DASH - phase : cycle - phase;
            const double end = at + step < length ? at + step : length;
            if (phase < OPERATOR_COOLING_DASH) {
                line.p1 = (lv_point_precise_t) { (lv_value_precise_t)lround(x0 + dx * at / length),
                                                 (lv_value_precise_t)lround(y0 + dy * at / length) };
                line.p2 = (lv_point_precise_t) { (lv_value_precise_t)lround(x0 + dx * end / length),
                                                 (lv_value_precise_t)lround(y0 + dy * end / length) };
                lv_draw_line(layer, &line);
            }
            at = end;
        }
        travelled += length;
    }
}

/* Planned cooling (green) and measured cooling (blue) are both dashed. */
static void cooling_overlay_draw(lv_event_t *event)
{
    const furnace_hmi_operator_screens_t *explorer = lv_event_get_user_data(event);
    lv_obj_t *overlay = lv_event_get_current_target(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    if (explorer == NULL || overlay == NULL || layer == NULL) {
        return;
    }
    lv_area_t coords;
    lv_obj_get_coords(overlay, &coords);
    draw_dashed_polyline(layer, &coords, explorer->cooling_points, explorer->cooling_point_count,
                         OPERATOR_COOLING_ESTIMATE);
    draw_dashed_polyline(layer, &coords, explorer->measured_cooling_points,
                         explorer->measured_cooling_point_count,
                         operator_color(FURNACE_HMI_COLOR_GRAPH_COOLING));
}

static void trajectory_size_changed(lv_event_t *event)
{
    furnace_hmi_operator_screens_t *explorer = lv_event_get_user_data(event);
    if (explorer->planned_line != NULL) { (void)update_trajectory(explorer); }
}

/* The graph's legend (web programGraph caption, right-hand side). */
static const char *trajectory_legend_text(const furnace_hmi_operator_screens_t *explorer)
{
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_MANUAL) {
        return ui_string(explorer->manual_running || explorer->manual_cooling ? FURNACE_HMI_UI_STRING_UI_LAB_GRAPH_MEASURED_PREDICTED
                                                  : FURNACE_HMI_UI_STRING_UI_LAB_GRAPH_PREDICTED);
    }
    return ui_string(explorer->trajectory_uses_program_preview ? FURNACE_HMI_UI_STRING_DASHBOARD_PLANNED
                                                               : FURNACE_HMI_UI_STRING_UI_LAB_GRAPH_PLANNED_MEASURED);
}

/* A graph panel (web .program-graph): caption and legend on one row, the plot
 * below with degree labels on the left and 0 / middle / end minutes under it. */
static bool make_trajectory(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    int32_t height
)
{
    explorer->trajectory = lv_obj_create(parent);
    if (explorer->trajectory == NULL) {
        return false;
    }
    lv_obj_set_width(explorer->trajectory, lv_pct(100));
    if (height > 0) {
        lv_obj_set_height(explorer->trajectory, height);
        lv_obj_set_style_min_height(explorer->trajectory, height, LV_PART_MAIN);
        lv_obj_set_flex_grow(explorer->trajectory, 1);
    }
    else {
        lv_obj_set_height(explorer->trajectory, lv_pct(100));
        lv_obj_set_flex_grow(explorer->trajectory, 0);
    }
    operator_theme_panel(explorer->trajectory);
    lv_obj_set_style_pad_all(explorer->trajectory, 0, LV_PART_MAIN);
    remove_scroll(explorer->trajectory);
    for (size_t index = 0; index < sizeof(explorer->grid_lines) /
                           sizeof(explorer->grid_lines[0]); ++index) {
        explorer->grid_lines[index] = make_graph_line(
            explorer->trajectory, explorer->grid_line_points[index], 2U, OPERATOR_GRAPH_GRID, 1, false
        );
        if (explorer->grid_lines[index] == NULL) {
            return false;
        }
    }
    explorer->planned_line = make_graph_line(explorer->trajectory, explorer->planned_points, 0U,
                                              OPERATOR_PLANNED, 2, false);
    /* Created after the planned line and before the markers: above the grid,
     * below the node markers. Hidden unless there is cooling to draw. */
    explorer->cooling_overlay = lv_obj_create(explorer->trajectory);
    if (explorer->cooling_overlay == NULL) {
        return false;
    }
    lv_obj_remove_style_all(explorer->cooling_overlay);
    lv_obj_set_size(explorer->cooling_overlay, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(explorer->cooling_overlay, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(explorer->cooling_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(explorer->cooling_overlay, cooling_overlay_draw, LV_EVENT_DRAW_MAIN, explorer);
    for (size_t index = 0; index + 1U < FURNACE_HMI_DASHBOARD_MAX_GRAPH_POINTS; ++index) {
        /* The measured trace is amber in every run state (web). */
        explorer->measured_segments[index] = make_graph_line(
            explorer->trajectory, explorer->measured_segment_points[index], 0U,
            OPERATOR_THEME_AMBER, 3, false
        );
        if (explorer->measured_segments[index] == NULL) {
            return false;
        }
    }
    const lv_font_t *font = &furnace_hmi_font_regular_13;
    lv_obj_t *caption = create_label(explorer->trajectory,
                                     ui_string(FURNACE_HMI_UI_STRING_UI_LAB_GRAPH_TEMPERATURE_AXIS),
                                     font, OPERATOR_MUTED);
    explorer->trajectory_minimum_label = create_label(explorer->trajectory, "", font, OPERATOR_MUTED);
    explorer->trajectory_maximum_label = create_label(explorer->trajectory, "", font, OPERATOR_MUTED);
    explorer->trajectory_middle_temperature_label = create_label(explorer->trajectory, "", font, OPERATOR_MUTED);
    explorer->trajectory_time_axis_label = create_label(explorer->trajectory, "0", font, OPERATOR_MUTED);
    explorer->trajectory_end_time_label = create_label(explorer->trajectory, "", font, OPERATOR_MUTED);
    explorer->trajectory_middle_time_label = create_label(explorer->trajectory, "", font, OPERATOR_MUTED);
    explorer->trajectory_legend_label = create_label(explorer->trajectory, trajectory_legend_text(explorer),
                                                     font, OPERATOR_MUTED);
    if (explorer->planned_line == NULL || caption == NULL ||
        explorer->trajectory_minimum_label == NULL || explorer->trajectory_maximum_label == NULL ||
        explorer->trajectory_middle_temperature_label == NULL || explorer->trajectory_time_axis_label == NULL ||
        explorer->trajectory_end_time_label == NULL || explorer->trajectory_middle_time_label == NULL ||
        explorer->trajectory_legend_label == NULL) {
        return false;
    }
    lv_obj_align(caption, LV_ALIGN_TOP_LEFT, OPERATOR_GRAPH_INSET, OPERATOR_GRAPH_INSET);
    lv_obj_align(explorer->trajectory_legend_label, LV_ALIGN_TOP_RIGHT, -OPERATOR_GRAPH_INSET, OPERATOR_GRAPH_INSET);
    /* Program previews mark each stage start; tapping one opens the stage
     * editor. Not while running, in Manual, or under the stage dialog. */
    if (explorer->trajectory_uses_program_preview && explorer->page != FURNACE_HMI_OPERATOR_PAGE_MANUAL &&
        explorer->page != FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR) {
        size_t node_count = program_authored_stage_count(selected_program_entry(explorer));
        if (node_count > FURNACE_HMI_OPERATOR_TRAJECTORY_STAGE_NODE_COUNT) {
            node_count = FURNACE_HMI_OPERATOR_TRAJECTORY_STAGE_NODE_COUNT;
        }
        for (size_t index = 0; index < node_count; ++index) {
            const operator_stage_fixture_t node_stage = program_stage(explorer, index);
            explorer->trajectory_stage_nodes[index] = create_page_button(
                explorer, explorer->trajectory, "", OPERATOR_TONE_FLAT,
                OPERATOR_ACTION_STAGE_EDITOR, (int)index
            );
            if (explorer->trajectory_stage_nodes[index] == NULL) {
                return false;
            }
            /* Stage nodes are round 10 px markers in the stage kind's colour. */
            lv_obj_set_style_bg_color(explorer->trajectory_stage_nodes[index],
                                      stage_kind_color(fixture_stage_kind(&node_stage)), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(explorer->trajectory_stage_nodes[index], LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_radius(explorer->trajectory_stage_nodes[index], LV_RADIUS_CIRCLE, LV_PART_MAIN);
            lv_obj_set_style_min_height(explorer->trajectory_stage_nodes[index], 10, LV_PART_MAIN);
            lv_obj_set_style_pad_all(explorer->trajectory_stage_nodes[index], 0, LV_PART_MAIN);
            lv_obj_set_size(explorer->trajectory_stage_nodes[index], 10, 10);
            lv_obj_set_ext_click_area(explorer->trajectory_stage_nodes[index], 8);
            lv_obj_add_flag(explorer->trajectory_stage_nodes[index], LV_OBJ_FLAG_FLOATING);
        }
    }
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_MANUAL) {
        /* Manual "now" marker at the current temperature (web amber dot). */
        explorer->manual_marker = lv_obj_create(explorer->trajectory);
        if (explorer->manual_marker == NULL) {
            return false;
        }
        lv_obj_remove_style_all(explorer->manual_marker);
        lv_obj_set_size(explorer->manual_marker, 10, 10);
        lv_obj_set_style_radius(explorer->manual_marker, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(explorer->manual_marker, OPERATOR_THEME_AMBER, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(explorer->manual_marker, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_remove_flag(explorer->manual_marker, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(explorer->manual_marker, LV_OBJ_FLAG_FLOATING);
    }
    lv_obj_update_layout(explorer->root);
    lv_obj_update_layout(explorer->trajectory);
    lv_obj_add_event_cb(explorer->trajectory, trajectory_size_changed, LV_EVENT_SIZE_CHANGED, explorer);
    return true;
}

static void clear_modal(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer != NULL && explorer->modal != NULL && lv_obj_is_valid(explorer->modal)) {
        lv_obj_delete(explorer->modal);
    }
    if (explorer != NULL) {
        explorer->modal = NULL;
        explorer->modal_action_count = 0U;
        explorer->alert_open = 0U;
        explorer->faults_open = false;
        explorer->decision_open = false;
        explorer->proposal_open = false;
        explorer->start_waiting_open = false;
        explorer->decision_time_label = NULL;
        explorer->decision_continue_button = NULL;
        explorer->decision_stop_button = NULL;
        explorer->keyboard_input = NULL;
        explorer->keyboard_hint = NULL;
        explorer->keyboard_apply = NULL;
        explorer->keyboard_layout = NULL;
        explorer->keyboard_button_count = 0U;
        explorer->keyboard_mode = 0U;
    }
}

enum {
    OPERATOR_KEYBOARD_MODE_TEXT = 1,
    OPERATOR_KEYBOARD_MODE_NUMBER,
};

enum {
    OPERATOR_KEYBOARD_TARGET_PROGRAM_NAME = 1,
    OPERATOR_KEYBOARD_TARGET_STAGE_NAME,
    OPERATOR_KEYBOARD_TARGET_DRAFT_TARGET,
    OPERATOR_KEYBOARD_TARGET_DRAFT_RATE,
    OPERATOR_KEYBOARD_TARGET_DRAFT_DURATION,
    OPERATOR_KEYBOARD_TARGET_MANUAL_TARGET,
    OPERATOR_KEYBOARD_TARGET_MANUAL_RATE,
    OPERATOR_KEYBOARD_TARGET_STAGE_POSITION,
    OPERATOR_KEYBOARD_TARGET_PLANNING_REFERENCE,
    OPERATOR_KEYBOARD_TARGET_RECORDING_INTERVAL,
};

enum {
    OPERATOR_KEYBOARD_BUTTON_INSERT = 1,
    OPERATOR_KEYBOARD_BUTTON_BACKSPACE,
    OPERATOR_KEYBOARD_BUTTON_MOVE_LEFT,
    OPERATOR_KEYBOARD_BUTTON_MOVE_RIGHT,
    OPERATOR_KEYBOARD_BUTTON_CLEAR,
    OPERATOR_KEYBOARD_BUTTON_SHIFT,
    OPERATOR_KEYBOARD_BUTTON_CANCEL,
    OPERATOR_KEYBOARD_BUTTON_APPLY,
    OPERATOR_KEYBOARD_BUTTON_LAYOUT,
};

static void keyboard_button_event(lv_event_t *event);

static size_t keyboard_utf8_sequence_length(unsigned char first)
{
    if ((first & 0xE0U) == 0xC0U) {
        return 2U;
    }
    if ((first & 0xF0U) == 0xE0U) {
        return 3U;
    }
    if ((first & 0xF8U) == 0xF0U) {
        return 4U;
    }
    return 1U;
}

static size_t keyboard_utf8_character_count(const char *text, size_t length)
{
    size_t count = 0U;
    size_t position = 0U;
    while (text != NULL && position < length && text[position] != 0) {
        size_t sequence = keyboard_utf8_sequence_length((unsigned char)text[position]);
        if (sequence > length - position) {
            sequence = 1U;
        }
        position += sequence;
        ++count;
    }
    return count;
}

static size_t keyboard_utf8_previous(const char *text, size_t position)
{
    if (text == NULL || position == 0U) {
        return 0U;
    }
    --position;
    while (position > 0U && ((unsigned char)text[position] & 0xC0U) == 0x80U) {
        --position;
    }
    return position;
}

static size_t keyboard_utf8_next(const char *text, size_t position, size_t length)
{
    if (text == NULL || position >= length) {
        return length;
    }
    size_t sequence = keyboard_utf8_sequence_length((unsigned char)text[position]);
    if (sequence > length - position) {
        sequence = 1U;
    }
    return position + sequence;
}

static void keyboard_sync_input(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->keyboard_input == NULL ||
        !lv_obj_is_valid(explorer->keyboard_input)) {
        return;
    }
    lv_textarea_set_text(explorer->keyboard_input, explorer->keyboard_value);
    lv_textarea_set_cursor_pos(
        explorer->keyboard_input,
        (int32_t)keyboard_utf8_character_count(explorer->keyboard_value,
                                               explorer->keyboard_cursor));
    lv_obj_t *label = lv_textarea_get_label(explorer->keyboard_input);
    if (explorer->keyboard_selected != 0U && explorer->keyboard_anchor != explorer->keyboard_cursor) {
        const size_t start = explorer->keyboard_cursor < explorer->keyboard_anchor
            ? explorer->keyboard_cursor : explorer->keyboard_anchor;
        const size_t end = explorer->keyboard_cursor > explorer->keyboard_anchor
            ? explorer->keyboard_cursor : explorer->keyboard_anchor;
        lv_label_set_text_selection_start(
            label, (uint32_t)keyboard_utf8_character_count(explorer->keyboard_value, start));
        lv_label_set_text_selection_end(
            label, (uint32_t)keyboard_utf8_character_count(explorer->keyboard_value, end));
    }
    else {
        lv_textarea_clear_selection(explorer->keyboard_input);
    }
}

static void keyboard_remove_selection(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->keyboard_selected == 0U) {
        return;
    }
    const size_t start = explorer->keyboard_cursor < explorer->keyboard_anchor
        ? explorer->keyboard_cursor : explorer->keyboard_anchor;
    const size_t end = explorer->keyboard_cursor > explorer->keyboard_anchor
        ? explorer->keyboard_cursor : explorer->keyboard_anchor;
    memmove(explorer->keyboard_value + start,
            explorer->keyboard_value + end,
            explorer->keyboard_length - end + 1U);
    explorer->keyboard_length -= end - start;
    explorer->keyboard_cursor = start;
    explorer->keyboard_anchor = start;
    explorer->keyboard_selected = 0U;
}

static void keyboard_update_feedback(furnace_hmi_operator_screens_t *explorer);

static void keyboard_insert(
    furnace_hmi_operator_screens_t *explorer,
    const char *text,
    size_t length
)
{
    if (explorer == NULL || text == NULL || length == 0U ||
        explorer->keyboard_mode == 0U) {
        return;
    }
    if (explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_NUMBER) {
        for (size_t index = 0U; index < length; ++index) {
            if (!isdigit((unsigned char)text[index]) && text[index] != decimal_separator()) {
                return;
            }
        }
    }
    const size_t old_length = explorer->keyboard_length;
    const size_t selection_start = explorer->keyboard_cursor < explorer->keyboard_anchor
        ? explorer->keyboard_cursor : explorer->keyboard_anchor;
    const size_t selected_bytes = explorer->keyboard_selected != 0U
        ? (explorer->keyboard_cursor > explorer->keyboard_anchor
            ? explorer->keyboard_cursor - explorer->keyboard_anchor
            : explorer->keyboard_anchor - explorer->keyboard_cursor) : 0U;
    const size_t selected_length = keyboard_utf8_character_count(
        explorer->keyboard_value + selection_start, selected_bytes);
    const size_t max_length = explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_TEXT ? OPERATOR_KEYBOARD_TEXT_LIMIT : 24U;
    const size_t character_count = keyboard_utf8_character_count(text, length);
    const size_t existing_count = keyboard_utf8_character_count(
        explorer->keyboard_value, old_length);
    if (existing_count < selected_length ||
        existing_count - selected_length + character_count > max_length ||
        old_length - selected_bytes + length >= sizeof(explorer->keyboard_value)) {
        if (explorer->keyboard_hint != NULL) {
            lv_label_set_text(explorer->keyboard_hint,
                              ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_MAXIMUM_LENGTH));
        }
        return;
    }
    keyboard_remove_selection(explorer);
    memmove(explorer->keyboard_value + explorer->keyboard_cursor + length,
            explorer->keyboard_value + explorer->keyboard_cursor,
            explorer->keyboard_length - explorer->keyboard_cursor + 1U);
    memcpy(explorer->keyboard_value + explorer->keyboard_cursor, text, length);
    explorer->keyboard_length += length;
    explorer->keyboard_cursor += length;
    explorer->keyboard_anchor = explorer->keyboard_cursor;
    keyboard_sync_input(explorer);
    keyboard_update_feedback(explorer);
}

static void keyboard_backspace(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL) {
        return;
    }
    if (explorer->keyboard_selected != 0U) {
        keyboard_remove_selection(explorer);
    }
    else if (explorer->keyboard_cursor > 0U) {
        const size_t start = keyboard_utf8_previous(explorer->keyboard_value,
                                                    explorer->keyboard_cursor);
        memmove(explorer->keyboard_value + start,
                explorer->keyboard_value + explorer->keyboard_cursor,
                explorer->keyboard_length - explorer->keyboard_cursor + 1U);
        explorer->keyboard_length -= explorer->keyboard_cursor - start;
        explorer->keyboard_cursor = start;
        explorer->keyboard_anchor = start;
    }
    keyboard_sync_input(explorer);
    keyboard_update_feedback(explorer);
}

static void keyboard_move(furnace_hmi_operator_screens_t *explorer, int direction)
{
    if (explorer == NULL) {
        return;
    }
    if (explorer->keyboard_selected != 0U) {
        explorer->keyboard_cursor = direction < 0
            ? (explorer->keyboard_cursor < explorer->keyboard_anchor
                ? explorer->keyboard_cursor : explorer->keyboard_anchor)
            : (explorer->keyboard_cursor > explorer->keyboard_anchor
                ? explorer->keyboard_cursor : explorer->keyboard_anchor);
        explorer->keyboard_anchor = explorer->keyboard_cursor;
        explorer->keyboard_selected = 0U;
    }
    else if (direction < 0) {
        explorer->keyboard_cursor = keyboard_utf8_previous(
            explorer->keyboard_value, explorer->keyboard_cursor);
    }
    else {
        explorer->keyboard_cursor = keyboard_utf8_next(
            explorer->keyboard_value, explorer->keyboard_cursor,
            explorer->keyboard_length);
    }
    explorer->keyboard_anchor = explorer->keyboard_cursor;
    keyboard_sync_input(explorer);
}

static bool keyboard_parse_number(
    const furnace_hmi_operator_screens_t *explorer,
    int32_t *value_out
)
{
    if (explorer == NULL || value_out == NULL || explorer->keyboard_length == 0U) {
        return false;
    }
    size_t position = 0U;
    bool negative = false;
    if (explorer->keyboard_value[position] == '-' ||
        explorer->keyboard_value[position] == '+') {
        negative = explorer->keyboard_value[position] == '-';
        ++position;
    }
    bool decimal = false;
    bool digits = false;
    size_t fractional_digits = 0U;
    int64_t integer_part = 0;
    int64_t fractional_part = 0;
    while (position < explorer->keyboard_length) {
        const unsigned char character = (unsigned char)explorer->keyboard_value[position++];
        if (isdigit(character)) {
            digits = true;
            if (decimal) {
                if (++fractional_digits > 1U) {
                    return false;
                }
                fractional_part = character - '0';
            }
            else {
                integer_part = integer_part * 10 + character - '0';
                if (integer_part > INT32_MAX) {
                    return false;
                }
            }
        }
        else if (character == decimal_separator() && !decimal) {
            decimal = true;
        }
        else {
            return false;
        }
    }
    if (!digits || (!explorer->keyboard_rate_tenths && fractional_part != 0)) {
        return false;
    }
    int64_t value = explorer->keyboard_rate_tenths
        ? integer_part * 10 + fractional_part : integer_part;
    if (negative) {
        value = -value;
    }
    if (value < explorer->keyboard_minimum || value > explorer->keyboard_maximum ||
        (explorer->keyboard_step > 0 &&
         (value - explorer->keyboard_minimum) % explorer->keyboard_step != 0)) {
        return false;
    }
    *value_out = (int32_t)value;
    return true;
}

static bool keyboard_value_is_valid(const furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->keyboard_mode == 0U) {
        return false;
    }
    if (explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_NUMBER) {
        int32_t value;
        return keyboard_parse_number(explorer, &value);
    }
    bool has_non_space = false;
    for (size_t index = 0U; index < explorer->keyboard_length; ++index) {
        const unsigned char character = (unsigned char)explorer->keyboard_value[index];
        if (character < 0x20U || character == 0x7FU) {
            return false;
        }
        if (!isspace(character)) {
            has_non_space = true;
        }
    }
    return has_non_space && keyboard_utf8_character_count(
        explorer->keyboard_value, explorer->keyboard_length) <= OPERATOR_KEYBOARD_TEXT_LIMIT;
}

static void keyboard_update_feedback(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->keyboard_hint == NULL ||
        !lv_obj_is_valid(explorer->keyboard_hint)) {
        return;
    }
    const bool valid = keyboard_value_is_valid(explorer);
    if (!valid) {
        lv_label_set_text(
            explorer->keyboard_hint,
            explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_TEXT
                ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ENTER_NAME)
                : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_INVALID_NUMBER));
        lv_obj_set_style_text_color(explorer->keyboard_hint, OPERATOR_PROGRAM_DELETE_TEXT, LV_PART_MAIN);
    }
    else if (explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_TEXT) {
        lv_label_set_text(explorer->keyboard_hint,
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_APPLY_HINT));
        lv_obj_set_style_text_color(explorer->keyboard_hint, OPERATOR_MUTED, LV_PART_MAIN);
    }
    else {
        char range[96];
        if (explorer->keyboard_rate_tenths != 0U) {
            /* Tenths are entered and stated as decimals, never as raw tenths (M21-7d). */
            char low[24];
            char high[24];
            char step[24];
            format_keyboard_value(low, sizeof(low), explorer->keyboard_minimum, true);
            format_keyboard_value(high, sizeof(high), explorer->keyboard_maximum, true);
            format_keyboard_value(step, sizeof(step), explorer->keyboard_step, true);
            (void)snprintf(range, sizeof(range), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_RANGE_TEXT_FORMAT),
                           low, high, step);
        }
        else {
            (void)snprintf(range, sizeof(range),
                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_RANGE_FORMAT),
                           (long)explorer->keyboard_minimum,
                           (long)explorer->keyboard_maximum,
                           (long)explorer->keyboard_step);
        }
        lv_label_set_text(explorer->keyboard_hint, range);
        lv_obj_set_style_text_color(explorer->keyboard_hint, OPERATOR_MUTED, LV_PART_MAIN);
    }
    if (explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_TEXT &&
        explorer->keyboard_count != NULL && lv_obj_is_valid(explorer->keyboard_count)) {
        char count[24];
        (void)snprintf(count, sizeof(count),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_COUNT_FORMAT),
                       (unsigned int)keyboard_utf8_character_count(explorer->keyboard_value,
                                                                  explorer->keyboard_length),
                       (unsigned int)OPERATOR_KEYBOARD_TEXT_LIMIT);
        lv_label_set_text(explorer->keyboard_count, count);
    }
    if (explorer->keyboard_apply != NULL && lv_obj_is_valid(explorer->keyboard_apply)) {
        if (valid) {
            lv_obj_clear_state(explorer->keyboard_apply, LV_STATE_DISABLED);
        }
        else {
            lv_obj_add_state(explorer->keyboard_apply, LV_STATE_DISABLED);
        }
    }
}

static lv_obj_t *keyboard_add_button(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    const char *text,
    size_t length,
    uint8_t action,
    operator_tone_t tone,
    bool function_key,
    bool disabled
)
{
    if (explorer == NULL || parent == NULL || text == NULL ||
        explorer->keyboard_button_count >= FURNACE_HMI_OPERATOR_KEYBOARD_BUTTON_COUNT ||
        length >= sizeof(explorer->keyboard_buttons[0].text)) {
        return NULL;
    }
    lv_obj_t *button = lv_button_create(parent);
    if (button == NULL) {
        return NULL;
    }
    lv_obj_set_width(button, 0);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, lv_pct(100));
    lv_obj_set_style_min_height(button, OPERATOR_KEY_MIN_HEIGHT, LV_PART_MAIN);
    furnace_hmi_operator_keyboard_button_t *slot =
        &explorer->keyboard_buttons[explorer->keyboard_button_count++];
    slot->explorer = explorer;
    slot->action = action;
    memcpy(slot->text, text, length);
    slot->text[length] = 0;
    const char *caption = action == OPERATOR_KEYBOARD_BUTTON_INSERT && strcmp(slot->text, " ") == 0
        ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_SPACE) : slot->text;
    lv_obj_t *label = create_label(button, caption,
                                   function_key ? &furnace_hmi_font_regular_14 : &furnace_hmi_font_regular_20,
                                   OPERATOR_TEXT);
    if (label == NULL) {
        --explorer->keyboard_button_count;
        lv_obj_delete(button);
        return NULL;
    }
    if (function_key && strcmp(text, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_BACKSPACE)) == 0) {
        lv_obj_set_style_text_letter_space(label, -1, LV_PART_MAIN);
    }
    lv_obj_center(label);
    configure_button(button, tone);
    operator_theme_set_edge_side(button, OPERATOR_EDGE_TOP);
    if (strcmp(slot->text, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CAPS)) == 0) {
        (void)add_button_icon(button, FURNACE_HMI_ICON_SHIFT, OPERATOR_ICON_START, OPERATOR_ICON_SIZE);
    }
    else if (strcmp(slot->text, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_BACKSPACE)) == 0) {
        (void)add_button_icon(button, FURNACE_HMI_ICON_BACKSPACE, OPERATOR_ICON_START, OPERATOR_ICON_SIZE);
    }
    else if (strcmp(slot->text, LV_SYMBOL_LEFT) == 0 || strcmp(slot->text, LV_SYMBOL_RIGHT) == 0) {
        (void)add_button_icon(button,
                              strcmp(slot->text, LV_SYMBOL_LEFT) == 0 ? FURNACE_HMI_ICON_ARROW_LEFT
                                                                      : FURNACE_HMI_ICON_ARROW_RIGHT,
                              OPERATOR_ICON_ONLY, OPERATOR_ICON_ONLY_SIZE);
    }
    lv_obj_set_width(button, 0);
    lv_obj_set_height(button, lv_pct(100));
    if (disabled) {
        /* Unavailable keys recede rather than looking highlighted: override the
         * default theme's disabled recolor, which lightens the key. */
        const lv_style_selector_t disabled_main =
            (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_DISABLED;
        lv_obj_add_state(button, LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(button, operator_color(FURNACE_HMI_COLOR_KEY_DISABLED), disabled_main);
        lv_obj_set_style_recolor_opa(button, LV_OPA_TRANSP, disabled_main);
        lv_obj_set_style_text_color(label, OPERATOR_MUTED, LV_PART_MAIN);
        lv_obj_set_style_text_opa(label, LV_OPA_50, LV_PART_MAIN);
    }
    lv_obj_add_event_cb(button, keyboard_button_event, LV_EVENT_CLICKED, slot);
    return button;
}

/* A keyboard row that shares the layout height equally with its siblings. */
static lv_obj_t *keyboard_add_row(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *row = create_transparent_container(explorer->keyboard_layout);
    if (row == NULL) {
        return NULL;
    }
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 1);
    lv_obj_set_flex_grow(row, 1);
    lv_obj_set_style_min_height(row, OPERATOR_KEY_MIN_HEIGHT, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 6, LV_PART_MAIN);
    return row;
}

static bool keyboard_add_text_row(
    furnace_hmi_operator_screens_t *explorer,
    const char *characters,
    uint8_t row_index
)
{
    lv_obj_t *row = keyboard_add_row(explorer);
    if (row == NULL) {
        return false;
    }
    if (row_index == 3U) {
        const char *function = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CAPS);
        const operator_tone_t tone = explorer->keyboard_shift != 0U
            ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_NEUTRAL;
        lv_obj_t *function_button = keyboard_add_button(
            explorer, row, function, strlen(function),
            OPERATOR_KEYBOARD_BUTTON_SHIFT,
            tone, true, false);
        if (function_button == NULL) {
            return false;
        }
        lv_obj_set_flex_grow(function_button, 3);
    }
    const size_t character_length = strlen(characters);
    size_t position = 0U;
    while (position < character_length) {
        size_t length = keyboard_utf8_sequence_length((unsigned char)characters[position]);
        if (length > character_length - position) {
            length = 1U;
        }
        char label[8];
        memcpy(label, characters + position, length);
        label[length] = 0;
        lv_obj_t *key = keyboard_add_button(explorer, row, label, length,
                                            OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY,
                                            false, false);
        if (key == NULL) {
            return false;
        }
        lv_obj_set_flex_grow(key, 2);
        position += length;
    }
    if (row_index == 3U) {
        /* Delete sits after m, mirroring Caps, so the row has no empty slots. */
        lv_obj_t *delete_key = keyboard_add_button(
            explorer, row, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_BACKSPACE),
            strlen(ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_BACKSPACE)),
            OPERATOR_KEYBOARD_BUTTON_BACKSPACE, OPERATOR_TONE_DANGER, true, false);
        if (delete_key == NULL) {
            return false;
        }
        lv_obj_set_flex_grow(delete_key, 3);
    }
    return true;
}

/* Bottom row of the text keyboard on a 20-column grid, as on the web:
 * Cancel | Clear | gap | Space | left | right | gap | Apply. */
static const int32_t keyboard_bottom_columns[] = {
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_TEMPLATE_LAST
};
static const int32_t keyboard_single_row[] = { LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
static const int32_t keyboard_number_columns[] = {
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
};
static const int32_t keyboard_number_rows[] = {
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
};

typedef struct {
    const char *text;
    uint8_t action;
    operator_tone_t tone;
    bool function_key;
    uint8_t column;
    uint8_t column_span;
    uint8_t row;
    uint8_t row_span;
} operator_grid_key_t;

static lv_obj_t *keyboard_add_grid(
    furnace_hmi_operator_screens_t *explorer,
    const int32_t *columns,
    const int32_t *rows,
    uint8_t grow
)
{
    lv_obj_t *grid = create_transparent_container(explorer->keyboard_layout);
    if (grid == NULL) {
        return NULL;
    }
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, 1);
    lv_obj_set_flex_grow(grid, grow);
    lv_obj_set_style_min_height(grid, OPERATOR_KEY_MIN_HEIGHT * grow, LV_PART_MAIN);
    lv_obj_set_grid_dsc_array(grid, columns, rows);
    lv_obj_set_style_pad_column(grid, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_row(grid, 6, LV_PART_MAIN);
    return grid;
}

static lv_obj_t *keyboard_add_grid_keys(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *grid,
    const operator_grid_key_t *keys,
    size_t count
)
{
    lv_obj_t *apply = NULL;
    for (size_t index = 0U; index < count; ++index) {
        const operator_grid_key_t *key = &keys[index];
        const bool disabled = key->text[0] == decimal_separator() && key->text[1] == '\0' &&
                              explorer->keyboard_rate_tenths == 0U;
        lv_obj_t *button = keyboard_add_button(explorer, grid, key->text, strlen(key->text),
                                               key->action, key->tone, key->function_key, disabled);
        if (button == NULL) {
            return NULL;
        }
        lv_obj_set_grid_cell(button, LV_GRID_ALIGN_STRETCH, key->column, key->column_span,
                             LV_GRID_ALIGN_STRETCH, key->row, key->row_span);
        if (key->action == OPERATOR_KEYBOARD_BUTTON_APPLY) {
            apply = button;
        }
    }
    return apply;
}

static bool keyboard_render(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->keyboard_layout == NULL) {
        return false;
    }
    if (lv_obj_is_valid(explorer->keyboard_layout)) {
        lv_obj_clean(explorer->keyboard_layout);
    }
    explorer->keyboard_button_count = 0U;
    explorer->keyboard_apply = NULL;
    const char *cancel = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL);
    const char *clear = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR);
    const char *apply = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_APPLY);
    const char *backspace = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_BACKSPACE);
    if (explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_TEXT) {
        const bool cyrillic = explorer->keyboard_cyrillic_enabled && explorer->keyboard_cyrillic != 0U;
        const furnace_hmi_ui_string_id_t *rows = cyrillic
            ? (explorer->keyboard_shift != 0U ? keyboard_cyrillic_shift_rows : keyboard_cyrillic_rows)
            : (explorer->keyboard_shift != 0U ? keyboard_shift_rows : keyboard_rows);
        for (uint8_t row = 0U; row < sizeof(keyboard_rows) / sizeof(keyboard_rows[0]); ++row) {
            if (!keyboard_add_text_row(explorer, ui_string(rows[row]), row)) {
                return false;
            }
        }
        lv_obj_t *bottom = keyboard_add_grid(explorer, keyboard_bottom_columns, keyboard_single_row, 1);
        if (bottom == NULL) {
            return false;
        }
        /* The layout key takes the left gap column and one column of Space, and only when enabled. */
        const bool layout_key = explorer->keyboard_cyrillic_enabled;
        const char *layout_label = ui_string(cyrillic ? FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ABC
                                                      : FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CYRILLIC);
        const operator_grid_key_t keys[] = {
            { cancel, OPERATOR_KEYBOARD_BUTTON_CANCEL, OPERATOR_TONE_PRIMARY, true, 0U, 3U, 0U, 1U },
            { clear, OPERATOR_KEYBOARD_BUTTON_CLEAR, OPERATOR_TONE_DANGER, true, 3U, 3U, 0U, 1U },
            { " ", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, true,
              layout_key ? 8U : 7U, layout_key ? 4U : 5U, 0U, 1U },
            { LV_SYMBOL_LEFT, OPERATOR_KEYBOARD_BUTTON_MOVE_LEFT, OPERATOR_TONE_KEY, true, 12U, 2U, 0U, 1U },
            { LV_SYMBOL_RIGHT, OPERATOR_KEYBOARD_BUTTON_MOVE_RIGHT, OPERATOR_TONE_KEY, true, 14U, 2U, 0U, 1U },
            { apply, OPERATOR_KEYBOARD_BUTTON_APPLY, OPERATOR_TONE_PRIMARY, true, 17U, 3U, 0U, 1U },
            { layout_label, OPERATOR_KEYBOARD_BUTTON_LAYOUT, OPERATOR_TONE_KEY, true, 6U, 2U, 0U, 1U },
        };
        const size_t key_count = layout_key ? sizeof(keys) / sizeof(keys[0]) : sizeof(keys) / sizeof(keys[0]) - 1U;
        explorer->keyboard_apply = keyboard_add_grid_keys(explorer, bottom, keys, key_count);
        return explorer->keyboard_apply != NULL;
    }
    /* Numeric keypad (web): Delete spans two rows, 0 spans two columns; no
     * sign key, and the decimal key only where the value takes tenths. */
    lv_obj_t *grid = keyboard_add_grid(explorer, keyboard_number_columns, keyboard_number_rows, 4);
    lv_obj_t *actions = keyboard_add_grid(explorer, keyboard_number_columns, keyboard_single_row, 1);
    if (grid == NULL || actions == NULL) {
        return false;
    }
    const operator_grid_key_t keys[] = {
        { "7", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 0U, 1U, 0U, 1U },
        { "8", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 1U, 1U, 0U, 1U },
        { "9", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 2U, 1U, 0U, 1U },
        { backspace, OPERATOR_KEYBOARD_BUTTON_BACKSPACE, OPERATOR_TONE_DANGER, true, 3U, 1U, 0U, 2U },
        { "4", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 0U, 1U, 1U, 1U },
        { "5", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 1U, 1U, 1U, 1U },
        { "6", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 2U, 1U, 1U, 1U },
        { "1", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 0U, 1U, 2U, 1U },
        { "2", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 1U, 1U, 2U, 1U },
        { "3", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 2U, 1U, 2U, 1U },
        { ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECIMAL_SEPARATOR), OPERATOR_KEYBOARD_BUTTON_INSERT,
          OPERATOR_TONE_KEY, false, 3U, 1U, 2U, 1U },
        { "0", OPERATOR_KEYBOARD_BUTTON_INSERT, OPERATOR_TONE_KEY, false, 0U, 2U, 3U, 1U },
        { LV_SYMBOL_LEFT, OPERATOR_KEYBOARD_BUTTON_MOVE_LEFT, OPERATOR_TONE_KEY, true, 2U, 1U, 3U, 1U },
        { LV_SYMBOL_RIGHT, OPERATOR_KEYBOARD_BUTTON_MOVE_RIGHT, OPERATOR_TONE_KEY, true, 3U, 1U, 3U, 1U },
    };
    const operator_grid_key_t action_keys[] = {
        { cancel, OPERATOR_KEYBOARD_BUTTON_CANCEL, OPERATOR_TONE_PRIMARY, true, 0U, 1U, 0U, 1U },
        { clear, OPERATOR_KEYBOARD_BUTTON_CLEAR, OPERATOR_TONE_DANGER, true, 1U, 1U, 0U, 1U },
        { apply, OPERATOR_KEYBOARD_BUTTON_APPLY, OPERATOR_TONE_PRIMARY, true, 2U, 2U, 0U, 1U },
    };
    if (keyboard_add_grid_keys(explorer, grid, keys, sizeof(keys) / sizeof(keys[0])) != NULL ||
        explorer->keyboard_button_count != sizeof(keys) / sizeof(keys[0])) {
        return false;
    }
    explorer->keyboard_apply = keyboard_add_grid_keys(
        explorer, actions, action_keys, sizeof(action_keys) / sizeof(action_keys[0]));
    return explorer->keyboard_apply != NULL;
}

static bool keyboard_open(
    furnace_hmi_operator_screens_t *explorer,
    uint8_t mode,
    const char *title,
    const char *value,
    uint8_t target,
    uint8_t stage,
    int32_t minimum,
    int32_t maximum,
    int32_t step,
    bool rate_tenths
)
{
    if (explorer == NULL || title == NULL || value == NULL) {
        return false;
    }
    clear_modal(explorer);
    explorer->keyboard_mode = mode;
    explorer->keyboard_target = target;
    explorer->keyboard_stage = stage;
    explorer->keyboard_shift = 0U;
    explorer->keyboard_cyrillic = 0U;
    explorer->keyboard_selected = 1U;
    explorer->keyboard_minimum = minimum;
    explorer->keyboard_maximum = maximum;
    explorer->keyboard_step = step;
    explorer->keyboard_rate_tenths = rate_tenths ? 1U : 0U;
    copy_text_bounded(explorer->keyboard_value, sizeof(explorer->keyboard_value), value);
    explorer->keyboard_length = strlen(explorer->keyboard_value);
    explorer->keyboard_cursor = explorer->keyboard_length;
    explorer->keyboard_anchor = 0U;

    lv_obj_t *overlay = lv_obj_create(explorer->root);
    if (overlay == NULL) {
        clear_modal(explorer);
        return false;
    }
    explorer->modal = overlay;
    lv_obj_set_width(overlay, lv_pct(100));
    const int32_t root_height = lv_obj_get_height(explorer->root);
    lv_obj_set_height(overlay, root_height);
    operator_theme_background(overlay, FURNACE_HMI_COLOR_SCRIM, LV_PART_MAIN);
    lv_obj_set_style_border_width(overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(overlay, 12, LV_PART_MAIN);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_FLOATING);
    remove_scroll(overlay);

    lv_obj_t *panel = create_panel(overlay, false);
    if (panel == NULL) {
        clear_modal(explorer);
        return false;
    }
    const int32_t root_width = lv_obj_get_width(explorer->root);
    const int32_t full_width = root_width > 24 ? root_width - 24 : root_width;
    lv_obj_set_width(panel, mode == OPERATOR_KEYBOARD_MODE_TEXT || full_width < OPERATOR_NUMERIC_KEYPAD_WIDTH
                                ? full_width : OPERATOR_NUMERIC_KEYPAD_WIDTH);
    lv_obj_set_height(panel, lv_pct(100));
    lv_obj_set_style_pad_all(panel, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_row(panel, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_center(panel);
    lv_obj_t *heading = create_transparent_container(panel);
    lv_obj_t *input = lv_textarea_create(panel);
    explorer->keyboard_input = input;
    lv_obj_t *hint = create_label(panel, "", &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    explorer->keyboard_hint = hint;
    if (heading == NULL || input == NULL || hint == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_width(heading, lv_pct(100));
    lv_obj_set_height(heading, 24);
    lv_obj_set_flex_flow(heading, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(heading, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *heading_title = create_label(
        heading, title, &furnace_hmi_font_semibold_18, OPERATOR_TEXT);
    /* Text entry shows a live "length / limit" count; numbers name the mode. */
    lv_obj_t *heading_count = create_label(
        heading,
        mode == OPERATOR_KEYBOARD_MODE_TEXT
            ? "" : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_NUMERIC_ENTRY),
        &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    explorer->keyboard_count = heading_count;
    if (heading_title == NULL || heading_count == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_flex_grow(heading_title, 1);
    lv_obj_set_style_text_align(heading_count, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    /* Recessed well with an amber bottom edge, centred text, an amber caret
     * and an amber-tinted selection, as on the web. */
    lv_obj_set_width(input, lv_pct(100));
    lv_obj_set_height(input, 46);
    lv_obj_set_style_bg_color(input, OPERATOR_THEME_WELL, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(input, LV_OPA_COVER, LV_PART_MAIN);
    operator_theme_border(input, FURNACE_HMI_COLOR_HAIRLINE, LV_PART_MAIN);
    lv_obj_set_style_border_width(input, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(input, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(input, 0, LV_PART_MAIN);
    const lv_style_selector_t focused = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_FOCUSED;
    lv_obj_set_style_outline_width(input, 0, focused);
    operator_theme_border(input, FURNACE_HMI_COLOR_HAIRLINE, focused);
    lv_obj_set_style_text_color(input, OPERATOR_TEXT, LV_PART_MAIN);
    lv_obj_set_style_text_font(input, &furnace_hmi_font_regular_22, LV_PART_MAIN);
    lv_obj_set_style_text_align(input, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(input, 9, LV_PART_MAIN);
    lv_obj_set_style_border_color(input, OPERATOR_THEME_AMBER, LV_PART_CURSOR);
    lv_obj_set_style_border_width(input, 2, LV_PART_CURSOR);
    lv_obj_set_style_border_side(input, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
    lv_obj_set_style_anim_duration(input, 530, LV_PART_CURSOR);
    lv_obj_t *input_label = lv_textarea_get_label(input);
    lv_obj_set_style_bg_color(input_label, operator_color(FURNACE_HMI_COLOR_SELECTION_SOLID), LV_PART_SELECTED);
    lv_obj_set_style_text_color(input_label, OPERATOR_TEXT, LV_PART_SELECTED);
    operator_theme_edge(input, OPERATOR_TONE_PRIMARY, OPERATOR_EDGE_BOTTOM);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_cursor_click_pos(input, false);
    lv_textarea_set_text_selection(input, false);
    lv_textarea_set_max_length(input, mode == OPERATOR_KEYBOARD_MODE_TEXT ? OPERATOR_KEYBOARD_TEXT_LIMIT : 24U);
    keyboard_sync_input(explorer);
    lv_obj_set_width(hint, lv_pct(100));
    lv_obj_set_height(hint, 16);
    explorer->keyboard_layout = create_transparent_container(panel);
    if (explorer->keyboard_layout == NULL) {
        clear_modal(explorer);
        return false;
    }
    /* Keys take all remaining panel height instead of leaving an empty band. */
    lv_obj_set_width(explorer->keyboard_layout, lv_pct(100));
    lv_obj_set_height(explorer->keyboard_layout, 1);
    lv_obj_set_flex_grow(explorer->keyboard_layout, 1);
    lv_obj_set_style_pad_top(explorer->keyboard_layout, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(explorer->keyboard_layout, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(explorer->keyboard_layout, 6, LV_PART_MAIN);
    if (!keyboard_render(explorer)) {
        clear_modal(explorer);
        return false;
    }
    keyboard_update_feedback(explorer);
    return true;
}

static void format_keyboard_value(char *buffer, size_t capacity, int32_t value, bool rate_tenths)
{
    if (rate_tenths) {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECIMAL_FORMAT), (long)(value / 10),
                       (long)(value < 0 ? -(value % 10) : value % 10));
    }
    else {
        (void)snprintf(buffer, capacity, "%ld", (long)value);
    }
}

static bool keyboard_open_text(
    furnace_hmi_operator_screens_t *explorer,
    const char *title,
    const char *value,
    uint8_t target,
    uint8_t stage
)
{
    return keyboard_open(explorer, OPERATOR_KEYBOARD_MODE_TEXT, title, value,
                          target, stage, 0, 0, 0, false);
}

static void change_planning_reference(furnace_hmi_operator_screens_t *explorer, int32_t decicelsius);
static void change_recording_interval(furnace_hmi_operator_screens_t *explorer, int32_t seconds);

static bool keyboard_open_number(
    furnace_hmi_operator_screens_t *explorer,
    const char *title,
    int32_t value,
    uint8_t target,
    uint8_t stage,
    int32_t minimum,
    int32_t maximum,
    int32_t step,
    bool rate_tenths
)
{
    char formatted[32];
    format_keyboard_value(formatted, sizeof(formatted), value, rate_tenths);
    return keyboard_open(explorer, OPERATOR_KEYBOARD_MODE_NUMBER, title, formatted,
                         target, stage, minimum, maximum, step, rate_tenths);
}

static void keyboard_apply_value(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || !keyboard_value_is_valid(explorer)) {
        return;
    }
    int32_t numeric_value = 0;
    if (explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_NUMBER &&
        !keyboard_parse_number(explorer, &numeric_value)) {
        return;
    }
    const uint8_t target = explorer->keyboard_target;
    const uint8_t stage = explorer->keyboard_stage;
    if (target == OPERATOR_KEYBOARD_TARGET_PROGRAM_NAME) {
        if (explorer->program_editor_active) {
            if (strcmp(explorer->program_editor_name, explorer->keyboard_value) != 0) {
                explorer->program_editor_dirty = true;
            }
            copy_text_bounded(explorer->program_editor_name,
                              sizeof(explorer->program_editor_name), explorer->keyboard_value);
        } else {
            explorer->programs[explorer->selected_program].revision++;
            copy_text_bounded(explorer->program_name_overrides[explorer->selected_program],
                              FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY, explorer->keyboard_value);
        }
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_STAGE_NAME &&
             stage < FURNACE_HMI_OPERATOR_MAX_STAGES) {
        store_selected_stage_draft(explorer);
        copy_text_bounded(explorer->staged_names[stage], FURNACE_HMI_OPERATOR_NAME_CAPACITY,
                          explorer->keyboard_value);
        explorer->staged_name_valid[stage] = true;
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_DRAFT_TARGET) {
        explorer->draft_target_c = numeric_value;
        drop_fill(explorer); /* WI-A06: the operator's own value now (review D1) */
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_DRAFT_RATE) {
        explorer->draft_rate_tenths_c_per_minute = numeric_value;
        drop_fill(explorer); /* WI-A06: the operator's own value now (review D1) */
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_DRAFT_DURATION) {
        /* A Hold's duration is the operator's; a Heating one asks the controller for its rate. */
        if (explorer->draft_stage_kind == OPERATOR_DRAFT_STAGE_HOLD) {
            explorer->draft_duration_minutes = numeric_value;
        }
        else {
            request_fill(explorer, numeric_value);
        }
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_STAGE_POSITION && numeric_value >= 1) {
        stage_session_move(explorer, (size_t)numeric_value - 1U);
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_MANUAL_TARGET) {
        explorer->manual_target_c = numeric_value;
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_MANUAL_RATE) {
        explorer->manual_rate_tenths_c_per_minute = numeric_value;
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_PLANNING_REFERENCE) {
        change_planning_reference(explorer, numeric_value);
    }
    else if (target == OPERATOR_KEYBOARD_TARGET_RECORDING_INTERVAL) {
        change_recording_interval(explorer, numeric_value);
    }
    const bool manual_value = target == OPERATOR_KEYBOARD_TARGET_MANUAL_TARGET ||
        target == OPERATOR_KEYBOARD_TARGET_MANUAL_RATE;
    clear_modal(explorer);
    if (manual_value) {
        manual_value_changed(explorer);
        (void)update_manual_prediction(explorer);
    }
    else {
        (void)rebuild_page(explorer);
    }
}

static void keyboard_handle_button(const furnace_hmi_operator_keyboard_button_t *button)
{
    if (button == NULL || button->explorer == NULL || button->explorer->modal == NULL) {
        return;
    }
    furnace_hmi_operator_screens_t *explorer = button->explorer;
    switch (button->action) {
    case OPERATOR_KEYBOARD_BUTTON_INSERT:
        keyboard_insert(explorer, button->text, strlen(button->text));
        if (explorer->keyboard_mode == OPERATOR_KEYBOARD_MODE_TEXT &&
            explorer->keyboard_shift != 0U) {
            explorer->keyboard_shift = 0U;
            (void)keyboard_render(explorer);
            keyboard_sync_input(explorer);
            keyboard_update_feedback(explorer);
        }
        break;
    case OPERATOR_KEYBOARD_BUTTON_BACKSPACE:
        keyboard_backspace(explorer);
        break;
    case OPERATOR_KEYBOARD_BUTTON_MOVE_LEFT:
        keyboard_move(explorer, -1);
        break;
    case OPERATOR_KEYBOARD_BUTTON_MOVE_RIGHT:
        keyboard_move(explorer, 1);
        break;
    case OPERATOR_KEYBOARD_BUTTON_CLEAR:
        explorer->keyboard_value[0] = 0;
        explorer->keyboard_length = 0U;
        explorer->keyboard_cursor = 0U;
        explorer->keyboard_anchor = 0U;
        explorer->keyboard_selected = 0U;
        keyboard_sync_input(explorer);
        keyboard_update_feedback(explorer);
        break;
    case OPERATOR_KEYBOARD_BUTTON_SHIFT:
        explorer->keyboard_shift = explorer->keyboard_shift == 0U ? 1U : 0U;
        (void)keyboard_render(explorer);
        keyboard_sync_input(explorer);
        keyboard_update_feedback(explorer);
        break;
    case OPERATOR_KEYBOARD_BUTTON_LAYOUT:
        if (explorer->keyboard_cyrillic_enabled) {
            explorer->keyboard_cyrillic = explorer->keyboard_cyrillic == 0U ? 1U : 0U;
            (void)keyboard_render(explorer);
            keyboard_sync_input(explorer);
            keyboard_update_feedback(explorer);
        }
        break;
    case OPERATOR_KEYBOARD_BUTTON_CANCEL:
        clear_modal(explorer);
        break;
    case OPERATOR_KEYBOARD_BUTTON_APPLY:
        keyboard_apply_value(explorer);
        break;
    default:
        break;
    }
}

static void keyboard_deferred_button(void *user_data)
{
    keyboard_handle_button((const furnace_hmi_operator_keyboard_button_t *)user_data);
}

static void keyboard_button_event(lv_event_t *event)
{
    const furnace_hmi_operator_keyboard_button_t *button = lv_event_get_user_data(event);
    if (button == NULL || button->explorer == NULL || button->explorer->modal == NULL) {
        return;
    }
    lv_async_call(keyboard_deferred_button, (void *)button);
}

static int32_t dialog_width(const furnace_hmi_operator_screens_t *explorer)
{
    const int32_t available = lv_obj_get_width(explorer->root) - 24;
    return available < OPERATOR_DIALOG_WIDTH ? available : OPERATOR_DIALOG_WIDTH;
}

/* Dialog footer buttons share the row equally, 112..220 px (web footer). */
static void size_dialog_button(lv_obj_t *button)
{
    lv_obj_set_width(button, 0);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, OPERATOR_DIALOG_BUTTON_HEIGHT);
    lv_obj_set_style_min_width(button, 112, LV_PART_MAIN);
    lv_obj_set_style_max_width(button, 220, LV_PART_MAIN);
}

/* A lone footer button is 220 px and centred, as on the web. LVGL leaves the
 * space a capped flex-grow item gives up at the end, so it gets a fixed width. */
static void centre_lone_dialog_button(lv_obj_t *actions)
{
    if (actions != NULL && lv_obj_get_child_count(actions) == 1U) {
        lv_obj_t *button = lv_obj_get_child(actions, 0);
        lv_obj_set_flex_grow(button, 0);
        lv_obj_set_width(button, 220);
    }
}

static bool open_dialog(
    furnace_hmi_operator_screens_t *explorer,
    const char *title_text,
    const char *detail_text,
    operator_action_t primary_action,
    const char *primary_text,
    operator_tone_t primary_tone
)
{
    clear_modal(explorer);
    lv_obj_t *overlay = lv_obj_create(explorer->root);
    if (overlay == NULL) {
        return false;
    }
    explorer->modal = overlay;
    lv_obj_set_width(overlay, lv_pct(100));
    lv_obj_set_height(overlay, lv_obj_get_height(explorer->root) - (explorer->page == FURNACE_HMI_OPERATOR_PAGE_RUNNING ? (explorer->state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL ? 152 : 92) : 0));
    operator_theme_background(overlay, FURNACE_HMI_COLOR_SCRIM, LV_PART_MAIN);
    lv_obj_set_style_border_width(overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(overlay, 0, LV_PART_MAIN);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_FLOATING);
    remove_scroll(overlay);

    lv_obj_t *dialog = create_panel(overlay, true);
    if (dialog == NULL) {
        clear_modal(explorer);
        return false;
    }
    operator_theme_dialog(dialog, primary_tone == OPERATOR_TONE_DANGER);
    lv_obj_set_size(dialog, dialog_width(explorer), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(dialog, OPERATOR_DIALOG_PADDING, LV_PART_MAIN);
    lv_obj_set_style_pad_row(dialog, OPERATOR_DIALOG_GAP, LV_PART_MAIN);
    lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);
    lv_obj_center(dialog);
    lv_obj_t *title = create_label(dialog, title_text, &furnace_hmi_font_semibold_20, OPERATOR_TEXT);
    lv_obj_t *detail = create_label(dialog, detail_text, &furnace_hmi_font_regular_14, OPERATOR_TEXT);
    lv_obj_t *actions = create_transparent_container(dialog);
    mark_edge_row(actions, OPERATOR_EDGE_TOP);
    if (title == NULL || detail == NULL || actions == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(detail, lv_pct(100));
    if (detail_text[0] == '\0') {
        lv_obj_add_flag(detail, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_width(actions, lv_pct(100));
    lv_obj_set_height(actions, OPERATOR_DIALOG_BUTTON_HEIGHT);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(actions, 8, LV_PART_MAIN);
    /* Information only (no action besides dismissing) closes; a choice is cancelled. */
    const bool information = primary_action == OPERATOR_ACTION_CLOSE_MODAL;
    const char *dismiss_text = information && primary_text != NULL ? primary_text
        : ui_string(information ? FURNACE_HMI_UI_STRING_UI_LAB_CLOSE : FURNACE_HMI_UI_STRING_UI_LAB_CANCEL);
    lv_obj_t *cancel = create_modal_button(
        explorer,
        actions,
        dismiss_text,
        OPERATOR_TONE_PRIMARY,
        OPERATOR_ACTION_CLOSE_MODAL,
        0
    );
    if (cancel == NULL) {
        clear_modal(explorer);
        return false;
    }
    size_dialog_button(cancel);
    if (primary_action != OPERATOR_ACTION_CLOSE_MODAL && primary_text != NULL) {
        lv_obj_t *primary = create_modal_button(
            explorer,
            actions,
            primary_text,
            primary_tone,
            primary_action,
            0
        );
        if (primary == NULL) {
            clear_modal(explorer);
            return false;
        }
        size_dialog_button(primary);
    }
    centre_lone_dialog_button(actions);
    return true;
}

/* Controller alerts (web CONTROLLER_ALERTS). Close is a local dismissal only:
 * it is not an acknowledgement, and the fault stays on Running and in Device. */
enum {
    OPERATOR_ALERT_NONE = 0,
    OPERATOR_ALERT_FAULT,
    OPERATOR_ALERT_LINK_LOST,
    OPERATOR_ALERT_LINK_RESTORED,
};

static const furnace_hmi_ui_string_id_t fault_alert_titles[FURNACE_HMI_FAULT_KIND_COUNT] = {
    [FURNACE_HMI_FAULT_KIND_NONE] = FURNACE_HMI_UI_STRING_DASHBOARD_FAULT,
    [FURNACE_HMI_FAULT_KIND_OVER_TEMPERATURE] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_OVER_TEMPERATURE_TITLE,
    [FURNACE_HMI_FAULT_KIND_TARGET_NOT_REACHED] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_TARGET_NOT_REACHED_TITLE,
    [FURNACE_HMI_FAULT_KIND_DOOR_OPEN] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_DOOR_OPEN_TITLE,
    [FURNACE_HMI_FAULT_KIND_SENSOR] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_SENSOR_TITLE,
    [FURNACE_HMI_FAULT_KIND_POWER_INTERRUPTED] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_POWER_INTERRUPTED_TITLE,
};

static const furnace_hmi_ui_string_id_t fault_alert_details[FURNACE_HMI_FAULT_KIND_COUNT] = {
    [FURNACE_HMI_FAULT_KIND_NONE] = FURNACE_HMI_UI_STRING_DASHBOARD_FAULT,
    [FURNACE_HMI_FAULT_KIND_OVER_TEMPERATURE] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_OVER_TEMPERATURE_DETAIL,
    [FURNACE_HMI_FAULT_KIND_TARGET_NOT_REACHED] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_TARGET_NOT_REACHED_DETAIL,
    [FURNACE_HMI_FAULT_KIND_DOOR_OPEN] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_DOOR_OPEN_DETAIL,
    [FURNACE_HMI_FAULT_KIND_SENSOR] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_SENSOR_DETAIL,
    [FURNACE_HMI_FAULT_KIND_POWER_INTERRUPTED] = FURNACE_HMI_UI_STRING_UI_LAB_ALERT_POWER_INTERRUPTED_DETAIL,
};

/* A controller-reported fault with a known kind, observed over a current link. */
static bool state_has_fault_alert(const furnace_hmi_dashboard_state_t *state)
{
    return state_is_current(state) && state->run_state == FURNACE_HMI_RUN_STATE_FAULT &&
        ((state->fault_kind != FURNACE_HMI_FAULT_KIND_NONE && state->fault_kind < FURNACE_HMI_FAULT_KIND_COUNT) ||
         state->fault_id != 0U);
}

static bool open_alert(furnace_hmi_operator_screens_t *explorer, uint8_t alert)
{
    const furnace_hmi_fault_kind_t kind = explorer->state->fault_kind < FURNACE_HMI_FAULT_KIND_COUNT
        ? explorer->state->fault_kind : FURNACE_HMI_FAULT_KIND_NONE;
    const furnace_hmi_ui_string_id_t title = alert == OPERATOR_ALERT_FAULT ? fault_alert_titles[kind]
        : alert == OPERATOR_ALERT_LINK_LOST ? FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_LOST_TITLE
        : FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_RESTORED_TITLE;
    const furnace_hmi_ui_string_id_t detail = alert == OPERATOR_ALERT_FAULT ? fault_alert_details[kind]
        : alert == OPERATOR_ALERT_LINK_LOST ? FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_LOST_DETAIL
        : FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_RESTORED_DETAIL;
    /* A controller fault the screens have no kind for is named from its ID (M21-5c). */
    char name[48];
    const bool named = alert == OPERATOR_ALERT_FAULT && kind == FURNACE_HMI_FAULT_KIND_NONE &&
                       explorer->state->fault_id != 0U;
    const char *title_text = named ? operator_fault_title(explorer->state->fault_id, name, sizeof(name)) : ui_string(title);
    const char *detail_text = named ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ALERT_CONTROLLER_FAULT_DETAIL)
                                    : ui_string(detail);
    if (!open_dialog(explorer, title_text, detail_text, OPERATOR_ACTION_CLOSE_MODAL,
                     ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE),
                     alert == OPERATOR_ALERT_FAULT ? OPERATOR_TONE_DANGER : OPERATOR_TONE_PRIMARY)) {
        return false;
    }
    /* Put a tinted warning (or check) icon in front of the title. */
    lv_obj_t *dialog = lv_obj_get_child(explorer->modal, 0);
    lv_obj_t *title_label = dialog != NULL ? lv_obj_get_child(dialog, 0) : NULL;
    lv_obj_t *row = dialog != NULL ? create_transparent_container(dialog) : NULL;
    lv_obj_t *image = row != NULL ? lv_image_create(row) : NULL;
    const lv_image_dsc_t *source = furnace_hmi_icon_image(
        alert == OPERATOR_ALERT_LINK_RESTORED ? FURNACE_HMI_ICON_CHECK_CIRCLE : FURNACE_HMI_ICON_WARNING,
        OPERATOR_ICON_ONLY_SIZE);
    if (title_label == NULL || image == NULL || source == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, LV_PART_MAIN);
    lv_obj_move_to_index(row, 0);
    lv_image_set_src(image, source);
    lv_obj_set_style_image_recolor(image, alert == OPERATOR_ALERT_FAULT ? OPERATOR_THEME_RED
        : alert == OPERATOR_ALERT_LINK_LOST ? OPERATOR_THEME_AMBER : OPERATOR_THEME_OK, LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_parent(title_label, row);
    explorer->alert_open = alert;
    return true;
}

static const char *door_text(const furnace_hmi_dashboard_state_t *state)
{
    if (!state_is_current(state) || state->door_closed.validity != FURNACE_HMI_VALUE_VALIDITY_CURRENT) {
        return ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN);
    }
    return ui_string(state->door_closed.value ? FURNACE_HMI_UI_STRING_DASHBOARD_CLOSED : FURNACE_HMI_UI_STRING_DASHBOARD_OPEN);
}

/* Geometry is recalculated from the final canvas size, with no flex-managed
 * overlay pieces or transforms. All child objects are owned by this canvas. */
static void furnace_quad(lv_layer_t *layer, lv_point_precise_t a, lv_point_precise_t b, lv_point_precise_t c, lv_point_precise_t d, furnace_hmi_color_role_t role)
{
    lv_draw_triangle_dsc_t triangle; lv_draw_triangle_dsc_init(&triangle);
    triangle.color = operator_color(role); triangle.opa = operator_opa(role);
    triangle.p[0] = a; triangle.p[1] = b; triangle.p[2] = c; lv_draw_triangle(layer, &triangle);
    triangle.p[1] = c; triangle.p[2] = d; lv_draw_triangle(layer, &triangle);
}

/* The web furnace (furnaceIllustration): a 230 x 220 drawing scaled to fit
 * the canvas and centred, like an SVG viewBox. Coordinates below are in that
 * drawing's units. */
#define OPERATOR_FURNACE_VIEW_WIDTH 230
#define OPERATOR_FURNACE_VIEW_HEIGHT 220

typedef struct {
    int32_t x;
    int32_t y;
    int32_t scale_x1000;
} operator_furnace_view_t;

static lv_point_precise_t furnace_point(const operator_furnace_view_t *view, int32_t x, int32_t y)
{
    return (lv_point_precise_t){ view->x + x * view->scale_x1000 / 1000,
                                 view->y + y * view->scale_x1000 / 1000 };
}

static lv_area_t furnace_area(const operator_furnace_view_t *view, int32_t x, int32_t y,
                              int32_t width, int32_t height)
{
    const lv_point_precise_t start = furnace_point(view, x, y);
    const lv_point_precise_t end = furnace_point(view, x + width, y + height);
    return (lv_area_t){ (int32_t)start.x, (int32_t)start.y, (int32_t)end.x - 1, (int32_t)end.y - 1 };
}

static void furnace_draw(lv_event_t *event)
{
    lv_obj_t *canvas = lv_event_get_target_obj(event);
    furnace_hmi_operator_screens_t *explorer = lv_event_get_user_data(event);
    lv_area_t bounds; lv_obj_get_coords(canvas, &bounds);
    const int32_t width = lv_area_get_width(&bounds), height = lv_area_get_height(&bounds);
    if (height < 32 || width < 48) { return; }
    const int32_t scale_x = width * 1000 / OPERATOR_FURNACE_VIEW_WIDTH;
    const int32_t scale_y = height * 1000 / OPERATOR_FURNACE_VIEW_HEIGHT;
    operator_furnace_view_t view = { 0, 0, scale_x < scale_y ? scale_x : scale_y };
    view.x = bounds.x1 + (width - OPERATOR_FURNACE_VIEW_WIDTH * view.scale_x1000 / 1000) / 2;
    view.y = bounds.y1 + (height - OPERATOR_FURNACE_VIEW_HEIGHT * view.scale_x1000 / 1000) / 2;
    lv_layer_t *layer = lv_event_get_layer(event);
    /* Top and side faces. */
    furnace_quad(layer, furnace_point(&view, 35, 35), furnace_point(&view, 62, 15),
                 furnace_point(&view, 200, 15), furnace_point(&view, 175, 35), FURNACE_HMI_COLOR_FURNACE_TOP);
    furnace_quad(layer, furnace_point(&view, 175, 35), furnace_point(&view, 200, 15),
                 furnace_point(&view, 200, 190), furnace_point(&view, 175, 211), FURNACE_HMI_COLOR_FURNACE_SIDE);
    lv_draw_rect_dsc_t rect; lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_COVER;
    /* Front, door, window and handle. */
    rect.bg_color = operator_color(FURNACE_HMI_COLOR_FURNACE_FRONT);
    rect.border_color = operator_color(FURNACE_HMI_COLOR_FURNACE_OUTLINE); rect.border_width = 1;
    lv_area_t area = furnace_area(&view, 35, 35, 140, 176); lv_draw_rect(layer, &rect, &area);
    rect.bg_color = operator_color(FURNACE_HMI_COLOR_FURNACE_DOOR);
    rect.border_color = operator_color(FURNACE_HMI_COLOR_GRAPH_TEXT); rect.radius = 4;
    area = furnace_area(&view, 51, 52, 108, 144); lv_draw_rect(layer, &rect, &area);
    rect.bg_color = operator_color(FURNACE_HMI_COLOR_FURNACE_WINDOW); rect.border_width = 0; rect.radius = 3;
    area = furnace_area(&view, 65, 69, 80, 92); lv_draw_rect(layer, &rect, &area);
    rect.bg_color = operator_color(FURNACE_HMI_COLOR_GRAPH_TEXT); rect.radius = 0;
    area = furnace_area(&view, 153, 141, 4, 28); lv_draw_rect(layer, &rect, &area);
    /* Heating elements: amber while heating, grey otherwise. */
    const bool heating = state_is_current(explorer->state) &&
        explorer->state->heater_demand_percent.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
        explorer->state->heater_demand_percent.value > 0;
    lv_draw_line_dsc_t line; lv_draw_line_dsc_init(&line);
    line.width = 2;
    line.color = operator_color(heating ? FURNACE_HMI_COLOR_HEATER_ON : FURNACE_HMI_COLOR_HEATER_OFF);
    for (int32_t y = 89; y <= 137; y += 24) {
        line.p1 = furnace_point(&view, 73, y);
        line.p2 = furnace_point(&view, 137, y);
        lv_draw_line(layer, &line);
    }
}

static bool create_furnace_visual(furnace_hmi_operator_screens_t *explorer, lv_obj_t *parent, bool expansive)
{
    (void)expansive;
    lv_obj_t *visual = create_panel(parent, false);
    if (visual == NULL) { return false; }
    lv_obj_set_width(visual, lv_pct(100)); lv_obj_set_height(visual, 1);
    const bool short_panel = lv_obj_get_height(explorer->root) <= 480 && explorer->page != FURNACE_HMI_OPERATOR_PAGE_DEVICE;
    lv_obj_set_flex_grow(visual, 1); lv_obj_set_flex_flow(visual, short_panel ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    if (!short_panel && create_label(visual, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FURNACE_VISUAL), &furnace_hmi_font_regular_14, OPERATOR_MUTED) == NULL) { return false; }
    lv_obj_t *canvas = create_transparent_container(visual);
    if (canvas == NULL) { return false; }
    lv_obj_set_width(canvas, short_panel ? lv_pct(58) : lv_pct(100));
    lv_obj_set_height(canvas, short_panel ? lv_pct(100) : 1);
    if (!short_panel) { lv_obj_set_flex_grow(canvas, 1); }
    lv_obj_add_event_cb(canvas, furnace_draw, LV_EVENT_DRAW_MAIN, explorer);
    lv_obj_t *readouts = visual;
    if (short_panel) {
        readouts = create_transparent_container(visual); if (!readouts) { return false; }
        lv_obj_set_width(readouts, 0); lv_obj_set_flex_grow(readouts, 1); lv_obj_set_height(readouts, lv_pct(100));
        lv_obj_set_style_pad_row(readouts, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(readouts, LV_FLEX_FLOW_COLUMN); lv_obj_set_flex_align(readouts, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    }
    char rpm[32];
    format_observation_value(rpm, sizeof(rpm), &explorer->state->fan_rpm, FURNACE_HMI_UI_STRING_DASHBOARD_FAN_FORMAT);
    const char *labels[] = { ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_DOOR), ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_FAN) };
    const char *values[] = { door_text(explorer->state), rpm };
    for (size_t i = 0; i < 2; ++i) {
        lv_obj_t *row = create_transparent_container(readouts);
        if (row == NULL) { return false; }
        lv_obj_set_size(row, lv_pct(100), short_panel ? 48 : 24); lv_obj_set_flex_flow(row, short_panel ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_row(row, 4, LV_PART_MAIN);
        lv_obj_t *label = create_label(row, labels[i], &furnace_hmi_font_regular_13, OPERATOR_MUTED);
        lv_obj_t *value = create_label(row, values[i], &furnace_hmi_font_regular_19, OPERATOR_TEXT);
        if (label == NULL || value == NULL) { return false; }
        if (!short_panel) { lv_obj_set_flex_grow(label, 1); }
        if (i == 0) { explorer->live_door = value; } else { explorer->live_fan = value; }
    }
    return true;
}

/* The measured temperature, only when the controller reports it as current: never an assumed one. */
static bool manual_current_temperature_c(const furnace_hmi_operator_screens_t *explorer, int32_t *value)
{
    if (explorer != NULL && explorer->state != NULL &&
        explorer->state->current_temperature_c.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT) {
        *value = explorer->state->current_temperature_c.value;
        return true;
    }
    return false;
}

/* The cooling estimate; false without a current measured temperature. */
static bool manual_cooling_minutes(const furnace_hmi_operator_screens_t *explorer, uint32_t *minutes)
{
    int32_t current;
    if (!manual_current_temperature_c(explorer, &current)) {
        return false;
    }
    if (current <= 30) {
        *minutes = 0U;
        return true;
    }
    const int32_t rate_tenths = current * 10 / OPERATOR_COOLING_MODEL_SCALE_C > 4
        ? current * 10 / OPERATOR_COOLING_MODEL_SCALE_C : 4;
    *minutes = (uint32_t)(((current - 30) * 10 + rate_tenths - 1) / rate_tenths);
    return true;
}

/* Minutes to the target at the chosen rate; false without a current measured temperature. */
static bool manual_prediction_minutes(const furnace_hmi_operator_screens_t *explorer, uint32_t *minutes)
{
    int32_t current;
    if (!manual_current_temperature_c(explorer, &current)) {
        return false;
    }
    const int32_t delta = explorer->manual_target_c - current;
    const int32_t rate = explorer->manual_rate_tenths_c_per_minute;
    *minutes = (delta <= 0 || rate <= 0) ? 0U : (uint32_t)((delta * 10 + rate - 1) / rate);
    return true;
}

static void format_running_time_value(char *text, size_t capacity,
                                      const furnace_hmi_i32_value_t *value);
static void format_power_value(char *text, size_t capacity, const furnace_hmi_i32_value_t *power);

/* Manual forecast (web manualPredictionGraph): before Start, from the current
 * temperature to the target at the chosen rate. While running, the measured
 * readings so far, then the prediction from "now", holding at the target for a
 * short while. The full permitted temperature range stays visible. */
static void prepare_manual_prediction(furnace_hmi_operator_screens_t *explorer)
{
    furnace_hmi_dashboard_state_t *preview = &explorer->preview_graph_state;
    furnace_hmi_dashboard_state_initialize(preview);
    preview->availability = FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    int32_t current = 0;
    uint32_t minutes = 0U;
    const bool cooling = explorer->manual_cooling;
    const bool active = explorer->manual_running || cooling;
    /* No forecast without a current measured temperature. */
    const bool forecast = manual_current_temperature_c(explorer, &current) &&
        (cooling ? manual_cooling_minutes(explorer, &minutes) : manual_prediction_minutes(explorer, &minutes));
    const int32_t goal = cooling ? 30 : explorer->manual_target_c;
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    uint32_t now = 0U;
    size_t count = 0U;
    if (active && state != NULL) {
        if (state->elapsed_seconds.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
            state->elapsed_seconds.value > 0) {
            now = (uint32_t)state->elapsed_seconds.value;
        }
        for (size_t index = 0U; index < state->graph_sample_count &&
                                count + 3U < FURNACE_HMI_DASHBOARD_MAX_GRAPH_POINTS; ++index) {
            const furnace_hmi_graph_sample_t *sample = &state->graph_samples[index];
            if (sample->measured_validity != FURNACE_HMI_VALUE_VALIDITY_CURRENT ||
                sample->elapsed_seconds >= now) {
                continue;
            }
            preview->graph_samples[count] = *sample;
            preview->graph_samples[count].planned_temperature_c = sample->measured_temperature_c;
            preview->graph_samples[count].planned_cooling = false;
            ++count;
        }
    }
    now += cooling ? explorer->manual_cooling_seconds : 0U;
    const uint32_t reach = now + minutes * 60U;
    uint32_t end = reach < 60U ? 60U : reach;
    if (active) {
        uint32_t margin = (reach * 12U + 50U) / 100U;
        if (margin < 300U) {
            margin = 300U;
        }
        end = reach + margin < 600U ? 600U : reach + margin;
    }
    if (!forecast) {
        /* The measured readings only: no "now" point and no forecast line. */
        explorer->manual_marker_index = -1;
        preview->graph_sample_count = count;
        explorer->trajectory_uses_program_preview = true;
        explorer->trajectory_domain_minimum_temperature_c = 0;
        explorer->trajectory_domain_maximum_temperature_c = explorer->program_limits.known
        ? OPERATOR_TARGET_MAX_C(explorer) : OPERATOR_GRAPH_DEFAULT_MAX_C;
        explorer->trajectory_domain_maximum_seconds = end;
        explorer->trajectory_domain_initialized = true;
        return;
    }
    explorer->manual_marker_index = (int32_t)count;
    furnace_hmi_graph_sample_t *sample = &preview->graph_samples[count++];
    sample->elapsed_seconds = now;
    sample->planned_temperature_c = current;
    sample->measured_temperature_c = current;
    sample->measured_validity = active
        ? FURNACE_HMI_VALUE_VALIDITY_CURRENT : FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE;
    if (reach > now) {
        sample = &preview->graph_samples[count++];
        sample->elapsed_seconds = reach;
        sample->planned_temperature_c = goal;
        sample->planned_cooling = cooling;
    }
    if (end > reach) {
        sample = &preview->graph_samples[count++];
        sample->elapsed_seconds = end;
        sample->planned_temperature_c = goal;
        sample->planned_cooling = cooling;
    }
    preview->graph_sample_count = count;
    explorer->trajectory_uses_program_preview = true;
    explorer->trajectory_domain_minimum_temperature_c = 0;
    explorer->trajectory_domain_maximum_temperature_c = explorer->program_limits.known
        ? OPERATOR_TARGET_MAX_C(explorer) : OPERATOR_GRAPH_DEFAULT_MAX_C;
    explorer->trajectory_domain_maximum_seconds = end;
    explorer->trajectory_domain_initialized = true;
}

static void add_manual_reading(lv_obj_t *strip, furnace_hmi_ui_string_id_t name, const char *value)
{
    lv_obj_t *pair = create_transparent_container(strip);
    if (pair == NULL) {
        return;
    }
    /* Label over value in equal columns (web .manual-readings .run-reading), so six
     * readings and the state fit 800 px. */
    lv_obj_set_size(pair, 0, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(pair, 1);
    lv_obj_set_flex_flow(pair, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(pair, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(pair, 1, LV_PART_MAIN);
    lv_obj_t *labels[] = {
        create_label(pair, ui_string(name), &furnace_hmi_font_regular_13, OPERATOR_MUTED),
        create_label(pair, value, &furnace_hmi_font_semibold_15, OPERATOR_TEXT),
    };
    for (size_t index = 0U; index < 2U; ++index) {
        if (labels[index] != NULL) {
            lv_obj_set_width(labels[index], lv_pct(100));
            lv_label_set_long_mode(labels[index], LV_LABEL_LONG_DOT);
        }
    }
}

/* "Faults (n)" in red while the controller reports fault entries (M21-5c, owner 2026-11-11). */
static void add_faults_button(furnace_hmi_operator_screens_t *explorer, lv_obj_t *parent, int32_t height)
{
    if (explorer->state == NULL || !explorer->state->faults_known || explorer->state->fault_total == 0U) {
        return;
    }
    char text[32];
    (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BUTTON_FORMAT),
                   (unsigned int)explorer->state->fault_total);
    lv_obj_t *button = create_page_button(explorer, parent, text, OPERATOR_TONE_DANGER, OPERATOR_ACTION_SHOW_FAULTS, 0);
    if (button != NULL) {
        /* As wide as its text, as high as the row that holds it. */
        lv_obj_set_size(button, LV_SIZE_CONTENT, height);
        lv_obj_set_style_min_height(button, height, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(button, 12, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(button, 0, LV_PART_MAIN);
    }
}

/* m:ss of a countdown; a value that is not current is not shown as live (review M3). */
static void format_countdown_clock(char *clock, size_t capacity, const furnace_hmi_i32_value_t *left, bool live)
{
    if (!live || left->validity != FURNACE_HMI_VALUE_VALIDITY_CURRENT || left->value < 0) {
        copy_text_bounded(clock, capacity, ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
    }
    else {
        (void)snprintf(clock, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CLOCK_FORMAT),
                       (long)(left->value / 60), (long)(left->value % 60));
    }
}

static void set_hidden(lv_obj_t *object, bool hidden)
{
    if (object != NULL && lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) != hidden) {
        if (hidden) { lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN); }
        else { lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN); }
    }
}

/*
 * WI-E15 and WI-F03 (wire 0.17, owner 2026-11-30): a paused run counting its measurement-loss
 * assistance time says when it ends, and a finished run says how many repeats a Continue covered.
 * One row under the stage line on Running and under the readings on Manual; hidden unless one applies.
 */
static bool make_run_notices(furnace_hmi_operator_screens_t *explorer)
{
    explorer->pause_notice = create_label(explorer->content, "", &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT);
    explorer->covered_notice = create_label(explorer->content, "", &furnace_hmi_font_regular_14, OPERATOR_MUTED);
    if (explorer->pause_notice == NULL || explorer->covered_notice == NULL) {
        return false;
    }
    lv_obj_t *const notices[] = { explorer->pause_notice, explorer->covered_notice };
    for (size_t index = 0U; index < 2U; ++index) {
        lv_label_set_long_mode(notices[index], LV_LABEL_LONG_DOT);
        lv_obj_set_width(notices[index], lv_pct(100));
        lv_obj_add_flag(notices[index], LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_to_index(notices[index], 1);
    }
    return true;
}

static void update_run_notices(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer->pause_notice == NULL || explorer->covered_notice == NULL) {
        return;
    }
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    const bool counting = state->assistance_remaining_seconds.validity != FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE;
    char text[160];
    if (counting) {
        char clock[16];
        format_countdown_clock(clock, sizeof(clock), &state->assistance_remaining_seconds, state_is_current(state));
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_ASSISTANCE_NOTICE), clock);
        lv_label_set_text(explorer->pause_notice, text);
    }
    else if (!lv_obj_has_flag(explorer->pause_notice, LV_OBJ_FLAG_HIDDEN)) {
        lv_label_set_text(explorer->pause_notice, "");
    }
    const bool ended = state->run_state == FURNACE_HMI_RUN_STATE_COMPLETE || run_was_stopped(explorer);
    const bool covered = !counting && ended && state->covered_repeats.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
                         state->covered_repeats.value > 0;
    if (covered) {
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_COVERED_REPEATS),
                       (int)state->covered_repeats.value);
        lv_label_set_text(explorer->covered_notice, text);
    }
    else if (!lv_obj_has_flag(explorer->covered_notice, LV_OBJ_FLAG_HIDDEN)) {
        lv_label_set_text(explorer->covered_notice, "");
    }
    set_hidden(explorer->pause_notice, !counting);
    set_hidden(explorer->covered_notice, !covered);
}

/* Manual readings strip (web manualReadings): the state, then readings. Before
 * Start: Current and Est. to target, and a note. Running: Elapsed, To target,
 * Current, Setpoint, Heater demand and Est. power. The controller setpoint is
 * not in the observation model yet, so it shows as not provided rather than a
 * made-up value. */
static void refresh_manual_readings(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *strip = explorer->manual_readings;
    if (strip == NULL) {
        return;
    }
    lv_obj_clean(strip);
    const bool running = explorer->manual_running;
    const bool paused = explorer->manual_paused;
    uint32_t minutes = 0U;
    const bool forecast = manual_prediction_minutes(explorer, &minutes);
    char to_target[24];
    if (!forecast) {
        copy_text_bounded(to_target, sizeof(to_target), ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
    }
    else if (minutes == 0U) {
        copy_text_bounded(to_target, sizeof(to_target), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_AT_TARGET));
    }
    else {
        (void)snprintf(to_target, sizeof(to_target), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_HOURS_MINUTES_FORMAT),
                       (long)(minutes / 60U), (long)(minutes % 60U));
    }
    const bool cooling = explorer->manual_cooling;
    uint32_t cooling_minutes = 0U;
    const bool cooling_known = cooling && manual_cooling_minutes(explorer, &cooling_minutes);
    /* An unknown estimate is never "complete". */
    const bool cooling_done = cooling_known && cooling_minutes == 0U;
    const furnace_hmi_ui_string_id_t state_id = cooling
        ? (cooling_done ? FURNACE_HMI_UI_STRING_UI_LAB_COOLING_COMPLETE : FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_COOLING)
        : running
        ? (paused ? FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_PAUSED
                  : (!forecast || minutes > 0U) ? FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_HEATING
                                                : FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_HOLDING)
        : FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_READY;
    lv_obj_t *state_label = create_label(strip, ui_string(state_id), &furnace_hmi_font_semibold_15,
                                         cooling ? operator_color(FURNACE_HMI_COLOR_BLUE_TEXT)
                                         : running && !paused ? OPERATOR_THEME_AMBER_TEXT : OPERATOR_MUTED);
    if (state_label != NULL) {
        lv_obj_set_style_min_width(state_label, 76, LV_PART_MAIN);
    }
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    char value[32];
    if (cooling) {
        /* Heating time, cooling time and its estimate, the reading and the cooling target. */
        format_running_time_value(value, sizeof(value), &state->elapsed_seconds);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_ELAPSED, value);
        const furnace_hmi_i32_value_t cooled = {
            (int32_t)explorer->manual_cooling_seconds, FURNACE_HMI_VALUE_PROVENANCE_MEASURED,
            FURNACE_HMI_VALUE_VALIDITY_CURRENT };
        format_running_time_value(value, sizeof(value), &cooled);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_READING_COOLING, value);
        const furnace_hmi_i32_value_t remaining = {
            (int32_t)cooling_minutes * 60, FURNACE_HMI_VALUE_PROVENANCE_ESTIMATED,
            cooling_known ? FURNACE_HMI_VALUE_VALIDITY_CURRENT : FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE };
        format_running_time_value(value, sizeof(value), &remaining);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_READING_EST_REMAINING, value);
        format_observation_value(value, sizeof(value), &state->current_temperature_c,
                                 FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_READING_CURRENT, value);
        (void)snprintf(value, sizeof(value), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER), 30L);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_READING_TARGET, value);
    }
    else if (running) {
        format_running_time_value(value, sizeof(value), &state->elapsed_seconds);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_ELAPSED, value);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_TO_TARGET, to_target);
        format_observation_value(value, sizeof(value), &state->current_temperature_c,
                                 FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_READING_CURRENT, value);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_SETPOINT,
                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_NOT_PROVIDED));
        format_observation_value(value, sizeof(value), &state->heater_demand_percent,
                                 FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_PERCENT);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_HEATER_DEMAND, value);
        format_power_value(value, sizeof(value), &state->estimated_power_kw_x100);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_READING_ESTIMATED_POWER, value);
    }
    else {
        format_observation_value(value, sizeof(value), &state->current_temperature_c,
                                 FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_READING_CURRENT, value);
        add_manual_reading(strip, FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_EST_TO_TARGET, to_target);
        const bool waiting = !explorer->simulated_responses &&
            !(state->start_ready.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT && state->start_ready.value);
        const furnace_hmi_ui_string_id_t note_text =
            !explorer->program_limits.known ? FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_LIMITS_UNKNOWN_NOTE
            : waiting                       ? FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_NOT_READY_NOTE
                                            : FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_IDLE_NOTE;
        lv_obj_t *note = create_label(strip, ui_string(note_text), &furnace_hmi_font_regular_13, OPERATOR_MUTED);
        if (note != NULL) {
            lv_obj_set_width(note, 0);
            lv_obj_set_flex_grow(note, 1);
            lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
            lv_label_set_long_mode(note, LV_LABEL_LONG_DOT);
        }
    }
}

/* One-piece Manual stepper (web .manual-control): minus, a value well with a
 * small caption above the value, plus. */
static bool make_manual_control(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    furnace_hmi_ui_string_id_t caption,
    const char *value_text,
    operator_action_t decrement_action,
    operator_action_t edit_action,
    operator_action_t increment_action,
    lv_obj_t **value_out
)
{
    lv_obj_t *tile = lv_obj_create(parent);
    if (tile == NULL) {
        return false;
    }
    operator_theme_info_tile(tile);
    operator_theme_edge(tile, OPERATOR_TONE_TILE, OPERATOR_EDGE_TOP);
    remove_scroll(tile);
    lv_obj_set_width(tile, 0);
    lv_obj_set_flex_grow(tile, 1);
    lv_obj_set_height(tile, 58);
    lv_obj_set_style_pad_all(tile, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(tile, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_t *decrement = create_page_button(explorer, tile, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECREASE),
                                             OPERATOR_TONE_FLAT, decrement_action, 0);
    lv_obj_t *value = create_page_button(explorer, tile, value_text, OPERATOR_TONE_WELL, edit_action, 0);
    lv_obj_t *increment = create_page_button(explorer, tile, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_INCREASE),
                                             OPERATOR_TONE_FLAT, increment_action, 0);
    if (decrement == NULL || value == NULL || increment == NULL) {
        return false;
    }
    lv_obj_set_size(decrement, 48, 56);
    lv_obj_set_size(increment, 48, 56);
    lv_obj_set_width(value, 0);
    lv_obj_set_flex_grow(value, 1);
    lv_obj_set_height(value, 54);
    lv_obj_set_style_min_height(value, 54, LV_PART_MAIN);
    lv_obj_set_style_pad_all(value, 0, LV_PART_MAIN);
    lv_obj_set_style_border_side(value, (lv_border_side_t)(LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_RIGHT),
                                 LV_PART_MAIN);
    operator_theme_border(value, FURNACE_HMI_COLOR_HAIRLINE_STRONG, LV_PART_MAIN);
    lv_obj_t *value_label = lv_obj_get_child(value, 0);
    if (value_label != NULL) {
        lv_obj_set_style_text_font(value_label, &furnace_hmi_font_regular_18, LV_PART_MAIN);
        lv_obj_align(value_label, LV_ALIGN_BOTTOM_MID, 0, -8);
    }
    /* The caption sits in its own box so the tile's recolouring of its direct
     * labels (pressed, disabled) leaves it muted. */
    lv_obj_t *caption_box = create_transparent_container(value);
    lv_obj_t *caption_label = caption_box == NULL ? NULL :
        create_label(caption_box, ui_string(caption), &furnace_hmi_font_regular_12, OPERATOR_MUTED);
    if (caption_label == NULL) {
        return false;
    }
    lv_obj_remove_flag(caption_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(caption_box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_align(caption_box, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_text_letter_space(caption_label, 0, LV_PART_MAIN);
    if (value_out != NULL) {
        *value_out = value;
    }
    return true;
}

static void set_button_label(lv_obj_t *button, const char *text)
{
    lv_obj_t *label = button == NULL ? NULL : lv_obj_get_child(button, 0);
    if (label != NULL) {
        lv_label_set_text(label, text);
    }
}

static bool update_manual_prediction(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->trajectory == NULL || explorer->manual_readings == NULL) {
        return false;
    }
    char target[32];
    char rate[32];
    (void)snprintf(target, sizeof(target), "%ld", (long)explorer->manual_target_c);
    (void)snprintf(rate, sizeof(rate), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECIMAL_FORMAT),
                   (long)(explorer->manual_rate_tenths_c_per_minute / 10),
                   (long)(explorer->manual_rate_tenths_c_per_minute % 10));
    set_button_label(explorer->manual_target_value, target);
    set_button_label(explorer->manual_rate_value, rate);
    refresh_manual_readings(explorer);
    prepare_manual_prediction(explorer);
    return update_trajectory(explorer);
}

/* Disable (or enable) every button below `parent`. */
static void set_subtree_disabled(lv_obj_t *parent, bool disabled)
{
    const uint32_t count = lv_obj_get_child_count(parent);
    for (uint32_t index = 0U; index < count; ++index) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)index);
        if (lv_obj_check_type(child, &lv_button_class)) {
            if (disabled) { lv_obj_add_state(child, LV_STATE_DISABLED); }
            else { lv_obj_remove_state(child, LV_STATE_DISABLED); }
        }
        set_subtree_disabled(child, disabled);
    }
}

/* M21-7d: the editors wait for the controller's limits and planning reference. */
static void show_limits_unknown(furnace_hmi_operator_screens_t *explorer)
{
    (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIMITS_UNKNOWN_TITLE),
                      ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIMITS_UNKNOWN_DETAIL),
                      OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
}

/* Without simulated answers: Start only when the controller is ready, one command per slot. */
static bool manual_start_possible(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    return state_is_current(state) && explorer->program_limits.known && !explorer->command_awaiting &&
           !explorer->manual_running &&
           state->start_ready.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT && state->start_ready.value &&
           state->manual_max_minutes.validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT &&
           state->manual_max_minutes.value > 0;
}

static void set_button_enabled(lv_obj_t *button, bool enabled)
{
    if (button == NULL) {
        return;
    }
    if (enabled) { lv_obj_remove_state(button, LV_STATE_DISABLED); }
    else { lv_obj_add_state(button, LV_STATE_DISABLED); }
}

/* A Stop is handed over or awaits its outcome: no other command goes out (review F2). */
static bool stop_in_progress(const furnace_hmi_operator_screens_t *explorer)
{
    return explorer->stop_requested || explorer->stop_awaiting;
}

static void follow_controller_buttons(furnace_hmi_operator_screens_t *explorer)
{
    const bool current = state_is_current(explorer->state);
    const bool faulted = explorer->state->run_state == FURNACE_HMI_RUN_STATE_FAULT;
    const bool stopping = stop_in_progress(explorer);
    set_button_enabled(explorer->manual_start_button, manual_start_possible(explorer));
    /* A faulted session takes only Stop (interface: FAULT_LATCHED); a decision is not a pause (M21-5c). */
    if (faulted || explorer->state->awaiting_decision) {
        lv_obj_add_flag(explorer->manual_pause_button, LV_OBJ_FLAG_HIDDEN);
    }
    set_button_enabled(explorer->manual_pause_button, current && !explorer->command_awaiting && !faulted && !stopping);
    set_button_enabled(explorer->manual_stop_button, current && !explorer->stop_awaiting);
    if (explorer->manual_steppers != NULL) {
        set_subtree_disabled(explorer->manual_steppers,
                             explorer->manual_cooling ||
                                 (explorer->manual_running && (!current || faulted || stopping)));
    }
}

/* The Manual Pause button's slot carries its meaning: 1 Resume, 0 Pause. */
static void set_manual_pause_intent(furnace_hmi_operator_screens_t *explorer, bool resume)
{
    for (size_t index = 0U; index < explorer->page_action_count; ++index) {
        if (explorer->page_actions[index].action == OPERATOR_ACTION_MANUAL_PAUSE) {
            explorer->page_actions[index].value = resume ? 1 : 0;
        }
    }
}

static bool update_manual_run_state(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->manual_readings == NULL || explorer->manual_start_button == NULL ||
        explorer->manual_pause_button == NULL || explorer->manual_stop_button == NULL) {
        return false;
    }
    const bool running = explorer->manual_running;
    const bool cooling = explorer->manual_cooling;
    lv_obj_t *const cooling_buttons[] = { explorer->manual_exit_button, explorer->manual_new_button };
    for (size_t index = 0U; index < 2U; ++index) {
        if (cooling_buttons[index] != NULL) {
            if (cooling) { lv_obj_remove_flag(cooling_buttons[index], LV_OBJ_FLAG_HIDDEN); }
            else { lv_obj_add_flag(cooling_buttons[index], LV_OBJ_FLAG_HIDDEN); }
        }
    }
    /* Decided once per update: toggling them twice restarts their style transitions each time. */
    if (explorer->manual_steppers != NULL && explorer->simulated_responses) {
        set_subtree_disabled(explorer->manual_steppers, cooling);
    }
    if (explorer->header_title != NULL) {
        lv_label_set_text(explorer->header_title,
                          ui_string(cooling ? FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_COOLING_TITLE
                                    : running ? FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_RUNNING
                                              : FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_MODE));
    }
    if (cooling) {
        lv_obj_add_flag(explorer->manual_start_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(explorer->manual_pause_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(explorer->manual_stop_button, LV_OBJ_FLAG_HIDDEN);
    }
    else if (running) {
        lv_obj_add_flag(explorer->manual_start_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(explorer->manual_pause_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(explorer->manual_stop_button, LV_OBJ_FLAG_HIDDEN);
        set_button_label(explorer->manual_pause_button,
                         explorer->manual_paused ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RESUME_PREVIEW)
                                                 : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_PREVIEW));
        /* The tap carries what the button said, so it means what the operator saw (review F1). */
        set_manual_pause_intent(explorer, explorer->manual_paused);
    }
    else {
        lv_obj_remove_flag(explorer->manual_start_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(explorer->manual_pause_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(explorer->manual_stop_button, LV_OBJ_FLAG_HIDDEN);
    }
    if (!explorer->simulated_responses) {
        follow_controller_buttons(explorer);
    }
    if (explorer->manual_faults_button != NULL) {
        const furnace_hmi_dashboard_state_t *state = explorer->state;
        if (state->faults_known && state->fault_total > 0U) {
            char text[32];
            (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BUTTON_FORMAT),
                           (unsigned int)state->fault_total);
            set_button_label(explorer->manual_faults_button, text);
            lv_obj_remove_flag(explorer->manual_faults_button, LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_add_flag(explorer->manual_faults_button, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (explorer->trajectory_legend_label != NULL) {
        lv_label_set_text(explorer->trajectory_legend_label, trajectory_legend_text(explorer));
    }
    if (explorer->nav != NULL) {
        if (running || cooling) {
            lv_obj_add_flag(explorer->nav, LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_remove_flag(explorer->nav, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_to_index(explorer->nav, -1);
        }
    }
    update_run_notices(explorer);
    lv_obj_update_layout(explorer->root);
    return update_manual_prediction(explorer);
}

/* Manual (web renderManual): readings strip, the forecast filling the page,
 * then a controls tile with Start (or Pause/Stop) beside the two steppers. */
static bool build_manual(furnace_hmi_operator_screens_t *explorer)
{
    char target[32];
    char rate[32];
    (void)snprintf(target, sizeof(target), "%ld", (long)explorer->manual_target_c);
    (void)snprintf(rate, sizeof(rate), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECIMAL_FORMAT),
                   (long)(explorer->manual_rate_tenths_c_per_minute / 10),
                   (long)(explorer->manual_rate_tenths_c_per_minute % 10));
    prepare_manual_prediction(explorer);

    lv_obj_t *readings = lv_obj_create(explorer->content);
    lv_obj_t *layout = create_transparent_container(explorer->content);
    if (readings == NULL || layout == NULL) {
        return false;
    }
    explorer->manual_readings = readings;
    if (!make_run_notices(explorer)) {
        return false;
    }
    operator_theme_info_tile(readings);
    remove_scroll(readings);
    lv_obj_set_size(readings, lv_pct(100), 50);
    /* Tighter than the Running line: the unit labels (Current °C, Setpoint °C)
     * must still fit six readings at 800 px (web .manual-readings). */
    lv_obj_set_style_pad_hor(readings, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(readings, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(readings, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(readings, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(readings, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_set_width(layout, lv_pct(100));
    lv_obj_set_height(layout, 1);
    lv_obj_set_flex_grow(layout, 1);
    lv_obj_set_flex_flow(layout, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(layout, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *graph = create_transparent_container(layout);
    lv_obj_t *controls = create_panel(layout, false);
    if (graph == NULL || controls == NULL) {
        return false;
    }
    lv_obj_set_width(graph, lv_pct(100));
    lv_obj_set_height(graph, 1);
    lv_obj_set_flex_grow(graph, 1);
    lv_obj_set_flex_flow(graph, LV_FLEX_FLOW_COLUMN);
    if (!make_trajectory(explorer, graph, 0)) {
        return false;
    }
    lv_obj_set_size(controls, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(controls, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_column(controls, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_flex_flow(controls, LV_FLEX_FLOW_ROW);

    lv_obj_t *actions = create_transparent_container(controls);
    lv_obj_t *steppers = create_transparent_container(controls);
    if (actions == NULL || steppers == NULL) {
        return false;
    }
    mark_edge_row(actions, OPERATOR_EDGE_TOP);
    lv_obj_set_width(actions, 0);
    lv_obj_set_flex_grow(actions, 1);
    lv_obj_set_height(actions, 58);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(actions, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_width(steppers, 0);
    lv_obj_set_flex_grow(steppers, 1);
    lv_obj_set_height(steppers, 58);
    lv_obj_set_flex_flow(steppers, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(steppers, OPERATOR_SPACE, LV_PART_MAIN);
    explorer->manual_start_button = create_page_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START),
        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_MANUAL_START, 0);
    explorer->manual_pause_button = create_page_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_PREVIEW),
        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_MANUAL_PAUSE, 0);
    explorer->manual_stop_button = create_page_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW),
        OPERATOR_TONE_DANGER, OPERATOR_ACTION_MANUAL_STOP, 0);
    explorer->manual_exit_button = create_page_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_EXIT),
        OPERATOR_TONE_TILE, OPERATOR_ACTION_MANUAL_EXIT, 0);
    explorer->manual_new_button = create_page_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_START_NEW),
        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_MANUAL_NEW, 0);
    /* Faults (n): its text and visibility follow the controller (update_manual_run_state). */
    char faults_text[32];
    (void)snprintf(faults_text, sizeof(faults_text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BUTTON_FORMAT),
                   (unsigned int)explorer->state->fault_total);
    explorer->manual_faults_button = create_page_button(
        explorer, actions, faults_text, OPERATOR_TONE_DANGER, OPERATOR_ACTION_SHOW_FAULTS, 0);
    if (explorer->manual_faults_button != NULL) {
        lv_obj_set_height(explorer->manual_faults_button, 56);
        lv_obj_set_flex_grow(explorer->manual_faults_button, 1);
        lv_obj_add_flag(explorer->manual_faults_button, LV_OBJ_FLAG_HIDDEN);
    }
    explorer->manual_steppers = steppers;
    if (explorer->manual_start_button == NULL || explorer->manual_pause_button == NULL ||
        explorer->manual_stop_button == NULL || explorer->manual_exit_button == NULL ||
        explorer->manual_new_button == NULL) {
        return false;
    }
    lv_obj_t *const buttons[] = {
        explorer->manual_start_button, explorer->manual_pause_button, explorer->manual_stop_button,
        explorer->manual_exit_button, explorer->manual_new_button,
    };
    for (size_t index = 0U; index < 5U; ++index) {
        lv_obj_set_flex_grow(buttons[index], 1);
        lv_obj_set_height(buttons[index], 56);
    }
    if (!make_manual_control(explorer, steppers, FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_CAPTION_TARGET, target,
                             OPERATOR_ACTION_MANUAL_DECREMENT_TARGET,
                             OPERATOR_ACTION_MANUAL_EDIT_TARGET,
                             OPERATOR_ACTION_MANUAL_INCREMENT_TARGET,
                             &explorer->manual_target_value) ||
        !make_manual_control(explorer, steppers, FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_CAPTION_RATE, rate,
                             OPERATOR_ACTION_MANUAL_DECREMENT_RATE,
                             OPERATOR_ACTION_MANUAL_EDIT_RATE,
                             OPERATOR_ACTION_MANUAL_INCREMENT_RATE,
                             &explorer->manual_rate_value)) {
        return false;
    }
    return update_manual_run_state(explorer);
}

/* Show as many programs as Quick launch can hold: favourites first, then
 * recents, dropping from the end together with an emptied heading (web
 * fitQuickLaunch). */
static void fit_quick_launch(lv_obj_t *quick_launch, lv_obj_t *spacer, lv_obj_t *choose)
{
    lv_area_t panel_area;
    lv_area_t choose_area;
    for (;;) {
        lv_obj_update_layout(quick_launch);
        lv_obj_get_content_coords(quick_launch, &panel_area);
        lv_obj_get_coords(choose, &choose_area);
        if (choose_area.y2 <= panel_area.y2) {
            break;
        }
        const int32_t spacer_index = lv_obj_get_index(spacer);
        lv_obj_t *last = spacer_index > 0 ? lv_obj_get_child(quick_launch, spacer_index - 1) : NULL;
        if (last == NULL || !lv_obj_check_type(last, &lv_button_class)) {
            break;
        }
        lv_obj_delete(last);
        lv_obj_t *heading = lv_obj_get_child(quick_launch, lv_obj_get_index(spacer) - 1);
        if (heading != NULL && lv_obj_check_type(heading, &lv_label_class) &&
            lv_obj_get_index(heading) > 0) {
            lv_obj_delete(heading);
        }
    }
}

static bool build_home(furnace_hmi_operator_screens_t *explorer)
{
    if (!state_is_current(explorer->state)) {
        lv_obj_t *panel = create_panel(explorer->content, false);
        if (panel == NULL) {
            return false;
        }
        lv_obj_set_size(panel, lv_pct(100), lv_pct(100));
        lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_t *heading = create_label(panel, state_text(explorer->state), &furnace_hmi_font_regular_20,
                                         state_color(explorer->state));
        lv_obj_t *detail = create_label(panel,
                                        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NO_CURRENT_SNAPSHOT),
                                        &furnace_hmi_font_regular_16, OPERATOR_MUTED);
        if (heading == NULL || detail == NULL) {
            return false;
        }
        lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(detail, lv_pct(75));
        return true;
    }

    lv_obj_t *columns = create_transparent_container(explorer->content);
    lv_obj_t *quick_launch = create_panel(columns, false);
    mark_edge_row(quick_launch, OPERATOR_EDGE_RIGHT);
    lv_obj_t *visual_column = create_transparent_container(columns);
    if (columns == NULL || visual_column == NULL || quick_launch == NULL) {
        return false;
    }
    /* Faults outlive the run: a banner opens the Faults dialog (owner 2026-11-11). */
    if (explorer->state->faults_known && explorer->state->fault_total > 0U) {
        char banner_text[64];
        (void)snprintf(banner_text, sizeof(banner_text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BANNER_FORMAT),
                       (unsigned int)explorer->state->fault_total);
        lv_obj_t *banner = create_page_button(explorer, visual_column, banner_text, OPERATOR_TONE_DANGER,
                                              OPERATOR_ACTION_SHOW_FAULTS, 0);
        if (banner == NULL) {
            return false;
        }
        lv_obj_set_size(banner, lv_pct(100), 40);
    }
    lv_obj_t *readings = create_panel(visual_column, true);
    if (readings == NULL) {
        return false;
    }
    lv_obj_set_width(columns, lv_pct(100));
    lv_obj_set_flex_grow(columns, 1);
    lv_obj_set_flex_flow(columns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(columns, 8, LV_PART_MAIN);
    /* Match the quick-launch rail to one of the four equal-width bottom-nav
     * buttons. */
    lv_obj_set_width(quick_launch, nav_column_width(explorer));
    lv_obj_set_height(quick_launch, lv_pct(100));
    lv_obj_set_flex_flow(quick_launch, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(quick_launch, 6, LV_PART_MAIN);
    lv_obj_set_width(visual_column, 0);
    lv_obj_set_flex_grow(visual_column, 1);
    lv_obj_set_height(visual_column, lv_pct(100));
    lv_obj_set_flex_flow(visual_column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_width(readings, lv_pct(100));
    lv_obj_set_height(readings, 90);
    lv_obj_set_flex_flow(readings, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_ver(readings, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_column(readings, OPERATOR_SPACE, LV_PART_MAIN);
    char current[32];
    char target[32];
    char remaining[32];
    format_observation_value(current, sizeof(current), &explorer->state->current_temperature_c,
                             FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
    format_observation_value(target, sizeof(target), &explorer->state->target_temperature_c,
                             FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
    format_remaining(remaining, sizeof(remaining), &explorer->state->remaining_seconds);
    if (!make_primary_metric(readings,
                             ui_string(FURNACE_HMI_UI_STRING_UI_LAB_HOME_CURRENT_TEMPERATURE), current, &explorer->home_temperature) ||
        !make_metric(readings, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_READING_TARGET), target, &explorer->home_target) ||
        !make_metric(readings, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_REMAINING), remaining, &explorer->home_remaining)) {
        return false;
    }
    lv_obj_t *title = create_label(quick_launch,
                                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_QUICK_LAUNCH),
                                   &furnace_hmi_font_semibold_20, OPERATOR_TEXT);
    if (title == NULL) { return false; }
    if (explorer->favourite_count > 0U &&
        create_label(quick_launch, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAVOURITES),
                     &furnace_hmi_font_regular_13, OPERATOR_MUTED) == NULL) { return false; }
    for (size_t index = 0; index < explorer->favourite_count; ++index) {
        const uint8_t program_index = explorer->quick_launch_favourites[index];
        lv_obj_t *program = create_page_button(explorer, quick_launch,
                                                program_name_text(explorer, program_index),
                                                OPERATOR_TONE_TILE,
                                                OPERATOR_ACTION_PROGRAM_LOADING, (int)program_index);
        if (program == NULL) {
            return false;
        }
        style_quick_item(program);
        lv_obj_set_width(program, lv_pct(100));
        lv_obj_set_height(program, 48);
    }
    bool has_recent = false;
    for (size_t index = 0; index < explorer->recent_count; ++index) {
        const uint8_t program_index = explorer->quick_launch_recent[index];
        if (program_is_favourite(explorer, program_index)) { continue; }
        if (!has_recent && create_label(quick_launch,
                                        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECENT_PROGRAMS),
                                        &furnace_hmi_font_regular_13, OPERATOR_MUTED) == NULL) { return false; }
        has_recent = true;
        lv_obj_t *program = create_page_button(explorer, quick_launch,
                                                program_name_text(explorer, program_index),
                                                OPERATOR_TONE_TILE,
                                                OPERATOR_ACTION_PROGRAM_LOADING, (int)program_index);
        if (program == NULL) {
            return false;
        }
        style_quick_item(program);
        lv_obj_set_width(program, lv_pct(100));
        lv_obj_set_height(program, 48);
    }
    if (explorer->favourite_count == 0U && !has_recent &&
        create_label(quick_launch, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ADD_FAVOURITE_PROGRAM_PROMPT), &furnace_hmi_font_regular_14, OPERATOR_MUTED) == NULL) { return false; }
    lv_obj_t *spacer = create_transparent_container(quick_launch);
    if (spacer == NULL) {
        return false;
    }
    lv_obj_set_size(spacer, 0, 0);
    lv_obj_set_style_min_height(spacer, 8, LV_PART_MAIN);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_t *choose = create_page_button(explorer, quick_launch,
                                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_MANUAL),
                                           OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_MANUAL, 0);
    if (choose == NULL) {
        return false;
    }
    lv_obj_set_width(choose, lv_pct(100));
    lv_obj_set_height(choose, 48);
    if (!create_furnace_visual(explorer, visual_column, true)) {
        return false;
    }
    fit_quick_launch(quick_launch, spacer, choose);
    return true;
}

/* Three cards per row and three rows fill a card list, as in the web grid.
 * Call once the page is complete so the list has its final height. */
static void size_grid_cards(lv_obj_t *list, uint32_t columns)
{
    lv_obj_update_layout(list);
    const int32_t width = columns > 1U
        ? (lv_obj_get_content_width(list) - (int32_t)(columns - 1U) * OPERATOR_SPACE) / (int32_t)columns
        : lv_obj_get_content_width(list);
    const int32_t height = (lv_obj_get_content_height(list) - 2 * OPERATOR_SPACE) / 3;
    const uint32_t count = lv_obj_get_child_count(list);
    for (uint32_t index = 0U; index < count; ++index) {
        lv_obj_t *card = lv_obj_get_child(list, (int32_t)index);
        if (!lv_obj_check_type(card, &lv_label_class)) {
            lv_obj_set_size(card, width, height);
        }
    }
}

static bool make_program_card(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    const furnace_hmi_operator_program_t *program,
    int program_index
)
{
    lv_obj_t *card = create_page_button(explorer, parent, "", OPERATOR_TONE_TILE,
                                        OPERATOR_ACTION_PROGRAM_DETAIL, program_index);
    if (card == NULL) {
        return false;
    }
    lv_obj_set_width(card, lv_pct(100));
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(card, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(card, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 8, LV_PART_MAIN);
    lv_obj_t *name = create_label(card, program_name_text(explorer, (size_t)program_index), &furnace_hmi_font_regular_20, OPERATOR_TEXT);
    lv_obj_t *summary = create_transparent_container(card);
    if (name == NULL || summary == NULL) {
        return false;
    }
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(name, lv_pct(100));
    lv_obj_set_width(summary, lv_pct(100));
    lv_obj_set_height(summary, 28);
    lv_obj_set_flex_flow(summary, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(summary, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(summary, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_column(summary, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(summary, 1, LV_PART_MAIN);
    lv_obj_set_style_border_side(summary, LV_BORDER_SIDE_TOP, LV_PART_MAIN);
    lv_obj_set_style_border_color(summary, OPERATOR_DIVIDER, LV_PART_MAIN);
    /* A damaged program has no stages to summarize, and nothing to open (M21-7b). */
    if (program->damaged) {
        lv_obj_add_state(card, LV_STATE_DISABLED);
        return create_label(summary, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_DAMAGED),
                            &furnace_hmi_font_regular_14, OPERATOR_MUTED) != NULL;
    }
    char stage_count[32];
    char duration[32];
    char maximum[32];
    (void)snprintf(stage_count, sizeof(stage_count),
                   ui_string(program_authored_stage_count(program) == 1U
                                 ? FURNACE_HMI_UI_STRING_UI_LAB_STAGE_COUNT_ONE_FORMAT
                                 : FURNACE_HMI_UI_STRING_UI_LAB_STAGE_COUNT_FORMAT),
                   (unsigned int)program_authored_stage_count(program));
    const char *duration_text = program_duration(program);
    size_t duration_length = strlen(duration_text);
    if (duration_length >= sizeof(duration)) { duration_length = sizeof(duration) - 1U; }
    memcpy(duration, duration_text, duration_length);
    duration[duration_length] = '\0';
    const char *maximum_text = program_maximum(program);
    size_t maximum_length = strlen(maximum_text);
    if (maximum_length >= sizeof(maximum)) { maximum_length = sizeof(maximum) - 1U; }
    memcpy(maximum, maximum_text, maximum_length);
    maximum[maximum_length] = '\0';
    const char *summary_values[] = { stage_count, duration, maximum };
    for (size_t index = 0; index < sizeof(summary_values) / sizeof(summary_values[0]); ++index) {
        lv_obj_t *value = create_label(summary, summary_values[index], &furnace_hmi_font_regular_14, OPERATOR_MUTED);
        if (value == NULL) {
            return false;
        }
        lv_obj_set_width(value, 0);
        lv_obj_set_flex_grow(value, 1);
        lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
        if (index > 0U) {
            lv_obj_set_style_border_width(value, 1, LV_PART_MAIN);
            lv_obj_set_style_border_side(value, LV_BORDER_SIDE_LEFT, LV_PART_MAIN);
            lv_obj_set_style_border_color(value, OPERATOR_DIVIDER, LV_PART_MAIN);
            lv_obj_set_style_pad_left(value, 12, LV_PART_MAIN);
        }
        if (index == 2U) {
            lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
        }
    }
    return true;
}

static bool build_programs(furnace_hmi_operator_screens_t *explorer)
{
    if (!explorer->library_known) {
        /* The library is the controller's: not shown as empty, and nothing to edit. */
        furnace_hmi_ui_string_id_t text = FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_UNAVAILABLE;
        if (explorer->library_from_controller) {
            text = explorer->library_state == FURNACE_HMI_OPERATOR_LIBRARY_LOADING
                       ? FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_LOADING
                   : explorer->library_state == FURNACE_HMI_OPERATOR_LIBRARY_TOO_LARGE
                       ? FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_TOO_LARGE
                       : FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_STORAGE_UNAVAILABLE;
        }
        lv_obj_set_flex_flow(explorer->content, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(explorer->content, OPERATOR_SPACE, LV_PART_MAIN);
        /* WI-H13: the run records do not depend on the library. */
        lv_obj_t *history = create_page_button(explorer, explorer->content,
                                               ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY),
                                               OPERATOR_TONE_NAV, OPERATOR_ACTION_RUN_HISTORY, 0);
        if (history == NULL) {
            return false;
        }
        lv_obj_set_size(history, 162, 48);
        return create_label(explorer->content, ui_string(text), &furnace_hmi_font_regular_16,
                            OPERATOR_MUTED) != NULL;
    }
    const size_t program_count = listed_program_count(explorer);
    const size_t per_page = 6U;
    const size_t page_count = program_count == 0 ? 1 : (program_count + per_page - 1U) / per_page;
    /* The controller's library can shrink under the open page. */
    if ((size_t)explorer->program_page >= page_count) {
        explorer->program_page = (uint8_t)(page_count - 1U);
    }
    const size_t start = (size_t)explorer->program_page * per_page;
    const size_t end = start + per_page < program_count ? start + per_page : program_count;
    lv_obj_t *toolbar = create_transparent_container(explorer->content);
    lv_obj_t *list = create_transparent_container(explorer->content);
    if (toolbar == NULL || list == NULL) {
        return false;
    }
    lv_obj_set_width(toolbar, lv_pct(100));
    lv_obj_set_height(toolbar, 48);
    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(toolbar, 8, LV_PART_MAIN);
    lv_obj_set_width(list, lv_pct(100));
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(list, 8, LV_PART_MAIN);
    lv_obj_t *new_draft = create_page_button(explorer, toolbar,
                                             ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NEW_DRAFT),
                                             OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_NEW_DRAFT, 0);
    /* WI-H13 (owner 2026-11-30): the controller's run records. */
    lv_obj_t *run_history = create_page_button(explorer, toolbar,
                                               ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY),
                                               OPERATOR_TONE_NAV, OPERATOR_ACTION_RUN_HISTORY, 0);
    if (run_history == NULL) {
        return false;
    }
    lv_obj_set_width(run_history, 162);
    /* A newer listing is being read: what is shown is the previous complete one. */
    if (explorer->library_updating &&
        create_label(toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_UPDATING),
                     &furnace_hmi_font_regular_16, OPERATOR_MUTED) == NULL) {
        return false;
    }
    lv_obj_t *spacer = create_transparent_container(toolbar);
    lv_obj_t *pager = create_pager(explorer, toolbar, explorer->program_page, page_count,
                                   OPERATOR_ACTION_PREVIOUS_PROGRAM_PAGE,
                                   OPERATOR_ACTION_NEXT_PROGRAM_PAGE, OPERATOR_EDGE_BOTTOM);
    if (new_draft == NULL || spacer == NULL || pager == NULL) {
        return false;
    }
    lv_obj_set_width(new_draft, 162);
    lv_obj_set_size(spacer, 0, 1);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_t *columns[2] = {
        create_transparent_container(list),
        create_transparent_container(list),
    };
    if (columns[0] == NULL || columns[1] == NULL) {
        return false;
    }
    for (size_t column = 0; column < 2U; ++column) {
        lv_obj_set_width(columns[column], 0);
    lv_obj_set_flex_grow(columns[column], 1);
        lv_obj_set_height(columns[column], lv_pct(100));
        lv_obj_set_flex_flow(columns[column], LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(columns[column], 8, LV_PART_MAIN);
    }
    if (program_count == 0 && create_label(columns[0], ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EMPTY_LIBRARY), &furnace_hmi_font_regular_16, OPERATOR_MUTED) == NULL) { return false; }
    for (size_t position = start; position < end; ++position) {
        const size_t index = listed_program_at(explorer, position);
        if (index >= FURNACE_HMI_OPERATOR_MAX_PROGRAMS ||
            !make_program_card(explorer, columns[(position - start) % 2U],
                               &explorer->programs[index], (int)index)) {
            return false;
        }
    }
    /* Two columns of three cards fill the page (web 2 x 3 grid). */
    if (program_count > 0) {
        size_grid_cards(columns[0], 1U);
        size_grid_cards(columns[1], 1U);
    }
    return true;
}

static bool make_stage_card(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list,
                            size_t index, bool editable);

/* One headline fact: 13 px caption over a 24 px value. */
static bool make_program_fact(lv_obj_t *parent, const char *caption, const char *value)
{
    lv_obj_t *fact = create_transparent_container(parent);
    if (fact == NULL) {
        return false;
    }
    lv_obj_set_width(fact, 0);
    lv_obj_set_flex_grow(fact, 1);
    lv_obj_set_height(fact, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(fact, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(fact, 0, LV_PART_MAIN);
    return create_label(fact, caption, &furnace_hmi_font_regular_13, OPERATOR_MUTED) != NULL &&
           create_label(fact, value, &furnace_hmi_font_regular_24, OPERATOR_TEXT) != NULL;
}

/* One Duration line: 13 px caption on the left, 18 px value on the right. */
static bool make_program_duration_row(lv_obj_t *parent, const char *caption, const char *value)
{
    lv_obj_t *row = create_transparent_container(parent);
    if (row == NULL) {
        return false;
    }
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return create_label(row, caption, &furnace_hmi_font_regular_13, OPERATOR_MUTED) != NULL &&
           create_label(row, value, &furnace_hmi_font_regular_18, OPERATOR_TEXT) != NULL;
}

/* Program facts tile (web appendProgramFacts): Stages and Max. temp, then
 * Duration with Curing, Est. cooling and Est. total. */
static lv_obj_t *make_program_facts(lv_obj_t *parent, const furnace_hmi_operator_program_t *program)
{
    lv_obj_t *facts = lv_obj_create(parent);
    if (facts == NULL) {
        return NULL;
    }
    operator_theme_info_tile(facts);
    remove_scroll(facts);
    lv_obj_set_style_pad_hor(facts, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(facts, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_row(facts, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(facts, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *top_row = create_transparent_container(facts);
    lv_obj_t *duration = create_transparent_container(facts);
    if (top_row == NULL || duration == NULL) {
        return NULL;
    }
    /* Web .program-fact-row: 79 px, values centred in it. */
    lv_obj_set_size(top_row, lv_pct(100), 79);
    lv_obj_set_flex_align(top_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(top_row, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_flex_flow(top_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_width(duration, lv_pct(100));
    lv_obj_set_height(duration, 0);
    lv_obj_set_flex_grow(duration, 1);
    lv_obj_set_flex_flow(duration, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(duration, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_top(duration, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_border_width(duration, 1, LV_PART_MAIN);
    lv_obj_set_style_border_side(duration, LV_BORDER_SIDE_TOP, LV_PART_MAIN);
    operator_theme_border(duration, FURNACE_HMI_COLOR_HAIRLINE_STRONG, LV_PART_MAIN);
    char count[16];
    (void)snprintf(count, sizeof(count), "%u", (unsigned int)program_authored_stage_count(program));
    if (!make_program_fact(top_row, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGES), count) ||
        !make_program_fact(top_row, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MAX_TEMPERATURE),
                           program_maximum_number(program)) ||
        create_label(duration, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DURATION),
                     &furnace_hmi_font_regular_16, OPERATOR_TEXT) == NULL ||
        !make_program_duration_row(duration, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DURATION_CURING),
                                   program_duration(program)) ||
        !make_program_duration_row(duration, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DURATION_EST_COOLING),
                                   program_cooling(program)) ||
        !make_program_duration_row(duration, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DURATION_EST_TOTAL),
                                   program_total(program))) {
        return NULL;
    }
    return facts;
}

/* Flat panel that holds a program trajectory. */
static lv_obj_t *make_program_graph_panel(lv_obj_t *parent)
{
    lv_obj_t *graph = create_transparent_container(parent);
    if (graph == NULL) {
        return NULL;
    }
    lv_obj_set_flex_flow(graph, LV_FLEX_FLOW_COLUMN);
    return graph;
}

static bool fill_program_graph(furnace_hmi_operator_screens_t *explorer, lv_obj_t *graph)
{
    return make_trajectory(explorer, graph, 0);
}

static const int32_t program_quarter_columns[] = {
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
};
static const int32_t program_single_row[] = { LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
static const int32_t program_loading_rows[] = { LV_GRID_FR(1), 48, LV_GRID_TEMPLATE_LAST };

/* Title row shared by Program details and Load program: Back and the name. */
static lv_obj_t *make_program_title_row(
    furnace_hmi_operator_screens_t *explorer,
    operator_action_t back_action
)
{
    lv_obj_t *toolbar = create_transparent_container(explorer->content);
    if (toolbar == NULL) {
        return NULL;
    }
    lv_obj_set_size(toolbar, lv_pct(100), 48);
    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(toolbar, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *back = create_page_button(explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK),
                                        OPERATOR_TONE_NAV, back_action, 0);
    lv_obj_t *title = create_label(toolbar, program_name_text(explorer, explorer->selected_program),
                                   &furnace_hmi_font_regular_24, OPERATOR_TEXT);
    if (back == NULL || title == NULL) {
        return NULL;
    }
    lv_obj_set_width(back, 95);
    lv_obj_set_width(title, 0);
    lv_obj_set_flex_grow(title, 1);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    return toolbar;
}

static bool program_editor_error(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity);

static bool build_program_editor(furnace_hmi_operator_screens_t *explorer)
{
    const size_t count = editor_stage_count(explorer);
    lv_obj_t *toolbar = create_transparent_container(explorer->content);
    lv_obj_t *list = create_transparent_container(explorer->content);
    lv_obj_t *actions = create_transparent_container(explorer->content);
    mark_edge_row(actions, OPERATOR_EDGE_TOP);
    if (toolbar == NULL || list == NULL || actions == NULL) { return false; }
    /* Back, the editable name, then compact stage actions share one row. */
    lv_obj_set_size(toolbar, lv_pct(100), 48);
    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(toolbar, 8, LV_PART_MAIN);
    lv_obj_t *back = create_page_button(explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK),
                                        OPERATOR_TONE_NAV, OPERATOR_ACTION_LEAVE_PROGRAM_EDITOR, 0);
    lv_obj_t *name = create_page_button(
        explorer, toolbar,
        explorer->program_editor_name[0] == '\0' ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_NAME_PLACEHOLDER)
                                                  : explorer->program_editor_name,
        OPERATOR_TONE_WELL, OPERATOR_ACTION_SHOW_RENAME, 0);
    lv_obj_t *add = create_page_button(explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ADD_STAGE_ACTION),
                                       OPERATOR_TONE_PRIMARY,
                                       OPERATOR_ACTION_ADD_STAGE, 0);
    lv_obj_t *edit = create_page_button(explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_STAGES),
                                        OPERATOR_TONE_EDIT, OPERATOR_ACTION_STAGE_EDITOR, 0);
    if (back == NULL || name == NULL || add == NULL || edit == NULL) { return false; }
    lv_obj_set_width(back, 95);
    lv_obj_set_width(name, 0);
    lv_obj_set_flex_grow(name, 1);
    lv_obj_set_style_pad_hor(name, 12, LV_PART_MAIN);
    lv_obj_t *name_label = lv_obj_get_child(name, 0);
    if (name_label != NULL) {
        lv_obj_set_width(name_label, lv_pct(100));
        lv_label_set_long_mode(name_label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(name_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_style_text_font(name_label, &furnace_hmi_font_regular_18, LV_PART_MAIN);
    }
    lv_obj_set_width(add, 140);
    lv_obj_set_width(edit, 140);
    lv_obj_t *compact_labels[] = { lv_obj_get_child(add, 0), lv_obj_get_child(edit, 0) };
    for (size_t index = 0U; index < 2U; ++index) {
        if (compact_labels[index] != NULL && lv_obj_check_type(compact_labels[index], &lv_label_class)) {
            lv_obj_set_style_text_font(compact_labels[index], &furnace_hmi_font_semibold_14, LV_PART_MAIN);
        }
    }
    if (count >= OPERATOR_STAGES_MAX(explorer)) { lv_obj_add_state(add, LV_STATE_DISABLED); }
    if (count == 0U) { lv_obj_add_state(edit, LV_STATE_DISABLED); }

    /* Stage cards match Program stages; tapping a card edits that stage. */
    lv_obj_set_width(list, lv_pct(100));
    lv_obj_set_height(list, 1);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(list, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(list, 8, LV_PART_MAIN);
    if (count == 0U &&
        create_label(list, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EMPTY_PROGRAM_STAGES),
                     &furnace_hmi_font_regular_16, OPERATOR_MUTED) == NULL) {
        return false;
    }
    for (size_t index = 0; index < count; ++index) {
        if (!make_stage_card(explorer, list, index, true)) { return false; }
    }

    /* No bottom navigation here: Cancel and Save are the only ways out, and
     * leaving with unsaved changes asks first. */
    lv_obj_set_width(actions, lv_pct(100));
    lv_obj_set_height(actions, 48);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(actions, 8, LV_PART_MAIN);
    lv_obj_t *cancel = create_page_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL),
                                          OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_LEAVE_PROGRAM_EDITOR, 0);
    lv_obj_t *save = create_page_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM),
                                        OPERATOR_TONE_PRIMARY,
                                        OPERATOR_ACTION_SHOW_SAVE, 0);
    if (cancel == NULL || save == NULL) { return false; }
    lv_obj_set_flex_grow(cancel, 1);
    lv_obj_set_flex_grow(save, 1);
    /* The controller's check (WI-A06): its first error disables Save; otherwise the curing
     * estimate, or that the draft is still being checked or the controller is not answering. */
    char error[112];
    const bool invalid = program_editor_error(explorer, error, sizeof(error));
    if (invalid) {
        lv_obj_add_state(save, LV_STATE_DISABLED);
    }
    if (count > 0U && error[0] != '\0') {
        lv_obj_t *note = create_label(explorer->content, error, &furnace_hmi_font_regular_14,
                                      invalid ? OPERATOR_THEME_RED_TEXT : OPERATOR_MUTED);
        if (note == NULL) { return false; }
        lv_obj_set_width(note, lv_pct(100));
        lv_obj_move_to_index(note, (int32_t)lv_obj_get_index(actions));
    }
    if (count > 0U) {
        size_grid_cards(list, 3U);
    }
    return true;
}

static bool build_program_loading(furnace_hmi_operator_screens_t *explorer)
{
    /* Reached from Home Quick launch only: the graph at full height over three
     * quarters, the facts in the fourth with Start program beneath them. */
    const furnace_hmi_operator_program_t *program = selected_program_entry(explorer);
    prepare_program_preview(explorer, program);
    lv_obj_t *toolbar = make_program_title_row(explorer, OPERATOR_ACTION_HOME);
    lv_obj_t *columns = create_transparent_container(explorer->content);
    if (toolbar == NULL || columns == NULL) {
        return false;
    }
    lv_obj_set_width(columns, lv_pct(100));
    lv_obj_set_height(columns, 1);
    lv_obj_set_flex_grow(columns, 1);
    lv_obj_set_grid_dsc_array(columns, program_quarter_columns, program_loading_rows);
    lv_obj_set_style_pad_column(columns, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_row(columns, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *graph = make_program_graph_panel(columns);
    lv_obj_t *facts = make_program_facts(columns, program);
    lv_obj_t *start = create_page_button(explorer, columns,
                                         ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM),
                                         OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_RUNNING, 0);
    if (graph == NULL || facts == NULL || start == NULL) {
        return false;
    }
    lv_obj_set_grid_cell(graph, LV_GRID_ALIGN_STRETCH, 0, 3, LV_GRID_ALIGN_STRETCH, 0, 2);
    lv_obj_set_grid_cell(facts, LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(start, LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    operator_theme_set_edge_side(start, OPERATOR_EDGE_TOP);
    return fill_program_graph(explorer, graph);
}

static void format_running_time_value(char *text, size_t capacity,
                                      const furnace_hmi_i32_value_t *value)
{
    if (value->validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT && value->value >= 0) {
        (void)snprintf(text, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_HOURS_MINUTES_FORMAT),
                       (long)(value->value / 3600), (long)((value->value / 60) % 60));
    }
    else {
        copy_text_bounded(text, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_TIME_UNKNOWN));
    }
}

/* The number alone: the reading label carries the unit ("Est. power kW"). */
static void format_power_value(char *text, size_t capacity, const furnace_hmi_i32_value_t *power)
{
    if (power->validity == FURNACE_HMI_VALUE_VALIDITY_CURRENT) {
        const int32_t value = power->value;
        (void)snprintf(text, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_POWER_NUMBER_FORMAT),
                       value / 100, value >= 0 ? value % 100 : -(value % 100));
    }
    else {
        (void)snprintf(text, capacity, "%s", ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
    }
}

/* STATUS hold_progress, wire 0.18. The condition may suspend credit before the
 * controller changes phase (PROF-17). Never infer treatment from a clock. */
enum { HOLD_AWAITING = 1, HOLD_QUALIFYING, HOLD_TREATING, HOLD_INTERRUPTED, HOLD_COMPLETED };
enum { HOLD_NO_SAMPLE = 1, HOLD_IN_BAND, HOLD_BELOW, HOLD_ABOVE, HOLD_INVALID,
       HOLD_STALE, HOLD_CLOCK_ANOMALY, HOLD_SUSPENDED };

static bool running_hold(const furnace_hmi_dashboard_state_t *s)
{
    return s->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM &&
           s->run_phase == FURNACE_HMI_RUN_PHASE_CURING && s->stage_kind == FURNACE_HMI_STAGE_KIND_HOLD;
}

static furnace_hmi_ui_string_id_t hold_title(const furnace_hmi_dashboard_state_t *s)
{
    const furnace_hmi_hold_progress_t *h = &s->hold;
    if (!running_hold(s) || !state_is_current(s) || !h->present) {
        return FURNACE_HMI_UI_STRING_UI_LAB_HOLD_UNKNOWN;
    }
    if (s->run_state == FURNACE_HMI_RUN_STATE_PAUSED || h->condition == HOLD_SUSPENDED) {
        return FURNACE_HMI_UI_STRING_UI_LAB_STATE_PAUSED;
    }
    const bool outside = h->condition == HOLD_BELOW || h->condition == HOLD_ABOVE;
    switch (h->phase) {
    case HOLD_AWAITING:
        return outside ? FURNACE_HMI_UI_STRING_UI_LAB_HOLD_APPROACH : FURNACE_HMI_UI_STRING_UI_LAB_HOLD_WAIT;
    case HOLD_QUALIFYING:
    case HOLD_TREATING:
        if (outside) { return FURNACE_HMI_UI_STRING_UI_LAB_HOLD_OUTSIDE; }
        if (h->condition != HOLD_IN_BAND || s->run_state != FURNACE_HMI_RUN_STATE_RUNNING || s->awaiting_decision) {
            return FURNACE_HMI_UI_STRING_UI_LAB_HOLD_INTERRUPTED;
        }
        if (h->phase == HOLD_TREATING) { return FURNACE_HMI_UI_STRING_UI_LAB_HOLD_ACTIVE; }
        return h->credited_s || h->interruptions ? FURNACE_HMI_UI_STRING_UI_LAB_HOLD_REQUALIFY
                                                : FURNACE_HMI_UI_STRING_UI_LAB_HOLD_QUALIFY;
    case HOLD_INTERRUPTED: return FURNACE_HMI_UI_STRING_UI_LAB_HOLD_INTERRUPTED;
    case HOLD_COMPLETED: return FURNACE_HMI_UI_STRING_UI_LAB_HOLD_COMPLETE;
    default: return FURNACE_HMI_UI_STRING_UI_LAB_HOLD_UNKNOWN;
    }
}

static void program_clock(char *text, size_t capacity, uint32_t seconds)
{
    (void)snprintf(text, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_HOLD_TIME_FORMAT),
                   (unsigned)(seconds / 3600U), (unsigned)(seconds / 60U % 60U), (unsigned)(seconds % 60U));
}

static void hold_readings(const furnace_hmi_dashboard_state_t *s, furnace_hmi_ui_string_id_t *names,
                          char values[][32])
{
    static const furnace_hmi_ui_string_id_t conditions[] = {
        [0] = FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN,
        [HOLD_NO_SAMPLE] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_NO_SAMPLE,
        [HOLD_IN_BAND] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_IN,
        [HOLD_BELOW] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_LOW,
        [HOLD_ABOVE] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_HIGH,
        [HOLD_INVALID] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_INVALID,
        [HOLD_STALE] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_STALE,
        [HOLD_CLOCK_ANOMALY] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_CLOCK,
        [HOLD_SUSPENDED] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_SUSPENDED,
    };
    const furnace_hmi_hold_progress_t *h = &s->hold;
    const furnace_hmi_ui_string_id_t title = hold_title(s);
    names[0] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_STAGE;
    names[1] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_CREDIT;
    names[2] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_CONDITION;
    if (!state_is_current(s) || !h->present) {
        for (size_t i = 0; i < 3; ++i) {
            copy_text_bounded(values[i], sizeof(values[i]), ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
        }
        return;
    }
    program_clock(values[0], sizeof(values[0]), h->elapsed_s);
    program_clock(values[1], sizeof(values[1]), h->credited_s);
    if (title == FURNACE_HMI_UI_STRING_UI_LAB_HOLD_ACTIVE) {
        names[2] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_LEFT;
        program_clock(values[2], sizeof(values[2]), h->remaining_s);
    } else if (title == FURNACE_HMI_UI_STRING_UI_LAB_HOLD_QUALIFY ||
               title == FURNACE_HMI_UI_STRING_UI_LAB_HOLD_REQUALIFY) {
        names[2] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_STABLE;
        program_clock(values[2], sizeof(values[2]), h->qualification_s);
    } else {
        const size_t index = h->condition < sizeof(conditions) / sizeof(conditions[0]) ? h->condition : 0U;
        copy_text_bounded(values[2], sizeof(values[2]), ui_string(conditions[index]));
    }
}

static bool program_timing_live(const furnace_hmi_dashboard_state_t *s)
{
    return state_is_current(s) && s->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM && s->timing.present;
}

static bool running_ramp(const furnace_hmi_dashboard_state_t *s)
{
    return program_timing_live(s) && s->run_phase == FURNACE_HMI_RUN_PHASE_CURING &&
           s->stage_kind == FURNACE_HMI_STAGE_KIND_HEATING;
}

/* STATUS ramp_phase values, wire 0.18. Neither time nor lag is estimated locally. */
static void update_ramp_title(lv_obj_t *label, const furnace_hmi_dashboard_state_t *s)
{
    const furnace_hmi_ramp_progress_t *r = &s->ramp;
    char title[160], detail[112], clock[24], deviation[24];
    const char *phase = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RAMP_UNKNOWN);
    if (s->run_state == FURNACE_HMI_RUN_STATE_PAUSED) {
        phase = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STATE_PAUSED);
    } else if (r->present && s->run_state == FURNACE_HMI_RUN_STATE_RUNNING) {
        switch (r->phase) {
        case 1U: phase = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RAMPING); break;
        case 2U:
            program_clock(clock, sizeof(clock), r->holdback_s);
            if (s->timing.process_valid && s->timing.setpoint_valid) {
                format_decicelsius(r->deviation, deviation, sizeof(deviation));
            } else {
                copy_text_bounded(deviation, sizeof(deviation), ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
            }
            (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RAMP_HELD_FORMAT),
                           clock, deviation);
            phase = detail;
            break;
        case 3U:
            program_clock(clock, sizeof(clock), r->target_wait_s);
            (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RAMP_WAIT_FORMAT), clock);
            phase = detail;
            break;
        case 4U: phase = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RAMP_ARRIVED); break;
        default: break;
        }
    }
    (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_IDENTITY_FORMAT),
                   (unsigned)s->stage_index + 1U, (unsigned)s->stage_count, phase);
    lv_label_set_text(label, title);
}

static bool make_program_clocks(furnace_hmi_operator_screens_t *e, lv_obj_t *row)
{
    static const furnace_hmi_ui_string_id_t names[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_ELAPSED, FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_NOMINAL,
        FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ACCEPTED, FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_USED,
        FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_LIMIT
    };
    lv_obj_set_size(row, lv_pct(100), 44);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        lv_obj_t *pair = create_transparent_container(row);
        if (!pair) { return false; }
        lv_obj_set_size(pair, LV_SIZE_CONTENT, lv_pct(100));
        lv_obj_set_flex_flow(pair, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(pair, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(pair, 0, LV_PART_MAIN);
        if (!create_label(pair, ui_string(names[i]), &furnace_hmi_font_regular_14, OPERATOR_MUTED)) { return false; }
        e->program_clocks[i] = create_label(pair, "", &furnace_hmi_font_semibold_16, OPERATOR_TEXT);
        if (!e->program_clocks[i]) { return false; }
    }
    e->program_overrun = create_label(row, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_OVERRUN),
                                      &furnace_hmi_font_semibold_16, OPERATOR_THEME_AMBER_TEXT);
    return e->program_overrun != NULL;
}

static void update_program_clocks(furnace_hmi_operator_screens_t *e)
{
    const furnace_hmi_program_timing_t *t = &e->state->timing;
    const uint32_t seconds[] = {t->elapsed_s, t->nominal_s, t->accepted_s, t->running_s, t->limit_s};
    for (size_t i = 0; i < sizeof(seconds) / sizeof(seconds[0]); ++i) {
        char value[24];
        program_clock(value, sizeof(value), seconds[i]);
        lv_label_set_text(e->program_clocks[i], value);
    }
    lv_label_set_text(e->program_overrun, t->overrun && !t->limit_stop ?
                      ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_OVERRUN) : "");
    if (t->overrun && !t->limit_stop) { lv_obj_remove_flag(e->program_overrun, LV_OBJ_FLAG_HIDDEN); }
    else { lv_obj_add_flag(e->program_overrun, LV_OBJ_FLAG_HIDDEN); }
}

/* One line of label/value readings from current controller observations.
 * Hold: stage, credit, phase detail and both temperatures. Other curing stages
 * show Elapsed, Remaining, Current, Target and Est. power. Automatic cooling
 * keeps curing Elapsed and adds only cooling time and its estimate, so no
 * label is repeated. */
static void update_running_readings(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer->running_reading_values[0] == NULL) {
        return;
    }
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    const bool cooling = state->run_phase == FURNACE_HMI_RUN_PHASE_COOLING;
    furnace_hmi_ui_string_id_t names[FURNACE_HMI_OPERATOR_RUNNING_READING_COUNT];
    char values[FURNACE_HMI_OPERATOR_RUNNING_READING_COUNT][32];
    if (explorer->program_overrun) { update_program_clocks(explorer); }
    if (explorer->ramp_title) { update_ramp_title(explorer->ramp_title, state); }
    if (running_ramp(state)) {
        const furnace_hmi_ramp_progress_t *r = &state->ramp;
        names[0] = FURNACE_HMI_UI_STRING_UI_LAB_HOLD_STAGE;
        names[1] = FURNACE_HMI_UI_STRING_UI_LAB_RAMP_NOMINAL;
        names[2] = FURNACE_HMI_UI_STRING_UI_LAB_RAMP_DELAY;
        const uint32_t seconds[] = {r->elapsed_s, r->nominal_s, r->delay_s};
        for (size_t i = 0; i < 3; ++i) {
            if (r->present) { program_clock(values[i], sizeof(values[i]), seconds[i]); }
            else { copy_text_bounded(values[i], sizeof(values[i]), ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN)); }
        }
    } else if (running_hold(state)) {
        hold_readings(state, names, values);
    } else {
        names[0] = FURNACE_HMI_UI_STRING_UI_LAB_ELAPSED;
        format_running_time_value(values[0], sizeof(values[0]), &state->elapsed_seconds);
        if (cooling) {
            names[1] = FURNACE_HMI_UI_STRING_UI_LAB_READING_COOLING;
            format_running_time_value(values[1], sizeof(values[1]), &state->cooling_elapsed_seconds);
            names[2] = FURNACE_HMI_UI_STRING_UI_LAB_READING_EST_REMAINING;
            format_running_time_value(values[2], sizeof(values[2]), &state->cooling_remaining_seconds);
        }
        else {
            names[1] = FURNACE_HMI_UI_STRING_UI_LAB_REMAINING;
            format_running_time_value(values[1], sizeof(values[1]), &state->remaining_seconds);
            names[2] = FURNACE_HMI_UI_STRING_UI_LAB_READING_CURRENT;
            format_observation_value(values[2], sizeof(values[2]), &state->current_temperature_c,
                                     FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
        }
    }
    if (running_ramp(state) || (running_hold(state) && program_timing_live(state))) {
        const furnace_hmi_program_timing_t *t = &state->timing;
        names[3] = t->chamber ? FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHAMBER : FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_PROCESS;
        names[4] = FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_SETPOINT;
        if (t->process_valid) { format_decicelsius(t->process, values[3], sizeof(values[3])); }
        else { copy_text_bounded(values[3], sizeof(values[3]), ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN)); }
        if (t->setpoint_valid) { format_decicelsius(t->setpoint, values[4], sizeof(values[4])); }
        else { copy_text_bounded(values[4], sizeof(values[4]), ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN)); }
    } else {
        const bool temperatures_last = cooling || running_hold(state);
        names[3] = temperatures_last ? FURNACE_HMI_UI_STRING_UI_LAB_READING_CURRENT : FURNACE_HMI_UI_STRING_UI_LAB_READING_TARGET;
        format_observation_value(values[3], sizeof(values[3]),
                                 temperatures_last ? &state->current_temperature_c : &state->target_temperature_c,
                                 FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
        if (temperatures_last) {
            names[4] = FURNACE_HMI_UI_STRING_UI_LAB_READING_TARGET;
            format_observation_value(values[4], sizeof(values[4]), &state->target_temperature_c,
                                     FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
        }
        else {
            names[4] = FURNACE_HMI_UI_STRING_UI_LAB_READING_ESTIMATED_POWER;
            format_power_value(values[4], sizeof(values[4]), &state->estimated_power_kw_x100);
        }
    }
    for (size_t index = 0; index < FURNACE_HMI_OPERATOR_RUNNING_READING_COUNT; ++index) {
        lv_label_set_text(explorer->running_reading_names[index], ui_string(names[index]));
        lv_label_set_text(explorer->running_reading_values[index], values[index]);
    }
}

static bool make_running_readings(furnace_hmi_operator_screens_t *explorer, lv_obj_t *parent)
{
    for (size_t index = 0; index < FURNACE_HMI_OPERATOR_RUNNING_READING_COUNT; ++index) {
        lv_obj_t *pair = create_transparent_container(parent);
        if (pair == NULL) {
            return false;
        }
        lv_obj_set_size(pair, LV_SIZE_CONTENT, lv_pct(100));
        lv_obj_set_flex_flow(pair, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(pair, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(pair, 6, LV_PART_MAIN);
        explorer->running_reading_names[index] = create_label(pair, "", &furnace_hmi_font_regular_14, OPERATOR_MUTED);
        explorer->running_reading_values[index] = create_label(pair, "", &furnace_hmi_font_semibold_16, OPERATOR_TEXT);
        if (explorer->running_reading_names[index] == NULL || explorer->running_reading_values[index] == NULL) {
            return false;
        }
    }
    update_running_readings(explorer);
    return true;
}

static void show_cooling_toggle(furnace_hmi_operator_screens_t *explorer, bool visible)
{
    lv_obj_t *toggle = explorer->cooling_toggle;
    if (toggle == NULL || visible == !lv_obj_has_flag(toggle, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
    if (visible) {
        lv_obj_remove_flag(toggle, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_add_flag(toggle, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_pad_right(lv_obj_get_parent(toggle), visible ? 0 : 14, LV_PART_MAIN);
}

static bool build_running(furnace_hmi_operator_screens_t *explorer)
{
    explorer->cooling_toggle = NULL;
    lv_obj_t *phase = create_transparent_container(explorer->content);
    lv_obj_t *readings = lv_obj_create(explorer->content);
    if (program_timing_live(explorer->state)) {
        lv_obj_t *clocks = create_transparent_container(explorer->content);
        if (!clocks || !make_program_clocks(explorer, clocks)) { return false; }
    }
    lv_obj_t *middle = create_transparent_container(explorer->content);
    lv_obj_t *actions = create_transparent_container(explorer->content);
    mark_edge_row(actions, OPERATOR_EDGE_TOP);
    if (phase == NULL || readings == NULL || middle == NULL || actions == NULL || !make_run_notices(explorer)) {
        return false;
    }
    const bool compact_view = lv_obj_get_height(explorer->root) <= 400;

    /* Title (web run-title): the program name, tap for run details, and the
     * stage or phase in amber on the right. */
    lv_obj_set_width(phase, lv_pct(100));
    lv_obj_set_height(phase, 28);
    lv_obj_set_flex_flow(phase, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(phase, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(phase, OPERATOR_SPACE, LV_PART_MAIN);
    if (explorer->state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL) {
        lv_obj_add_flag(phase, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_t *program_name = create_page_button(explorer, phase, explorer->state->program_name,
        OPERATOR_TONE_FLAT, OPERATOR_ACTION_SHOW_RUN_DETAILS, 0);
    add_faults_button(explorer, phase, 28);
    if (!program_name) { return false; }
    lv_obj_set_style_min_height(program_name, 28, LV_PART_MAIN); lv_obj_set_height(program_name, 28);
    lv_obj_set_style_pad_all(program_name, 0, LV_PART_MAIN); lv_obj_set_style_border_width(program_name, 0, LV_PART_MAIN);
    lv_obj_set_width(program_name, 0);
    lv_obj_set_flex_grow(program_name, 1);
    lv_obj_t *name_label = lv_obj_get_child(program_name, 0);
    if (name_label) {
        lv_obj_set_width(name_label, lv_pct(100)); lv_label_set_long_mode(name_label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(name_label, &furnace_hmi_font_regular_20, LV_PART_MAIN);
        lv_obj_align(name_label, LV_ALIGN_LEFT_MID, 0, 0);
    }
    /* "3 / 4 - Heating" (web stageKindLabel); the controller's stage name when
     * the kind is not reported. */
    const furnace_hmi_stage_kind_t stage_kind = explorer->state->stage_kind;
    const char *stage_label = stage_kind == FURNACE_HMI_STAGE_KIND_HEATING
        ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HEATING)
        : stage_kind == FURNACE_HMI_STAGE_KIND_HOLD ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HOLD)
                                                    : explorer->state->stage_name;
    if (running_hold(explorer->state)) { stage_label = ui_string(hold_title(explorer->state)); }
    char phase_text[96];
    snprintf(phase_text, sizeof(phase_text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_IDENTITY_FORMAT),
        (unsigned)explorer->state->stage_index + 1U, (unsigned)explorer->state->stage_count, stage_label);
    const char *phase_label = explorer->state->run_phase == FURNACE_HMI_RUN_PHASE_COOLING
        ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_AUTOMATIC_COOLING)
        : explorer->state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL ? explorer->state->stage_name : phase_text;
    /* A lost link or a controller fault replaces the stage label; neither is animated. */
    const bool link_lost = !state_is_current(explorer->state);
    const bool run_fault = !link_lost && explorer->state->run_state == FURNACE_HMI_RUN_STATE_FAULT;
    const bool run_complete = !link_lost && explorer->state->run_state == FURNACE_HMI_RUN_STATE_COMPLETE;
    const bool run_stopped = !link_lost && run_was_stopped(explorer);
    /* The phase decides: a finished run that still cools is never "complete" (M21-2b review). */
    const bool cooling_now = explorer->state->run_phase == FURNACE_HMI_RUN_PHASE_COOLING;
    const bool limit_stop = program_timing_live(explorer->state) && explorer->state->timing.limit_stop;
    if (limit_stop) {
        phase_label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_RUNTIME_LIMIT);
    }
    else if (run_stopped && cooling_now) {
        phase_label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STOPPED_COOLING);
    }
    else if (run_complete && !cooling_now) {
        phase_label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_COOLING_COMPLETE);
    }
    else if (!link_lost && explorer->state->awaiting_decision) {
        phase_label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_AWAITING_DECISION);
    }
    lv_color_t phase_color = OPERATOR_THEME_AMBER_TEXT;
    if (link_lost) {
        phase_label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_LOST_TITLE);
        phase_color = OPERATOR_STALE;
    }
    else if (run_fault) {
        phase_label = ui_string(fault_alert_titles[explorer->state->fault_kind < FURNACE_HMI_FAULT_KIND_COUNT
            ? explorer->state->fault_kind : FURNACE_HMI_FAULT_KIND_NONE]);
        phase_color = OPERATOR_THEME_RED_TEXT;
    }
    lv_obj_t *phase_value = create_label(phase, phase_label, &furnace_hmi_font_regular_14, phase_color);
    if (!phase_value) { return false; }
    if (running_ramp(explorer->state) && !explorer->state->awaiting_decision && !run_fault && !limit_stop) {
        explorer->ramp_title = phase_value;
    }

    /* One reading line above the visuals, in every view (web run-readings). */
    operator_theme_info_tile(readings);
    remove_scroll(readings);
    lv_obj_set_size(readings, lv_pct(100), 50);
    lv_obj_set_style_pad_hor(readings, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(readings, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(readings, 12, LV_PART_MAIN);
    lv_obj_set_flex_flow(readings, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(readings, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (!make_running_readings(explorer, readings)) { return false; }
    int64_t window_end = 0;
    bool overflows = false;
    if (explorer->running_view_mode != 2U && running_cooling_window(explorer, &window_end, &overflows)) {
        /* Offered once measured cooling passes the start-of-cooling window;
         * telemetry shows it without rebuilding the page. */
        lv_obj_t *toggle = create_page_button(
            explorer, readings,
            ui_string(explorer->running_cooling_full ? FURNACE_HMI_UI_STRING_UI_LAB_HIDE_COOLING
                                                     : FURNACE_HMI_UI_STRING_UI_LAB_SHOW_COOLING),
            OPERATOR_TONE_COOLING, OPERATOR_ACTION_TOGGLE_COOLING, 0);
        if (toggle == NULL) { return false; }
        lv_obj_set_size(toggle, 140, lv_pct(100));
        lv_obj_set_style_min_height(toggle, 0, LV_PART_MAIN);
        lv_obj_set_style_border_side(toggle, LV_BORDER_SIDE_LEFT, LV_PART_MAIN);
        lv_obj_set_style_shadow_opa(toggle, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_t *toggle_label = lv_obj_get_child(toggle, 0);
        if (toggle_label != NULL) {
            lv_obj_set_style_text_font(toggle_label, &furnace_hmi_font_semibold_14, LV_PART_MAIN);
        }
        explorer->cooling_toggle = toggle;
        lv_obj_add_flag(toggle, LV_OBJ_FLAG_HIDDEN);
        show_cooling_toggle(explorer, overflows);
    }

    lv_obj_set_width(middle, lv_pct(100));
    /* Give the flex child a non-zero base so LVGL can distribute the
     * remaining content height at both the 800x480 target and the compact
     * 640x360 structural floor. */
    lv_obj_set_height(middle, 1);
    lv_obj_set_style_min_height(middle, compact_view ? 72 : 0, LV_PART_MAIN);
    lv_obj_set_flex_grow(middle, 1);
    lv_obj_set_flex_flow(middle, explorer->running_view_mode == 1U
                                      ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_column(middle, OPERATOR_SPACE, LV_PART_MAIN);
    if (explorer->running_view_mode == 0U) {
        if (!make_trajectory(explorer, middle, 0)) {
            return false;
        }
    }
    else if (explorer->running_view_mode == 1U) {
        /* Split: graph and furnace side by side in equal halves (web). */
        lv_obj_t *graph_column = create_transparent_container(middle);
        lv_obj_t *visual_column = create_transparent_container(middle);
        if (graph_column == NULL || visual_column == NULL) {
            return false;
        }
        lv_obj_set_width(graph_column, 0);
        lv_obj_set_flex_grow(graph_column, 1);
        lv_obj_set_height(graph_column, lv_pct(100));
        lv_obj_set_flex_flow(graph_column, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_width(visual_column, 0);
        lv_obj_set_flex_grow(visual_column, 1);
        lv_obj_set_height(visual_column, lv_pct(100));
        lv_obj_set_flex_flow(visual_column, LV_FLEX_FLOW_COLUMN);
        if (!make_trajectory(explorer, graph_column, 0) ||
            !create_furnace_visual(explorer, visual_column, false)) {
            return false;
        }
    }
    else if (!create_furnace_visual(explorer, middle, true)) {
        return false;
    }

    lv_obj_set_width(actions, lv_pct(100));
    lv_obj_set_height(actions, OPERATOR_BUTTON_MIN_HEIGHT);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(actions, OPERATOR_SPACE, LV_PART_MAIN);
    const bool paused = explorer->state->run_state == FURNACE_HMI_RUN_STATE_PAUSED;
    const operator_action_t primary_action = paused ? OPERATOR_ACTION_RESUME_PREVIEW
                                                   : OPERATOR_ACTION_PAUSE_PREVIEW;
    const furnace_hmi_ui_string_id_t primary_text = paused
        ? FURNACE_HMI_UI_STRING_UI_LAB_RESUME_PREVIEW
        : FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_PREVIEW;
    /* A faulted run stays until the operator stops it (owner 2026-11-11): no
     * Pause, only Stop. Without the link no command can be sent (web parity). */
    const bool stopped = run_was_stopped(explorer) && !run_fault && !limit_stop;
    const bool run_ended = run_complete || stopped;
    /* After Stop: Start again (the same program) beside Return Home. */
    lv_obj_t *primary = stopped
        ? create_page_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_AGAIN),
                             OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_START_AGAIN, 0)
        : (run_ended || run_fault || explorer->state->awaiting_decision) ? NULL : create_page_button(explorer, actions, ui_string(primary_text),
                                                               OPERATOR_TONE_PRIMARY, primary_action, 0);
    lv_obj_t *stop = create_page_button(explorer, actions,
                                        ui_string(run_ended ? FURNACE_HMI_UI_STRING_UI_LAB_RETURN_HOME
                                                            : FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW),
                                        OPERATOR_TONE_DANGER,
                                        run_ended ? OPERATOR_ACTION_RETURN_HOME : OPERATOR_ACTION_STOP_PREVIEW, 0);
    if ((primary == NULL && ((!run_ended && !run_fault && !explorer->state->awaiting_decision) || stopped)) ||
        stop == NULL) { return false; }
    if (stopped && !program_listed(explorer, explorer->running_program)) {
        lv_obj_add_state(primary, LV_STATE_DISABLED);
    }
    /* Web proportions: Pause 1, Stop 1, view switch 1.8 (Return Home alone takes 2.2). */
    if (primary != NULL) {
        lv_obj_set_flex_grow(primary, 10);
        lv_obj_set_height(primary, OPERATOR_BUTTON_MIN_HEIGHT);
        if (link_lost) { lv_obj_add_state(primary, LV_STATE_DISABLED); }
    }
    lv_obj_set_flex_grow(stop, primary == NULL ? 22 : 10);
    lv_obj_set_height(stop, OPERATOR_BUTTON_MIN_HEIGHT);
    if (link_lost) { lv_obj_add_state(stop, LV_STATE_DISABLED); }

    const furnace_hmi_ui_string_id_t mode_texts[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_FULL_GRAPH,
        FURNACE_HMI_UI_STRING_UI_LAB_SPLIT_VIEW,
        FURNACE_HMI_UI_STRING_UI_LAB_FULL_VISUAL,
    };
    const operator_action_t mode_actions[] = {
        OPERATOR_ACTION_SHOW_GRAPH_VIEW,
        OPERATOR_ACTION_SHOW_SPLIT_VIEW,
        OPERATOR_ACTION_SHOW_VISUAL_VIEW,
    };
    /* One segmented tile: Graph | Split | Furnace. */
    lv_obj_t *views = lv_obj_create(actions);
    if (views == NULL) { return false; }
    operator_theme_info_tile(views);
    lv_obj_set_width(views, 0);
    lv_obj_set_flex_grow(views, 18);
    lv_obj_set_height(views, OPERATOR_BUTTON_MIN_HEIGHT);
    lv_obj_set_style_pad_all(views, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(views, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(views, LV_FLEX_FLOW_ROW);
    remove_scroll(views);
    for (size_t index = 0; index < 3U; ++index) {
        lv_obj_t *button = create_page_button(
            explorer, views, ui_string(mode_texts[index]), OPERATOR_TONE_SEGMENT,
            mode_actions[index], 0);
        if (button == NULL) { return false; }
        operator_theme_segment(button, explorer->running_view_mode == index, index == 0U);
        lv_obj_set_width(button, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(button, 1);
        lv_obj_set_height(button, lv_pct(100));
        lv_obj_set_style_pad_hor(button, 4, LV_PART_MAIN);
    }
    update_run_notices(explorer);
    return true;
}

/* One stage card. Program stages shows it read-only; the program editor makes
 * the whole card the tap target that opens the stage editor. */
static const lv_point_precise_t stage_glyph_rise[] = { { 3, 15 }, { 29, 3 } };
static const lv_point_precise_t stage_glyph_hold[] = { { 3, 9 }, { 29, 9 } };
static const lv_point_precise_t stage_glyph_fall[] = { { 3, 3 }, { 29, 15 } };

/* Small segment sketch in the stage colour (web stageGlyph): a rising ramp, a
 * flat hold or a falling ramp, ending in a dot. */
static bool make_stage_glyph(lv_obj_t *parent, operator_draft_stage_kind_t kind, lv_color_t color)
{
    const lv_point_precise_t *points = kind == OPERATOR_DRAFT_STAGE_HOLD ? stage_glyph_hold
        : kind == OPERATOR_DRAFT_STAGE_COOL ? stage_glyph_fall : stage_glyph_rise;
    lv_obj_t *glyph = create_transparent_container(parent);
    lv_obj_t *line = glyph == NULL ? NULL : lv_line_create(glyph);
    lv_obj_t *dot = glyph == NULL ? NULL : lv_obj_create(glyph);
    if (glyph == NULL || line == NULL || dot == NULL) {
        return false;
    }
    lv_obj_set_size(glyph, 36, 18);
    lv_obj_remove_flag(glyph, LV_OBJ_FLAG_CLICKABLE);
    lv_line_set_points(line, points, 2U);
    lv_obj_set_pos(line, 0, 0);
    lv_obj_set_style_line_color(line, color, LV_PART_MAIN);
    lv_obj_set_style_line_width(line, 3, LV_PART_MAIN);
    lv_obj_set_style_line_rounded(line, true, LV_PART_MAIN);
    lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(dot, 6, 6);
    lv_obj_set_pos(dot, 28, (int32_t)points[1].y - 3);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(dot, color, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(dot, 0, LV_PART_MAIN);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    remove_scroll(dot);
    return true;
}

/* One stage card (web stageCard): tinted ordinal, upper-case kind and glyph,
 * the target temperature large, then duration and rate. The edge takes the
 * stage kind's colour. Program stages shows it read-only; the program editor
 * makes the whole card the tap target that opens the stage editor. */
static bool make_stage_card(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list,
                            size_t index, bool editable)
{
    const operator_stage_fixture_t fixture = program_stage(explorer, index);
    const operator_draft_stage_kind_t kind = fixture_stage_kind(&fixture);
    const lv_color_t kind_color = stage_kind_color(kind);
    const operator_tone_t tone = kind == OPERATOR_DRAFT_STAGE_HOLD ? OPERATOR_TONE_CARD_HOLD
        : kind == OPERATOR_DRAFT_STAGE_COOL ? OPERATOR_TONE_CARD_COOL : OPERATOR_TONE_CARD_HEAT;
    char number[8];
    char kind_text[16];
    char temperature_text[24];
    char duration[24];
    char rate[24];
    char detail[64];
    (void)snprintf(number, sizeof(number), "%u", (unsigned int)index + 1U);
    copy_text_bounded(kind_text, sizeof(kind_text),
                      ui_string(kind == OPERATOR_DRAFT_STAGE_HOLD ? FURNACE_HMI_UI_STRING_UI_LAB_STAGE_CARD_HOLDING
                                                                : FURNACE_HMI_UI_STRING_UI_LAB_STAGE_CARD_HEATING));
    (void)snprintf(temperature_text, sizeof(temperature_text),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_C), (long)fixture.target_c);
    if (fixture.duration_minutes < 0) { /* WI-A06: not yet planned by the controller */
        copy_text_bounded(duration, sizeof(duration), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_PENDING));
    }
    else {
        (void)snprintf(duration, sizeof(duration), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES),
                       (long)fixture.duration_minutes);
    }
    const long rate_tenths = labs((long)fixture.delta_c_per_minute);
    if (kind != OPERATOR_DRAFT_STAGE_HOLD && rate_tenths != 0L) {
        if (rate_tenths % 10L == 0L) {
            (void)snprintf(rate, sizeof(rate), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RATE_FORMAT_WHOLE),
                           rate_tenths / 10L);
        } else {
            (void)snprintf(rate, sizeof(rate), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RATE_FORMAT_TENTHS),
                           rate_tenths / 10L, rate_tenths % 10L);
        }
        (void)snprintf(detail, sizeof(detail),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_CARD_DETAIL_FORMAT), duration, rate);
    } else {
        copy_text_bounded(detail, sizeof(detail), duration);
    }

    lv_obj_t *card = NULL;
    if (editable) {
        card = create_page_button(explorer, list, "", tone, OPERATOR_ACTION_STAGE_EDITOR, (int)index);
    } else {
        card = lv_obj_create(list);
        if (card != NULL) {
            operator_theme_info_tile(card);
            operator_theme_edge(card, tone, OPERATOR_EDGE_BOTTOM);
            remove_scroll(card);
        }
    }
    if (card == NULL) {
        return false;
    }
    lv_obj_set_style_min_height(card, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_top(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(card, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(card, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t *top = create_transparent_container(card);
    /* Values sit in their own container so a pressed card's recolouring of its
     * direct labels leaves the muted detail line alone. */
    lv_obj_t *values = create_transparent_container(card);
    lv_obj_t *badge = top == NULL ? NULL : create_transparent_container(top);
    if (top == NULL || values == NULL || badge == NULL) {
        return false;
    }
    lv_obj_remove_flag(top, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(values, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(top, lv_pct(100), 24);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(top, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_size(badge, 24, 24);
    lv_obj_set_style_radius(badge, 0, LV_PART_MAIN);
    operator_theme_background(badge, stage_kind_tint(kind), LV_PART_MAIN);
    lv_obj_t *ordinal = create_label(badge, number, &furnace_hmi_font_semibold_13, kind_color);
    lv_obj_t *kind_label = create_label(top, kind_text, &furnace_hmi_font_semibold_12, kind_color);
    /* Header, temperature and detail line spread over the card (web
     * space-between), with the temperature just under the header. */
    lv_obj_set_width(values, lv_pct(100));
    lv_obj_set_height(values, 0);
    lv_obj_set_flex_grow(values, 1);
    lv_obj_set_flex_flow(values, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(values, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(values, 2, LV_PART_MAIN);
    lv_obj_t *temperature = create_label(values, temperature_text, &furnace_hmi_font_semibold_26,
                                         OPERATOR_TEXT);
    lv_obj_t *detail_label = create_label(values, detail, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    if (ordinal == NULL || kind_label == NULL || temperature == NULL || detail_label == NULL ||
        !make_stage_glyph(top, kind, kind_color)) {
        return false;
    }
    lv_obj_center(ordinal);
    lv_obj_set_width(kind_label, 0);
    lv_obj_set_flex_grow(kind_label, 1);
    lv_obj_set_style_text_letter_space(kind_label, 1, LV_PART_MAIN);
    lv_label_set_long_mode(kind_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(detail_label, lv_pct(100));
    lv_label_set_long_mode(detail_label, LV_LABEL_LONG_DOT);
    return true;
}

static bool build_program_stages(furnace_hmi_operator_screens_t *explorer)
{
    const size_t stage_count = stage_session_count(explorer);
    const size_t per_page = 9U;
    const size_t page_count = (stage_count + per_page - 1U) / per_page;
    if (page_count == 0U) {
        explorer->program_stage_page = 0U;
    } else if (explorer->program_stage_page >= page_count) {
        explorer->program_stage_page = (uint8_t)(page_count - 1U);
    }
    const size_t start = (size_t)explorer->program_stage_page * per_page;
    const size_t end = start + per_page < stage_count ? start + per_page : stage_count;
    /* Toolbar: Back, Edit program and the pager (web program-toolbar). */
    lv_obj_t *toolbar = create_transparent_container(explorer->content);
    lv_obj_t *list = create_transparent_container(explorer->content);
    if (toolbar == NULL || list == NULL) { return false; }
    lv_obj_set_size(toolbar, lv_pct(100), 48);
    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(toolbar, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *back = create_page_button(explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK),
                                        OPERATOR_TONE_NAV, OPERATOR_ACTION_BACK_PROGRAM_DETAIL, 0);
    lv_obj_t *edit_program = create_page_button(explorer, toolbar,
                                                ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM),
                                                OPERATOR_TONE_EDIT, OPERATOR_ACTION_PROGRAM_EDITOR,
                                                (int)explorer->selected_program);
    if (edit_program != NULL && selected_program_entry(explorer)->inexact) {
        lv_obj_add_state(edit_program, LV_STATE_DISABLED);
    }
    lv_obj_t *spacer = create_transparent_container(toolbar);
    lv_obj_t *pager = create_pager(explorer, toolbar, explorer->program_stage_page, page_count,
                                   OPERATOR_ACTION_PREVIOUS_STAGE_PAGE, OPERATOR_ACTION_NEXT_STAGE_PAGE,
                                   OPERATOR_EDGE_BOTTOM);
    if (back == NULL || edit_program == NULL || spacer == NULL || pager == NULL) { return false; }
    lv_obj_set_width(back, 95);
    lv_obj_set_width(edit_program, 157);
    lv_obj_set_size(spacer, 0, 1);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_set_width(list, lv_pct(100));
    lv_obj_set_height(list, 1);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(list, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_row(list, OPERATOR_SPACE, LV_PART_MAIN);
    for (size_t index = start; index < end; ++index) {
        if (!make_stage_card(explorer, list, index, false)) { return false; }
    }
    size_grid_cards(list, 3U);
    return true;
}
static bool build_program_detail(furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_operator_program_t *program = selected_program_entry(explorer);
    prepare_program_preview(explorer, program);
    /* Title row (Back, name, favourite), a four-slot action row, then the
     * graph over three quarters and the facts in the fourth. */
    lv_obj_t *toolbar = make_program_title_row(explorer, OPERATOR_ACTION_BACK_PROGRAMS);
    lv_obj_t *actions = create_transparent_container(explorer->content);
    lv_obj_t *columns = create_transparent_container(explorer->content);
    if (toolbar == NULL || actions == NULL || columns == NULL) {
        return false;
    }
    const bool favourite = program_is_favourite(explorer, explorer->selected_program);
    lv_obj_t *star = create_page_button(explorer, toolbar, "", OPERATOR_TONE_TILE,
                                        OPERATOR_ACTION_TOGGLE_FAVOURITE, explorer->selected_program);
    if (star == NULL ||
        !add_button_icon(star, favourite ? FURNACE_HMI_ICON_STAR_FILLED : FURNACE_HMI_ICON_STAR,
                         OPERATOR_ICON_ONLY, OPERATOR_ICON_ONLY_SIZE)) {
        return false;
    }
    lv_obj_set_size(star, 48, 48);

    lv_obj_set_size(actions, lv_pct(100), 48);
    lv_obj_set_grid_dsc_array(actions, program_quarter_columns, program_single_row);
    lv_obj_set_style_pad_column(actions, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_row(actions, 0, LV_PART_MAIN);
    const struct {
        furnace_hmi_ui_string_id_t text;
        operator_tone_t tone;
        operator_action_t action;
        int value;
    } entries[] = {
        { FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM, OPERATOR_TONE_PRIMARY,
          OPERATOR_ACTION_CONFIRM_START, (int)explorer->selected_program },
        { FURNACE_HMI_UI_STRING_UI_LAB_VIEW_STAGES, OPERATOR_TONE_NAV, OPERATOR_ACTION_PROGRAM_STAGES, 0 },
        { FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM, OPERATOR_TONE_EDIT,
          OPERATOR_ACTION_PROGRAM_EDITOR, (int)explorer->selected_program },
        { FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT, OPERATOR_TONE_DANGER,
          OPERATOR_ACTION_SHOW_DELETE, (int)explorer->selected_program },
    };
    for (size_t index = 0U; index < sizeof(entries) / sizeof(entries[0]); ++index) {
        lv_obj_t *button = create_page_button(explorer, actions, ui_string(entries[index].text),
                                              entries[index].tone, entries[index].action,
                                              entries[index].value);
        if (button == NULL) {
            return false;
        }
        lv_obj_set_grid_cell(button, LV_GRID_ALIGN_STRETCH, (int32_t)index, 1,
                             LV_GRID_ALIGN_STRETCH, 0, 1);
        /* The editors would round what they cannot show: such a program is not edited here. */
        if (entries[index].action == OPERATOR_ACTION_PROGRAM_EDITOR &&
            (program->inexact || !editing_offered(explorer))) {
            lv_obj_add_state(button, LV_STATE_DISABLED);
        }
    }

    lv_obj_set_width(columns, lv_pct(100));
    lv_obj_set_height(columns, 1);
    lv_obj_set_flex_grow(columns, 1);
    lv_obj_set_grid_dsc_array(columns, program_quarter_columns, program_single_row);
    lv_obj_set_style_pad_column(columns, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_row(columns, 0, LV_PART_MAIN);
    lv_obj_t *graph = make_program_graph_panel(columns);
    lv_obj_t *facts = make_program_facts(columns, program);
    if (graph == NULL || facts == NULL) {
        return false;
    }
    lv_obj_set_grid_cell(graph, LV_GRID_ALIGN_STRETCH, 0, 3, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(facts, LV_GRID_ALIGN_STRETCH, 3, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    if (current_answer(explorer) == NULL) {
        /* WI-A06 slice 3: no curve until the controller's plan of it; where the check stands. */
        char note[112];
        (void)program_check_note(explorer, false, note, sizeof(note));
        lv_obj_t *waiting = create_label(graph, note, &furnace_hmi_font_regular_15, OPERATOR_MUTED);
        if (waiting == NULL) {
            return false;
        }
        lv_obj_center(waiting);
        return true;
    }
    return fill_program_graph(explorer, graph);
}

/* One stage field (web .edit-field): label on the left, a stepper tile on the
 * right (minus, value well, plus). A locked field is greyed but still shown. */
static bool make_stage_field(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    furnace_hmi_ui_string_id_t label_text,
    const char *value_text,
    bool locked,
    operator_tone_t edge_tone,
    operator_action_t decrement,
    operator_action_t increment,
    uint8_t keyboard_target
)
{
    lv_obj_t *row = create_transparent_container(parent);
    if (row == NULL) {
        return false;
    }
    lv_obj_set_size(row, lv_pct(100), 52);
    lv_obj_set_style_pad_left(row, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *label = create_label(row, ui_string(label_text), &furnace_hmi_font_regular_15,
                                   locked ? OPERATOR_THEME_DIM : OPERATOR_MUTED);
    lv_obj_t *stepper = lv_obj_create(row);
    if (label == NULL || stepper == NULL) {
        return false;
    }
    const operator_tone_t tone = locked ? OPERATOR_TONE_NEUTRAL : edge_tone;
    operator_theme_info_tile(stepper);
    operator_theme_edge(stepper, tone, OPERATOR_EDGE_TOP);
    remove_scroll(stepper);
    lv_obj_set_size(stepper, 194, 52);
    lv_obj_set_style_pad_all(stepper, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(stepper, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(stepper, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(stepper, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    if (locked) {
        lv_obj_set_style_opa(stepper, (lv_opa_t)115, LV_PART_MAIN);
    }
    lv_obj_t *minus = create_page_button(explorer, stepper, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECREASE),
                                         OPERATOR_TONE_FLAT, decrement, 0);
    lv_obj_t *value = create_page_button(explorer, stepper, value_text, OPERATOR_TONE_WELL,
                                         OPERATOR_ACTION_STAGE_EDIT_VALUE, keyboard_target);
    lv_obj_t *plus = create_page_button(explorer, stepper, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_INCREASE),
                                        OPERATOR_TONE_FLAT, increment, 0);
    if (minus == NULL || value == NULL || plus == NULL) {
        return false;
    }
    lv_obj_set_size(minus, 48, 50);
    lv_obj_set_size(plus, 48, 50);
    lv_obj_set_size(value, 96, 48);
    lv_obj_set_style_min_height(value, 48, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(value, 4, LV_PART_MAIN);
    lv_obj_set_style_border_side(value, (lv_border_side_t)(LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_RIGHT),
                                 LV_PART_MAIN);
    operator_theme_border(value, FURNACE_HMI_COLOR_HAIRLINE_STRONG, LV_PART_MAIN);
    operator_theme_edge(value, tone == OPERATOR_TONE_TILE ? OPERATOR_TONE_WELL : tone, OPERATOR_EDGE_BOTTOM);
    lv_obj_t *value_label = lv_obj_get_child(value, 0);
    if (value_label != NULL && lv_obj_check_type(value_label, &lv_label_class)) {
        lv_obj_set_style_text_font(value_label, &furnace_hmi_font_regular_19, LV_PART_MAIN);
    }
    if (locked) {
        lv_obj_add_state(minus, LV_STATE_DISABLED);
        lv_obj_add_state(value, LV_STATE_DISABLED);
        lv_obj_add_state(plus, LV_STATE_DISABLED);
    }
    return true;
}

/* A 48 px icon-only tile for the dialog's top row. */
static lv_obj_t *make_stage_icon_button(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    operator_tone_t tone,
    furnace_hmi_icon_t icon,
    operator_action_t action,
    bool enabled
)
{
    lv_obj_t *button = create_page_button(explorer, parent, "", tone, action, 0);
    if (button == NULL || !add_button_icon(button, icon, OPERATOR_ICON_ONLY, OPERATOR_ICON_ONLY_SIZE)) {
        return NULL;
    }
    lv_obj_set_size(button, 48, 48);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    if (!enabled) {
        lv_obj_add_state(button, LV_STATE_DISABLED);
    }
    return button;
}

/* The stage editor (web renderStageEditor): a fixed-height dialog over the page
 * it was opened from. Delete / pager with the stage position / add, the
 * Heating-Hold pair, three stepper fields (a Hold locks Target and shows Rate
 * "None"), the first validation problem, then Discard changes / Save all
 * changes. */
static bool build_stage_dialog(furnace_hmi_operator_screens_t *explorer)
{
    const size_t count = explorer->staged_stage_count;
    const size_t index = explorer->selected_stage;
    const bool hold = explorer->draft_stage_kind == OPERATOR_DRAFT_STAGE_HOLD;
    lv_obj_t *overlay = lv_obj_create(explorer->root);
    if (overlay == NULL) {
        return false;
    }
    explorer->stage_dialog = overlay;
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_pos(overlay, -lv_obj_get_style_pad_left(explorer->root, LV_PART_MAIN),
                   -lv_obj_get_style_pad_top(explorer->root, LV_PART_MAIN));
    lv_obj_set_size(overlay, lv_obj_get_width(explorer->root), lv_obj_get_height(explorer->root));
    operator_theme_background(overlay, FURNACE_HMI_COLOR_OVERLAY, LV_PART_MAIN);
    lv_obj_set_style_border_width(overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(overlay, 0, LV_PART_MAIN);
    remove_scroll(overlay);

    lv_obj_t *card = lv_obj_create(overlay);
    if (card == NULL) {
        return false;
    }
    operator_theme_dialog(card, false);
    remove_scroll(card);
    const int32_t root_height = lv_obj_get_height(explorer->root);
    lv_obj_set_size(card, 440, root_height - 24 < 404 ? root_height - 24 : 404);
    lv_obj_center(card);
    lv_obj_set_style_pad_top(card, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(card, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(card, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);

    /* Delete, pager with the tappable position, add. */
    lv_obj_t *top = create_transparent_container(card);
    if (top == NULL) {
        return false;
    }
    lv_obj_set_size(top, lv_pct(100), 48);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *remove = make_stage_icon_button(explorer, top, OPERATOR_TONE_DANGER, FURNACE_HMI_ICON_TRASH,
                                              OPERATOR_ACTION_SHOW_DELETE_STAGE, count >= 2U);
    lv_obj_t *pager = lv_obj_create(top);
    if (remove == NULL || pager == NULL) {
        return false;
    }
    operator_theme_info_tile(pager);
    operator_theme_edge(pager, OPERATOR_TONE_NAV, OPERATOR_EDGE_BOTTOM);
    remove_scroll(pager);
    lv_obj_set_size(pager, LV_SIZE_CONTENT, 48);
    lv_obj_set_style_pad_all(pager, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(pager, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(pager, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pager, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *previous = create_page_button(explorer, pager, LV_SYMBOL_LEFT, OPERATOR_TONE_FLAT,
                                            OPERATOR_ACTION_PREVIOUS_STAGE, 0);
    lv_obj_t *heading = create_transparent_container(pager);
    lv_obj_t *next = create_page_button(explorer, pager, LV_SYMBOL_RIGHT, OPERATOR_TONE_FLAT,
                                        OPERATOR_ACTION_NEXT_STAGE, 0);
    if (previous == NULL || heading == NULL || next == NULL) {
        return false;
    }
    lv_obj_set_size(previous, 48, 46);
    lv_obj_set_size(next, 48, 46);
    if (index == 0U) {
        lv_obj_add_state(previous, LV_STATE_DISABLED);
    }
    if (index + 1U >= count) {
        lv_obj_add_state(next, LV_STATE_DISABLED);
    }
    lv_obj_remove_flag(heading, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(heading, LV_SIZE_CONTENT, 46);
    lv_obj_set_style_pad_hor(heading, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_column(heading, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(heading, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(heading, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    char position[8];
    char of[16];
    (void)snprintf(position, sizeof(position), "%u", (unsigned int)index + 1U);
    (void)snprintf(of, sizeof(of), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_OF_FORMAT),
                   (unsigned int)count);
    if (count >= 2U) {
        /* Tapping the position moves the stage (web stage-position). */
        lv_obj_t *move = create_page_button(explorer, heading, position, OPERATOR_TONE_WELL,
                                            OPERATOR_ACTION_EDIT_STAGE_POSITION, 0);
        if (move == NULL) {
            return false;
        }
        lv_obj_set_size(move, 52, 38);
        lv_obj_set_style_min_height(move, 38, LV_PART_MAIN);
        lv_obj_set_style_pad_all(move, 0, LV_PART_MAIN);
        lv_obj_t *move_label = lv_obj_get_child(move, 0);
        if (move_label != NULL) {
            lv_obj_set_style_text_font(move_label, &furnace_hmi_font_semibold_19, LV_PART_MAIN);
        }
    }
    else if (create_label(heading, position, &furnace_hmi_font_semibold_19, OPERATOR_TEXT) == NULL) {
        return false;
    }
    if (create_label(heading, of, &furnace_hmi_font_semibold_15, OPERATOR_TEXT) == NULL ||
        make_stage_icon_button(explorer, top, OPERATOR_TONE_PRIMARY, FURNACE_HMI_ICON_PLUS,
                               OPERATOR_ACTION_ADD_STAGE_AFTER,
                               count < OPERATOR_STAGES_MAX(explorer)) == NULL) {
        return false;
    }

    /* Heating | Hold. */
    lv_obj_t *types = create_transparent_container(card);
    if (types == NULL) {
        return false;
    }
    lv_obj_set_size(types, lv_pct(100), 48);
    lv_obj_set_flex_flow(types, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(types, OPERATOR_SPACE, LV_PART_MAIN);
    const struct {
        furnace_hmi_ui_string_id_t text;
        operator_draft_stage_kind_t kind;
        operator_action_t action;
    } kinds[] = {
        { FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HEATING, OPERATOR_DRAFT_STAGE_HEATING, OPERATOR_ACTION_SET_DRAFT_HEATING },
        { FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HOLD, OPERATOR_DRAFT_STAGE_HOLD, OPERATOR_ACTION_SET_DRAFT_HOLD },
    };
    for (size_t kind = 0U; kind < sizeof(kinds) / sizeof(kinds[0]); ++kind) {
        const bool selected = explorer->draft_stage_kind == (uint8_t)kinds[kind].kind;
        lv_obj_t *button = create_page_button(
            explorer, types, ui_string(kinds[kind].text),
            selected ? stage_kind_tone(kinds[kind].kind) : OPERATOR_TONE_NEUTRAL, kinds[kind].action, 0);
        if (button == NULL) {
            return false;
        }
        lv_obj_set_flex_grow(button, 1);
    }

    /* Target, Rate and Duration keep the same rows for both kinds. */
    lv_obj_t *fields = create_transparent_container(card);
    if (fields == NULL) {
        return false;
    }
    lv_obj_set_width(fields, lv_pct(100));
    lv_obj_set_height(fields, 0);
    lv_obj_set_flex_grow(fields, 1);
    lv_obj_set_flex_flow(fields, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(fields, 6, LV_PART_MAIN);
    const operator_tone_t field_tone = hold ? OPERATOR_TONE_FIELD_HOLD : OPERATOR_TONE_TILE;
    char target[16];
    char rate[16];
    char duration[16];
    (void)snprintf(target, sizeof(target), "%ld", (long)explorer->draft_target_c);
    const long rate_tenths = labs((long)explorer->draft_rate_tenths_c_per_minute);
    if (hold) {
        copy_text_bounded(rate, sizeof(rate), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_RATE_NONE));
    }
    else if (rate_tenths % 10L == 0L) {
        (void)snprintf(rate, sizeof(rate), "%ld", rate_tenths / 10L);
    }
    else {
        (void)snprintf(rate, sizeof(rate), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECIMAL_FORMAT),
                       rate_tenths / 10L, rate_tenths % 10L);
    }
    if (explorer->draft_duration_minutes < 0) {
        copy_text_bounded(duration, sizeof(duration), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_PENDING));
    }
    else {
        (void)snprintf(duration, sizeof(duration), "%ld", (long)explorer->draft_duration_minutes);
    }
    if (!make_stage_field(explorer, fields, FURNACE_HMI_UI_STRING_UI_LAB_STAGE_FIELD_TARGET, target, hold,
                          field_tone, OPERATOR_ACTION_DECREMENT_TARGET, OPERATOR_ACTION_INCREMENT_TARGET,
                          OPERATOR_KEYBOARD_TARGET_DRAFT_TARGET) ||
        !make_stage_field(explorer, fields, FURNACE_HMI_UI_STRING_UI_LAB_STAGE_FIELD_RATE, rate, hold,
                          field_tone, OPERATOR_ACTION_DECREMENT_RATE, OPERATOR_ACTION_INCREMENT_RATE,
                          OPERATOR_KEYBOARD_TARGET_DRAFT_RATE) ||
        !make_stage_field(explorer, fields, FURNACE_HMI_UI_STRING_UI_LAB_STAGE_FIELD_DURATION, duration, false,
                          field_tone, OPERATOR_ACTION_DECREMENT_DURATION, OPERATOR_ACTION_INCREMENT_DURATION,
                          OPERATOR_KEYBOARD_TARGET_DRAFT_DURATION)) {
        return false;
    }

    char error[112];
    const bool invalid = stage_session_error(explorer, error, sizeof(error));
    lv_obj_t *note = create_label(card, error, &furnace_hmi_font_regular_13,
                                  invalid ? OPERATOR_PROGRAM_DELETE_TEXT : OPERATOR_MUTED);
    lv_obj_t *actions = create_transparent_container(card);
    if (note == NULL || actions == NULL) {
        return false;
    }
    lv_obj_set_size(note, lv_pct(100), 16);
    lv_label_set_long_mode(note, LV_LABEL_LONG_DOT);
    mark_edge_row(actions, OPERATOR_EDGE_TOP);
    lv_obj_set_size(actions, lv_pct(100), 48);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(actions, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *discard = create_page_button(explorer, actions,
                                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES),
                                           OPERATOR_TONE_DANGER, OPERATOR_ACTION_SHOW_DISCARD, 0);
    lv_obj_t *save = create_page_button(explorer, actions,
                                        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_DRAFT),
                                        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_CONFIRM_SAVE_ALL, 0);
    if (discard == NULL || save == NULL) {
        return false;
    }
    lv_obj_set_flex_grow(discard, 1);
    lv_obj_set_flex_grow(save, 1);
    if (invalid) {
        lv_obj_add_state(save, LV_STATE_DISABLED);
    }
    return true;
}

enum {
    OPERATOR_DEVICE_TAB_OVERVIEW = 0,
    OPERATOR_DEVICE_TAB_COMPONENTS,
    OPERATOR_DEVICE_TAB_NOTIFICATIONS,
    OPERATOR_DEVICE_TAB_HISTORY,
    OPERATOR_DEVICE_TAB_INFO,
    /* M21-7c: the controller's health (last, so the lab's tab numbers stay). */
    OPERATOR_DEVICE_TAB_HEALTH,
    OPERATOR_DEVICE_TAB_COUNT,
};

enum {
    OPERATOR_DEVICE_FILTER_ALL = 0,
    OPERATOR_DEVICE_FILTER_ATTENTION,
    OPERATOR_DEVICE_FILTER_SERVICE,
    OPERATOR_DEVICE_FILTER_ERRORS,
};

#define OPERATOR_DEVICE_PAGE_SIZE 5U
#define OPERATOR_DEVICE_CARD_PAGE_SIZE 6U
#define OPERATOR_DEVICE_FAULT_NOTICE 0xFFFF

typedef struct {
    bool fault;
    uint8_t component;
    uint8_t task;
} operator_device_notice_ref_t;

/* ---- Card grids (web `.card-grid` / `.card`) ------------------------------
 * Rectangular tiles in a grid that fills the height left above the footer.
 * Action cards are tappable on their whole surface and carry a left edge in
 * their tone (status colour on Device); information cards have no edge. */
#define OPERATOR_CARD_GAP 8

static const int32_t operator_grid_one[] = { LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
static const int32_t operator_grid_two[] = { LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
static const int32_t operator_grid_three[] = {
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
};

static const int32_t operator_grid_four[] = {
    LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
};

static const int32_t *operator_grid_tracks(uint8_t count)
{
    return count <= 1U ? operator_grid_one : count == 2U ? operator_grid_two
         : count == 3U ? operator_grid_three : operator_grid_four;
}

typedef struct {
    const char *label;
    const char *value;
    const char *caption;            /**< NULL: no caption line. */
    const char *tag;                /**< NULL: no tag right of the label. */
    lv_color_t tag_color;
    furnace_hmi_icon_t icon;        /**< Label icon when has_icon. */
    furnace_hmi_icon_t tag_icon;    /**< Tag icon when has_tag_icon. */
    bool has_icon;
    bool has_tag_icon;
    operator_tone_t edge;             /**< OPERATOR_TONE_FLAT: information card. */
    operator_action_t action;
    int action_value;
    uint8_t column;
    uint8_t row;
    uint8_t column_span;            /**< 0 means 1. */
    uint8_t row_span;               /**< 0 means 1. */
    const lv_font_t *value_font;    /**< NULL: Regular 24. */
    const lv_font_t *caption_font;  /**< NULL: Regular 11, muted. */
    bool centred;                   /**< Value and caption centred under the label. */
} operator_card_t;

static lv_obj_t *create_card_grid(lv_obj_t *parent, uint8_t columns, uint8_t rows)
{
    lv_obj_t *grid = create_transparent_container(parent);
    if (grid == NULL) {
        return NULL;
    }
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, 0);
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_layout(grid, LV_LAYOUT_GRID);
    lv_obj_set_grid_dsc_array(grid, operator_grid_tracks(columns), operator_grid_tracks(rows));
    lv_obj_set_style_pad_column(grid, OPERATOR_CARD_GAP, LV_PART_MAIN);
    lv_obj_set_style_pad_row(grid, OPERATOR_CARD_GAP, LV_PART_MAIN);
    remove_scroll(grid);
    return grid;
}

static lv_obj_t *create_card_icon(lv_obj_t *parent, furnace_hmi_icon_t icon, lv_color_t color)
{
    lv_obj_t *image = lv_image_create(parent);
    if (image == NULL) {
        return NULL;
    }
    lv_image_set_src(image, furnace_hmi_icon_image(icon, 16));
    lv_obj_set_style_image_recolor(image, color, LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, LV_PART_MAIN);
    return image;
}

/* An empty tile in a grid cell; the caller fills it. */
static lv_obj_t *create_card_tile(
    lv_obj_t *grid,
    uint8_t column,
    uint8_t row,
    uint8_t column_span,
    uint8_t row_span
)
{
    lv_obj_t *card = lv_obj_create(grid);
    if (card == NULL) {
        return NULL;
    }
    operator_theme_info_tile(card);
    lv_obj_set_grid_cell(card, LV_GRID_ALIGN_STRETCH, column, column_span == 0U ? 1 : column_span,
                         LV_GRID_ALIGN_STRETCH, row, row_span == 0U ? 1 : row_span);
    lv_obj_set_style_pad_hor(card, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    remove_scroll(card);
    return card;
}

/* Make a whole tile one touch target with the given edge tone. */
static bool make_card_interactive(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *card,
    operator_tone_t edge,
    operator_action_t action,
    int value
)
{
    if (explorer->page_action_count >=
        sizeof(explorer->page_actions) / sizeof(explorer->page_actions[0])) {
        return false;
    }
    const lv_style_selector_t pressed =
        (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_PRESSED;
    if (edge != OPERATOR_TONE_FLAT) {
        operator_theme_edge(card, edge, OPERATOR_EDGE_LEFT);
    }
    lv_obj_set_style_bg_color(card, operator_color(FURNACE_HMI_COLOR_TILE_HI_HOVER), pressed);
    lv_obj_set_style_bg_grad_color(card, operator_color(FURNACE_HMI_COLOR_TILE_LO_HOVER), pressed);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_USER_1);
    furnace_hmi_operator_action_slot_t *slot = &explorer->page_actions[explorer->page_action_count++];
    slot->explorer = explorer;
    slot->action = (int)action;
    slot->value = value;
    lv_obj_add_event_cb(card, action_callback, LV_EVENT_CLICKED, slot);
    return true;
}

/* Label row of a card: optional icon, the label, and an optional tag on the right. */
static lv_obj_t *create_card_head(lv_obj_t *card, const operator_card_t *spec)
{
    lv_obj_t *head = create_transparent_container(card);
    if (head == NULL) {
        return NULL;
    }
    /* A tap on the label row is the card's (LVGL makes a plain container clickable). */
    lv_obj_remove_flag(head, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_width(head, lv_pct(100));
    lv_obj_set_height(head, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, 6, LV_PART_MAIN);
    if (spec->has_icon && create_card_icon(head, spec->icon, OPERATOR_MUTED) == NULL) {
        return NULL;
    }
    lv_obj_t *label = create_label(head, spec->label, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    if (label == NULL) {
        return NULL;
    }
    lv_obj_set_width(label, 0);
    lv_obj_set_flex_grow(label, 1);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    if (spec->tag != NULL) {
        if (spec->has_tag_icon && create_card_icon(head, spec->tag_icon, spec->tag_color) == NULL) {
            return NULL;
        }
        if (create_label(head, spec->tag, &furnace_hmi_font_regular_13, spec->tag_color) == NULL) {
            return NULL;
        }
    }
    return head;
}

static lv_obj_t *create_card_spacer(lv_obj_t *card)
{
    lv_obj_t *spacer = create_transparent_container(card);
    if (spacer != NULL) {
        lv_obj_remove_flag(spacer, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_width(spacer, lv_pct(100));
        lv_obj_set_height(spacer, 0);
        lv_obj_set_flex_grow(spacer, 1);
    }
    return spacer;
}

static lv_obj_t *create_card(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *grid,
    const operator_card_t *spec
)
{
    lv_obj_t *card = create_card_tile(grid, spec->column, spec->row,
                                      spec->column_span, spec->row_span);
    if (card == NULL || create_card_head(card, spec) == NULL ||
        (spec->centred && create_card_spacer(card) == NULL)) {
        return NULL;
    }
    lv_obj_t *value = create_label(
        card, spec->value,
        spec->value_font != NULL ? spec->value_font : &furnace_hmi_font_regular_24, OPERATOR_TEXT);
    if (value == NULL) {
        return NULL;
    }
    if (spec->value_font == NULL) {
        /* Large values stay on one line and end in an ellipsis. */
        lv_obj_set_size(value, lv_pct(100),
                        lv_font_get_line_height(&furnace_hmi_font_regular_24));
        lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
    }
    else {
        /* Names (tasks, records, actions) may take a second line. */
        lv_obj_set_width(value, lv_pct(100));
        lv_label_set_long_mode(value, LV_LABEL_LONG_WRAP);
    }
    if (spec->caption != NULL) {
        lv_obj_t *caption = create_label(
            card, spec->caption,
            spec->caption_font != NULL ? spec->caption_font : &furnace_hmi_font_regular_13,
            spec->caption_font != NULL ? OPERATOR_TEXT : OPERATOR_MUTED);
        if (caption == NULL) {
            return NULL;
        }
        lv_obj_set_width(caption, lv_pct(100));
        lv_label_set_long_mode(caption, LV_LABEL_LONG_WRAP);
    }
    if (spec->centred) {
        lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        if (create_card_spacer(card) == NULL) {
            return NULL;
        }
    }
    if (spec->edge != OPERATOR_TONE_FLAT &&
        !make_card_interactive(explorer, card, spec->edge, spec->action, spec->action_value)) {
        return NULL;
    }
    return card;
}

/* Left rail entry: 14 px label after an 18 px icon, left-aligned, 50 px high,
 * edge on the right (web `.rail button`). */
static void style_rail_button(lv_obj_t *button, furnace_hmi_icon_t icon)
{
    lv_obj_set_width(button, lv_pct(100));
    lv_obj_set_flex_grow(button, 0);
    lv_obj_set_height(button, 50);
    lv_obj_set_style_pad_left(button, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_right(button, 4, LV_PART_MAIN);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != NULL) {
        lv_obj_set_style_text_font(label, &furnace_hmi_font_regular_14, LV_PART_MAIN);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
        lv_obj_set_width(label, 0);
        lv_obj_set_flex_grow(label, 1);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    }
    (void)add_button_icon(button, icon, OPERATOR_ICON_START, OPERATOR_RAIL_ICON_SIZE);
    /* Reversed row: "end" is the left-hand side. */
    lv_obj_set_flex_align(button, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(button, 8, LV_PART_MAIN);
}

static const furnace_hmi_icon_t device_tab_icons[] = {
    FURNACE_HMI_ICON_GAUGE, FURNACE_HMI_ICON_LIST, FURNACE_HMI_ICON_WRENCH,
    FURNACE_HMI_ICON_HISTORY, FURNACE_HMI_ICON_INFO, FURNACE_HMI_ICON_CHECK_CIRCLE,
};

static const furnace_hmi_ui_string_id_t device_tab_ids[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_OVERVIEW,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG,
    FURNACE_HMI_UI_STRING_UI_LAB_MAINTENANCE,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SERVICE_HISTORY,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_INFO,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HEALTH,
};

static const furnace_hmi_ui_string_id_t device_history_title_ids[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_INSPECTION_TITLE,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_ACK_TITLE,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_REPLACEMENT_TITLE,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_FAN_TITLE,
};

static const furnace_hmi_ui_string_id_t device_history_detail_ids[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_INSPECTION_DETAIL,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_ACK_DETAIL,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_REPLACEMENT_DETAIL,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_FAN_DETAIL,
};

static const furnace_hmi_ui_string_id_t device_history_text_ids[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_INSPECTION_TEXT,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_ACK_TEXT,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_REPLACEMENT_TEXT,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_FAN_TEXT,
};

#define OPERATOR_FIXED_HISTORY_COUNT (sizeof(device_history_title_ids) / sizeof(device_history_title_ids[0]))

static size_t device_history_count(const furnace_hmi_operator_screens_t *explorer)
{
    return explorer->service_record_count + OPERATOR_FIXED_HISTORY_COUNT;
}

static const char *device_history_title(const furnace_hmi_operator_screens_t *explorer, size_t index)
{
    return index < explorer->service_record_count ? explorer->service_records[index].title
        : ui_string(device_history_title_ids[(index - explorer->service_record_count) % OPERATOR_FIXED_HISTORY_COUNT]);
}

static const char *device_history_detail(const furnace_hmi_operator_screens_t *explorer, size_t index)
{
    return index < explorer->service_record_count ? explorer->service_records[index].detail
        : ui_string(device_history_detail_ids[(index - explorer->service_record_count) % OPERATOR_FIXED_HISTORY_COUNT]);
}

#define OPERATOR_DEVICE_INFO_COUNT 5U
#define OPERATOR_DEVICE_INFO_SUPPORT 4U

static const furnace_hmi_ui_string_id_t device_info_label_ids[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_MODEL,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HMI_FIRMWARE,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CONTROLLER_FIRMWARE,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CATALOGUE,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SUPPORT,
};

static const furnace_hmi_ui_string_id_t device_info_detail_ids[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_MODEL_DETAIL,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HMI_FIRMWARE_DETAIL,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CONTROLLER_FIRMWARE_DETAIL,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CATALOGUE_DETAIL,
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SUPPORT_DETAIL,
};

static const char *device_task_state_text(
    furnace_hmi_operator_device_task_state_t state
)
{
    switch (state) {
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE:
        return ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_DUE_OVERDUE);
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE_SOON:
        return ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_DUE_SOON);
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_CONDITION:
        return ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CONDITION_BASED);
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_UP_TO_DATE:
        return ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_UP_TO_DATE);
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_UNKNOWN:
    default:
        return ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN);
    }
}

/* Status of a Device row or card: decides its edge, tag colour and tag icon. */
typedef enum {
    OPERATOR_STATUS_NEUTRAL = 0,
    OPERATOR_STATUS_DUE,
    OPERATOR_STATUS_FAULT,
    OPERATOR_STATUS_OK,
} operator_status_t;

static operator_status_t device_task_status(furnace_hmi_operator_device_task_state_t state)
{
    switch (state) {
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE:
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE_SOON:
        return OPERATOR_STATUS_DUE;
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_UP_TO_DATE:
        return OPERATOR_STATUS_OK;
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_CONDITION:
    case FURNACE_HMI_OPERATOR_DEVICE_TASK_UNKNOWN:
    default:
        return OPERATOR_STATUS_NEUTRAL;
    }
}

static lv_color_t status_color(operator_status_t status)
{
    switch (status) {
    case OPERATOR_STATUS_DUE:
        return operator_color(FURNACE_HMI_COLOR_STATUS_DUE);
    case OPERATOR_STATUS_FAULT:
        return OPERATOR_FAULT;
    case OPERATOR_STATUS_OK:
        return operator_color(FURNACE_HMI_COLOR_STATUS_OK);
    case OPERATOR_STATUS_NEUTRAL:
    default:
        return OPERATOR_MUTED;
    }
}

/* Edge tone: amber due, red fault, green up to date, neutral otherwise (web `.card-*`). */
static operator_tone_t status_tone(operator_status_t status)
{
    return status == OPERATOR_STATUS_DUE ? OPERATOR_TONE_PRIMARY
        : status == OPERATOR_STATUS_FAULT ? OPERATOR_TONE_DANGER
        : status == OPERATOR_STATUS_OK ? OPERATOR_TONE_OK : OPERATOR_TONE_NEUTRAL;
}




static bool device_add_category_button(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    uint8_t tab
)
{
    lv_obj_t *button = create_page_button(
        explorer, parent, ui_string(device_tab_ids[tab]),
        explorer->device_tab == tab ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET,
        OPERATOR_ACTION_DEVICE_TAB, tab
    );
    if (button == NULL) {
        return false;
    }
    style_rail_button(button, device_tab_icons[tab % (sizeof(device_tab_icons) / sizeof(device_tab_icons[0]))]);
    operator_theme_button(button, explorer->device_tab == tab ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET,
                        OPERATOR_EDGE_RIGHT);
    return true;
}

static bool device_add_toolbar(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    const char *title,
    bool back,
    bool part_info,
    uint8_t filter_count
)
{
    lv_obj_t *toolbar = create_transparent_container(parent);
    if (toolbar == NULL) {
        return false;
    }
    lv_obj_set_width(toolbar, lv_pct(100));
    lv_obj_set_height(toolbar, 48);
    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(toolbar, 6, LV_PART_MAIN);

    if (back) {
        lv_obj_t *back_button = create_page_button(
            explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK),
            OPERATOR_TONE_NAV, OPERATOR_ACTION_DEVICE_BACK, 0);
        if (back_button == NULL) {
            return false;
        }
        lv_obj_set_width(back_button, 95); /* the arrow and "Back", as Run history's */
    }
    lv_obj_t *heading = create_label(toolbar, title, &furnace_hmi_font_semibold_20, OPERATOR_TEXT);
    if (heading == NULL) {
        return false;
    }
    lv_obj_set_width(heading, 0);
    lv_obj_set_flex_grow(heading, 1);
    lv_label_set_long_mode(heading, LV_LABEL_LONG_DOT);

    if (part_info) {
        lv_obj_t *info = create_page_button(
            explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_PART_INFO),
            OPERATOR_TONE_NAV, OPERATOR_ACTION_DEVICE_PART_INFO, 0);
        if (info == NULL) {
            return false;
        }
        lv_obj_set_width(info, 92);
    }

    static const furnace_hmi_ui_string_id_t filter_ids[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_ALL,
        FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_ATTENTION,
        FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SERVICE,
        FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_ERRORS,
    };
    static const uint8_t filter_values[] = { 0U, 1U, 2U, 3U };
    for (uint8_t index = 0U; index < filter_count; ++index) {
        const uint8_t filter_index = filter_count == 3U && index > 0U
            ? (uint8_t)(index + 1U) : index;
        lv_obj_t *filter = create_page_button(
            explorer, toolbar, ui_string(filter_ids[filter_index]),
            explorer->device_filter == filter_values[filter_index] ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET,
            OPERATOR_ACTION_DEVICE_FILTER, filter_values[filter_index]);
        if (filter == NULL) {
            return false;
        }
        lv_obj_set_width(filter, index < 2U ? 82 : 70);
    }
    return true;
}



static bool device_add_empty(lv_obj_t *parent, const char *text)
{
    lv_obj_t *empty = create_panel(parent, false);
    if (empty == NULL) {
        return false;
    }
    lv_obj_set_width(empty, lv_pct(100));
    lv_obj_set_height(empty, 120);
    lv_obj_set_flex_flow(empty, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(empty, 18, LV_PART_MAIN);
    lv_obj_t *label = create_label(empty, text, &furnace_hmi_font_regular_14, OPERATOR_MUTED);
    if (label == NULL) {
        return false;
    }
    lv_obj_set_width(label, lv_pct(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    return true;
}

static bool device_add_footer(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    uint16_t item_count,
    uint16_t page_size
)
{
    const uint16_t page_count = item_count == 0U
        ? 1U : (uint16_t)((item_count + page_size - 1U) / page_size);
    if (explorer->device_page >= page_count) {
        explorer->device_page = (uint8_t)(page_count - 1U);
    }
    /* A list above leaves free space; a card grid has already taken it. */
    lv_obj_t *spacer = create_transparent_container(parent);
    lv_obj_t *footer = create_transparent_container(parent);
    mark_edge_row(footer, OPERATOR_EDGE_TOP);
    if (spacer == NULL || footer == NULL) {
        return false;
    }
    lv_obj_set_width(spacer, lv_pct(100));
    lv_obj_set_height(spacer, 0);
    lv_obj_set_flex_grow(spacer, page_size == OPERATOR_DEVICE_CARD_PAGE_SIZE ? 0 : 1);
    lv_obj_set_width(footer, lv_pct(100));
    lv_obj_set_height(footer, 48);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(footer, 8, LV_PART_MAIN);

    char count[64];
    (void)snprintf(
        count, sizeof(count),
        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_ITEM_COUNT_FORMAT),
        (unsigned)item_count,
        explorer->state != NULL &&
                explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE
            ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LAST_KNOWN_SUFFIX) : "");
    lv_obj_t *count_label = create_label(footer, count, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    if (count_label == NULL) {
        return false;
    }
    lv_obj_set_width(count_label, 0);
    lv_obj_set_flex_grow(count_label, 1);
    lv_obj_set_height(count_label, lv_font_get_line_height(&furnace_hmi_font_regular_13));
    lv_label_set_long_mode(count_label, LV_LABEL_LONG_DOT);

    return create_pager(explorer, footer, explorer->device_page, page_count,
                        OPERATOR_ACTION_DEVICE_PREVIOUS, OPERATOR_ACTION_DEVICE_NEXT,
                        OPERATOR_EDGE_TOP) != NULL;
}


static size_t device_collect_notices(
    const furnace_hmi_operator_screens_t *explorer,
    uint8_t filter,
    operator_device_notice_ref_t *refs,
    size_t capacity
)
{
    size_t count = 0U;
    if (explorer == NULL || refs == NULL || capacity == 0U ||
        explorer->state == NULL ||
        explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE) {
        return 0U;
    }
    if (filter != OPERATOR_DEVICE_FILTER_SERVICE &&
        explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT &&
        explorer->state->run_state == FURNACE_HMI_RUN_STATE_FAULT && count < capacity) {
        refs[count++] = (operator_device_notice_ref_t){ true, 0U, 0U };
    }
    static const furnace_hmi_operator_device_task_state_t order[] = {
        FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE,
        FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE_SOON,
        FURNACE_HMI_OPERATOR_DEVICE_TASK_UNKNOWN,
    };
    for (size_t rank = 0U; rank < sizeof(order) / sizeof(order[0]); ++rank) {
        for (uint8_t component = 0U;
             component < explorer->device_catalogue.component_count && count < capacity;
             ++component) {
            const furnace_hmi_operator_device_component_t *part =
                &explorer->device_catalogue.components[component];
            for (uint8_t task = 0U; task < part->task_count && count < capacity; ++task) {
                if (filter == OPERATOR_DEVICE_FILTER_ERRORS ||
                    part->tasks[task].task_state != order[rank]) {
                    continue;
                }
                refs[count++] = (operator_device_notice_ref_t){ false, component, task };
            }
        }
    }
    return count;
}

/* ---- Device log (web LOG_TYPES, buildDeviceLog, renderDeviceLog) -------------
 * The controller's event log: one month of history, simulated from the
 * delivered program library with a fixed seed (the web demo draws the same
 * history from its own clock), plus this session's events from controller
 * reports. Filter tabs, date headings with their age, and pages that hold as
 * many events as the screen fits. Times are wall-clock minutes since 1970. */

enum {
    OPERATOR_LOG_ALL = 0,
    OPERATOR_LOG_PROGRAMS,
    OPERATOR_LOG_ALARMS,
    OPERATOR_LOG_MAINTENANCE,
    OPERATOR_LOG_SYSTEM,
    OPERATOR_LOG_FILTER_COUNT,
};

#define OPERATOR_LOG_ROW 44
#define OPERATOR_LOG_HEADING 22
#define OPERATOR_LOG_GAP 4

static const furnace_hmi_ui_string_id_t log_filter_ids[OPERATOR_LOG_FILTER_COUNT] = {
    FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_ALL, FURNACE_HMI_UI_STRING_UI_LAB_LOG_FILTER_PROGRAMS,
    FURNACE_HMI_UI_STRING_UI_LAB_LOG_FILTER_ALARMS, FURNACE_HMI_UI_STRING_UI_LAB_LOG_FILTER_MAINTENANCE,
    FURNACE_HMI_UI_STRING_UI_LAB_LOG_FILTER_SYSTEM,
};


/* Days since 1970-01-01 of a civil date, and back (H. Hinnant's algorithms). */
static int32_t days_from_civil(int32_t year, int32_t month, int32_t day)
{
    year -= month <= 2 ? 1 : 0;
    const int32_t era = (year >= 0 ? year : year - 399) / 400;
    const int32_t year_of_era = year - era * 400;
    const int32_t day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int32_t day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return era * 146097 + day_of_era - 719468;
}

static furnace_hmi_operator_clock_t civil_from_minute(int32_t minute)
{
    const int32_t days = minute >= 0 ? minute / 1440 : (minute - 1439) / 1440;
    const int32_t z = days + 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int32_t day_of_era = z - era * 146097;
    const int32_t year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    const int32_t day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    const int32_t mp = (5 * day_of_year + 2) / 153;
    const int32_t day = day_of_year - (153 * mp + 2) / 5 + 1;
    const int32_t month = mp < 10 ? mp + 3 : mp - 9;
    const int32_t in_day = minute - days * 1440;
    return (furnace_hmi_operator_clock_t) {
        (uint16_t)(year_of_era + era * 400 + (month <= 2 ? 1 : 0)), (uint8_t)month, (uint8_t)day,
        (uint8_t)(in_day / 60), (uint8_t)(in_day % 60),
    };
}

static int32_t log_now(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_operator_clock_t *clock = &explorer->clock;
    return days_from_civil(clock->year, clock->month, clock->day) * 1440 + clock->hour * 60 + clock->minute;
}

static furnace_hmi_operator_log_event_t log_event(int32_t minute, uint8_t type)
{
    furnace_hmi_operator_log_event_t event;
    memset(&event, 0, sizeof(event));
    event.minute = minute;
    event.type = type;
    event.program = UINT8_MAX;
    return event;
}

/* A session event on top of the log (web logEvent); the oldest drops off when full. */
static void log_add(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_operator_log_event_t *event)
{
    if (!explorer->log_known || !explorer->simulated_responses) {
        return; /* the log is the controller's: the screens never write history of their own */
    }
    const size_t kept = explorer->log_count < FURNACE_HMI_OPERATOR_LOG_CAPACITY
        ? explorer->log_count : FURNACE_HMI_OPERATOR_LOG_CAPACITY - 1U;
    memmove(&explorer->log_events[1], &explorer->log_events[0], kept * sizeof(explorer->log_events[0]));
    explorer->log_events[0] = *event;
    explorer->log_count = (uint16_t)(kept + 1U);
}

static void log_add_named(furnace_hmi_operator_screens_t *explorer, uint8_t type, const char *name)
{
    furnace_hmi_operator_log_event_t event = log_event(log_now(explorer), type);
    copy_text_bounded(event.name, sizeof(event.name), name);
    log_add(explorer, &event);
}


static void format_short_date(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity,
                              const furnace_hmi_operator_clock_t *clock);

static bool log_add_heading(const furnace_hmi_operator_screens_t *explorer, lv_obj_t *list, int32_t day)
{
    const furnace_hmi_operator_clock_t date = civil_from_minute(day * 1440);
    char date_text[48];
    char text[96];
    format_short_date(explorer, date_text, sizeof(date_text), &date);
    const int32_t ago = log_now(explorer) / 1440 - day;
    if (ago == 0) {
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LOG_DAY_TODAY_FORMAT), date_text);
    }
    else if (ago == 1) {
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LOG_DAY_YESTERDAY_FORMAT), date_text);
    }
    else if (ago > 1) {
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LOG_DAY_AGO_FORMAT), date_text,
                       (unsigned)ago);
    }
    else {
        /* Dated after the clock (it was set back, M21-7e review): the date alone. */
        copy_text_bounded(text, sizeof(text), date_text);
    }
    lv_obj_t *heading = create_label(list, text, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    if (heading == NULL) {
        return false;
    }
    lv_obj_set_size(heading, lv_pct(100), OPERATOR_LOG_HEADING);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_pad_top(heading, 3, LV_PART_MAIN);
    return true;
}

/* One event row (web .log-row): the type icon and time, then the event text;
 * the left edge takes the event's tone. */
static bool log_row(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list, furnace_hmi_icon_t icon_id,
                    operator_status_t tone, const char *time_text, const char *text, operator_action_t action,
                    int value)
{
    lv_obj_t *row = create_panel(list, true);
    lv_obj_t *icon = row != NULL ? lv_image_create(row) : NULL;
    lv_obj_t *time_label = row != NULL ? create_label(row, time_text, &furnace_hmi_font_regular_13, OPERATOR_MUTED) : NULL;
    lv_obj_t *text_label = row != NULL ? create_label(row, text, &furnace_hmi_font_regular_16, OPERATOR_TEXT) : NULL;
    if (text_label == NULL || icon == NULL || time_label == NULL ||
        explorer->page_action_count >= sizeof(explorer->page_actions) / sizeof(explorer->page_actions[0])) {
        return false;
    }
    operator_theme_edge(row, status_tone(tone), OPERATOR_EDGE_LEFT);
    lv_obj_set_size(row, lv_pct(100), OPERATOR_LOG_ROW);
    lv_obj_set_style_pad_hor(row, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_image_set_src(icon, furnace_hmi_icon_image(icon_id, 18));
    lv_obj_set_style_image_recolor(icon, tone == OPERATOR_STATUS_NEUTRAL ? OPERATOR_THEME_AMBER_TEXT : status_color(tone),
                                   LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(icon, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_width(time_label, LV_SIZE_CONTENT);
    lv_obj_set_style_min_width(time_label, 66, LV_PART_MAIN);
    lv_obj_set_width(text_label, 0);
    lv_obj_set_flex_grow(text_label, 1);
    lv_label_set_long_mode(text_label, LV_LABEL_LONG_DOT);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_USER_1);
    furnace_hmi_operator_action_slot_t *slot = &explorer->page_actions[explorer->page_action_count++];
    slot->explorer = explorer;
    slot->action = (int)action;
    slot->value = value;
    lv_obj_add_event_cb(row, action_callback, LV_EVENT_CLICKED, slot);
    return true;
}

/* Session events from controller reports (a real log is the controller's):
 * runs started, paused, resumed, completed, faulted or stopped, and the link. */
static void log_observation(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_dashboard_state_t *before,
                            const furnace_hmi_dashboard_state_t *after)
{
    const bool was_current = before->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    const bool is_current = after->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    if (was_current && !is_current) {
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_LINK_LOST, "");
        return;
    }
    if (!was_current && is_current) {
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_LINK_RESTORED, "");
    }
    if (!is_current) {
        return;
    }
    const bool before_active = before->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM &&
        (before->run_state == FURNACE_HMI_RUN_STATE_RUNNING || before->run_state == FURNACE_HMI_RUN_STATE_PAUSED);
    const bool after_active = after->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM &&
        (after->run_state == FURNACE_HMI_RUN_STATE_RUNNING || after->run_state == FURNACE_HMI_RUN_STATE_PAUSED);
    if (after_active && (!before_active || before->program_id != after->program_id)) {
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_PROGRAM_STARTED, after->program_name);
    }
    else if (before_active && after_active && before->run_state != after->run_state) {
        log_add_named(explorer, after->run_state == FURNACE_HMI_RUN_STATE_PAUSED ? FURNACE_HMI_OPERATOR_LOG_PROGRAM_PAUSED
                                                                                 : FURNACE_HMI_OPERATOR_LOG_PROGRAM_RESUMED,
                      after->program_name);
    }
    if (after->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM && after->run_state == FURNACE_HMI_RUN_STATE_COMPLETE &&
        before->run_state != FURNACE_HMI_RUN_STATE_COMPLETE &&
        !(explorer->run_stopped && after->program_id == explorer->stopped_program_id)) {
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_PROGRAM_COMPLETED, after->program_name);
    }
    if (after->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM && after->run_state == FURNACE_HMI_RUN_STATE_FAULT &&
        before->run_state != FURNACE_HMI_RUN_STATE_FAULT) {
        furnace_hmi_operator_log_event_t alarm = log_event(log_now(explorer), FURNACE_HMI_OPERATOR_LOG_ALARM);
        alarm.fault = (uint8_t)after->fault_kind;
        copy_text_bounded(alarm.name, sizeof(alarm.name), after->program_name);
        log_add(explorer, &alarm);
    }
    if (before_active && before->run_phase == FURNACE_HMI_RUN_PHASE_CURING &&
        after->mode == FURNACE_HMI_MACHINE_MODE_IDLE) {
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_PROGRAM_STOPPED, before->program_name);
    }
}

/* ---- M21-7c: the controller's Device log ------------------------------------------------------
 * The controller's history (furnace_hmi_operator_screens_set_diagnostics), newest first: the
 * filters of the lab's log, a heading per day on a valid clock or per controller start without
 * one, and what the read could not give said above the list (plan, M21-7c). */

/* A valid or adjusted wall clock (controller interface: wall_state VALID 1, ADJUSTED 2). */
static bool controller_entry_dated(const furnace_hmi_controller_history_entry_t *entry)
{
    return entry->wall_state == 1U || entry->wall_state == 2U;
}

static int32_t controller_entry_minute(const furnace_hmi_controller_history_entry_t *entry)
{
    const int64_t minute = entry->wall_ms / 60000;
    return minute > INT32_MAX ? INT32_MAX : minute < INT32_MIN ? INT32_MIN : (int32_t)minute;
}

static bool controller_log_in_group(const furnace_hmi_operator_screens_t *explorer,
                                    const furnace_hmi_controller_history_entry_t *entry)
{
    switch (explorer->log_filter) {
    case OPERATOR_LOG_ALL:
        return true;
    case OPERATOR_LOG_PROGRAMS:
        return operator_history_listed(entry, OPERATOR_HISTORY_PROGRAMS);
    case OPERATOR_LOG_ALARMS:
        return operator_history_listed(entry, OPERATOR_HISTORY_ALARMS);
    case OPERATOR_LOG_SYSTEM:
        return operator_history_listed(entry, OPERATOR_HISTORY_SYSTEM);
    default:
        return false; /* Maintenance: the controller does not record it (CTRL-MAINTENANCE) */
    }
}

/* ---- WI-H13-c: the Device log's filters -------------------------------------------------------
 * Severity, start and run are asked of the controller (take_history_read) and judged here too, so
 * what is shown matches the filters while a read runs, and in the labs. The period is judged here
 * only, on the controller's clock: an undated entry is left out and that is said. */

#define OPERATOR_LOG_EVENT_RUN 11U
static const int32_t log_period_minutes[4] = {0, 24 * 60, 7 * 24 * 60, 30 * 24 * 60};

static bool log_filters_active(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_operator_log_filters_t *f = &explorer->log_filters;
    return f->min_severity != 0U || f->period != 0U || f->boot_id != 0U || f->run_id != 0U || explorer->log_kind_set;
}

/* Every filter but the group and the period. */
static bool log_passes_asked(const furnace_hmi_operator_screens_t *explorer,
                             const furnace_hmi_controller_history_entry_t *entry)
{
    const furnace_hmi_operator_log_filters_t *f = &explorer->log_filters;
    if (entry->severity < f->min_severity) {
        return false;
    }
    if (f->run_id != 0U) {
        if (entry->boot_id != f->run_boot || entry->mono_ms < f->run_from_ms || entry->mono_ms > f->run_to_ms) {
            return false;
        }
    }
    else if (f->boot_id != 0U && entry->boot_id != f->boot_id) {
        return false;
    }
    return !explorer->log_kind_set || operator_history_same_event(entry, &explorer->log_kind);
}

static bool log_passes_period(const furnace_hmi_operator_screens_t *explorer,
                              const furnace_hmi_controller_history_entry_t *entry)
{
    const uint8_t period = explorer->log_filters.period;
    if (period == 0U || period >= 4U) {
        return true;
    }
    if (!controller_entry_dated(entry) || !explorer->clock_known) {
        return false;
    }
    return controller_entry_minute(entry) >=
           furnace_hmi_operator_clock_minute(&explorer->clock) - log_period_minutes[period];
}

static bool controller_log_listed(const furnace_hmi_operator_screens_t *explorer,
                                  const furnace_hmi_controller_history_entry_t *entry)
{
    return controller_log_in_group(explorer, entry) && log_passes_asked(explorer, entry) &&
           log_passes_period(explorer, entry);
}

/* The period left out an undated entry that every other filter lists: said above the list. */
static bool log_undated_left_out(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_controller_history_t *history = explorer->history;
    for (uint16_t i = 0U; explorer->log_filters.period != 0U && i < history->count &&
                          i < FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY; ++i) {
        const furnace_hmi_controller_history_entry_t *entry = &history->entries[i];
        if (!controller_entry_dated(entry) && controller_log_in_group(explorer, entry) &&
            log_passes_asked(explorer, entry)) {
            return true;
        }
    }
    return false;
}

/* What the controller is asked to search for. */
static furnace_hmi_history_filter_t log_controller_filter(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_operator_log_filters_t *f = &explorer->log_filters;
    furnace_hmi_history_filter_t asked = {.min_severity = f->min_severity, .boot_id = f->boot_id};
    if (f->run_id != 0U) {
        asked.boot_id = f->run_boot;
        asked.from_ms = f->run_from_ms;
        asked.to_ms = f->run_to_ms;
    }
    return asked;
}

/* The controller start shown as "This start": the health report's, else the newest read. */
static uint32_t log_this_start(const furnace_hmi_operator_screens_t *explorer)
{
    if (explorer->health != NULL && explorer->health->valid) {
        return explorer->health->boot_count;
    }
    return explorer->log_start_count > 0U ? explorer->log_starts[0] : 0U;
}

/*
 * The starts and runs the Filters offer, learnt from a read of every start and severity (a
 * filtered read would narrow them): the newest starts, and the newest runs by their first entry.
 */
static void log_learn_choices(furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_controller_history_t *history = explorer->history;
    if (history == NULL || history->state != FURNACE_HMI_HISTORY_READ || history->filter.min_severity != 0U ||
        history->filter.boot_id != 0U) {
        return;
    }
    explorer->log_start_count = 0U;
    explorer->log_run_count = 0U;
    /* Newest first: a start or run is met at its newest entry; a run's first entry is its oldest. */
    for (uint16_t i = 0U; i < history->count && i < FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY; ++i) {
        const furnace_hmi_controller_history_entry_t *entry = &history->entries[i];
        bool known = false;
        for (uint8_t s = 0U; s < explorer->log_start_count; ++s) {
            known = known || explorer->log_starts[s] == entry->boot_id;
        }
        if (!known && explorer->log_start_count < FURNACE_HMI_OPERATOR_LOG_CHOICES) {
            explorer->log_starts[explorer->log_start_count++] = entry->boot_id;
        }
        if (entry->event_id != OPERATOR_LOG_EVENT_RUN || entry->param_count < 4U || entry->param_values[3] == 0U) {
            continue;
        }
        const uint32_t run = entry->param_values[3];
        known = false;
        for (uint8_t r = 0U; r < explorer->log_run_count; ++r) {
            furnace_hmi_operator_log_run_t *seen = &explorer->log_runs[r];
            if (seen->run_id == run && seen->boot_id == entry->boot_id) {
                seen->from_ms = entry->mono_ms < seen->from_ms ? entry->mono_ms : seen->from_ms;
                known = true;
            }
        }
        if (!known && explorer->log_run_count < FURNACE_HMI_OPERATOR_LOG_CHOICES) {
            explorer->log_runs[explorer->log_run_count++] =
                (furnace_hmi_operator_log_run_t){.run_id = run, .boot_id = entry->boot_id, .from_ms = entry->mono_ms};
        }
    }
}

/* Run r of the offered ones as a filter: until the next newer run of its start begins, else open. */
static void log_choose_run(furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_log_filters_t *f, uint8_t r)
{
    const furnace_hmi_operator_log_run_t *run = &explorer->log_runs[r];
    f->run_id = run->run_id;
    f->run_boot = run->boot_id;
    f->run_from_ms = run->from_ms;
    f->run_to_ms = UINT64_MAX;
    for (uint8_t n = 0U; n < explorer->log_run_count; ++n) {
        const furnace_hmi_operator_log_run_t *other = &explorer->log_runs[n];
        if (other->boot_id == run->boot_id && other->from_ms > run->from_ms &&
            other->from_ms - 1U < f->run_to_ms) {
            f->run_to_ms = other->from_ms - 1U;
        }
    }
    f->boot_id = 0U;
}

/* Entries under one heading: one day on a valid clock, or one controller start without one. */
static int64_t controller_log_group(const furnace_hmi_controller_history_entry_t *entry)
{
    return controller_entry_dated(entry) ? (int64_t)controller_entry_minute(entry) / 1440
                                         : -1 - (int64_t)entry->boot_id;
}

static uint16_t controller_log_paginate(const furnace_hmi_operator_screens_t *explorer, int32_t height,
                                        uint8_t *pages)
{
    const furnace_hmi_controller_history_t *history = explorer->history;
    const uint16_t count = history->count < FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY
        ? history->count : FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY;
    uint16_t page = 0U;
    int32_t used = 0;
    int64_t group = INT64_MIN;
    bool started = false;
    for (uint16_t index = 0U; index < count; ++index) {
        const furnace_hmi_controller_history_entry_t *entry = &history->entries[index];
        if (!controller_log_listed(explorer, entry)) {
            continue;
        }
        const int64_t entry_group = controller_log_group(entry);
        const int32_t need = OPERATOR_LOG_ROW + OPERATOR_LOG_GAP +
            (started && entry_group == group ? 0 : OPERATOR_LOG_HEADING + OPERATOR_LOG_GAP);
        if (!started || used + need > height + OPERATOR_LOG_GAP) {
            page = started ? (uint16_t)(page + 1U) : 0U;
            started = true;
            used = 0;
            group = INT64_MIN;
        }
        if (entry_group != group) {
            used += OPERATOR_LOG_HEADING + OPERATOR_LOG_GAP;
            group = entry_group;
        }
        used += OPERATOR_LOG_ROW + OPERATOR_LOG_GAP;
        pages[index] = (uint8_t)(page > UINT8_MAX ? UINT8_MAX : page);
    }
    return (uint16_t)(page + 1U);
}

static void controller_entry_when(const furnace_hmi_operator_screens_t *explorer,
                                  const furnace_hmi_controller_history_entry_t *entry, char *buffer,
                                  size_t capacity)
{
    if (controller_entry_dated(entry)) {
        const furnace_hmi_operator_clock_t at = civil_from_minute(controller_entry_minute(entry));
        format_clock_time(buffer, capacity, &at, explorer->settings_candidate_24_hour);
    }
    else {
        operator_history_since_start(entry->mono_ms, buffer, capacity);
    }
}

static bool controller_log_heading(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list,
                                   const furnace_hmi_controller_history_entry_t *entry)
{
    if (controller_entry_dated(entry) && explorer->clock_known) {
        return log_add_heading(explorer, list, controller_entry_minute(entry) / 1440);
    }
    char text[96];
    if (controller_entry_dated(entry)) {
        const furnace_hmi_operator_clock_t date = civil_from_minute(controller_entry_minute(entry));
        format_short_date(explorer, text, sizeof(text), &date);
    }
    else {
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_START_HEADING_FORMAT),
                       (unsigned int)entry->boot_id);
    }
    lv_obj_t *heading = create_label(list, text, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    if (heading == NULL) {
        return false;
    }
    lv_obj_set_size(heading, lv_pct(100), OPERATOR_LOG_HEADING);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_pad_top(heading, 3, LV_PART_MAIN);
    return true;
}

static operator_status_t controller_severity_tone(uint8_t severity)
{
    return severity >= OPERATOR_DIAG_SEVERITY_ERROR ? OPERATOR_STATUS_FAULT
         : severity == OPERATOR_DIAG_SEVERITY_WARNING ? OPERATOR_STATUS_DUE : OPERATOR_STATUS_NEUTRAL;
}

static furnace_hmi_icon_t controller_entry_icon(const furnace_hmi_controller_history_entry_t *entry)
{
    furnace_hmi_icon_t icon = FURNACE_HMI_ICON_POWER;
    switch (entry->category) {
    case OPERATOR_DIAG_CATEGORY_RUN:
        icon = FURNACE_HMI_ICON_PLAY;
        break;
    case OPERATOR_DIAG_CATEGORY_FAULT:
    case OPERATOR_DIAG_CATEGORY_SENSOR:
    case OPERATOR_DIAG_CATEGORY_ACTUATOR:
        icon = FURNACE_HMI_ICON_WARNING;
        break;
    case OPERATOR_DIAG_CATEGORY_COMM:
        icon = FURNACE_HMI_ICON_SIGNAL;
        break;
    case OPERATOR_DIAG_CATEGORY_CONFIG:
        icon = FURNACE_HMI_ICON_SLIDERS;
        break;
    case OPERATOR_DIAG_CATEGORY_DIAG:
        icon = FURNACE_HMI_ICON_LIST;
        break;
    default:
        break;
    }
    return icon;
}

static bool controller_log_row(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list, uint16_t index)
{
    const furnace_hmi_controller_history_entry_t *entry = &explorer->history->entries[index];
    char time_text[24];
    char text[160];
    controller_entry_when(explorer, entry, time_text, sizeof(time_text));
    operator_history_text(entry, text, sizeof(text));
    return log_row(explorer, list, controller_entry_icon(entry), controller_severity_tone(entry->severity), time_text,
                   text, OPERATOR_ACTION_CONTROLLER_LOG_ENTRY, (int)index);
}

/* ---- WI-H13-c: the Summary: each event of the listed entries once ------------------------------ */

typedef struct {
    uint16_t count;
    uint16_t newest; /* entry indexes; newest first, so the first met is the newest */
    uint16_t oldest;
    uint8_t severity;
} operator_log_kind_t;

/* The listed entries' events, newest event first; returns how many. */
static uint16_t log_summarize(const furnace_hmi_operator_screens_t *explorer, operator_log_kind_t *kinds)
{
    const furnace_hmi_controller_history_t *history = explorer->history;
    uint16_t count = 0U;
    for (uint16_t i = 0U; i < history->count && i < FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY; ++i) {
        const furnace_hmi_controller_history_entry_t *entry = &history->entries[i];
        if (!controller_log_listed(explorer, entry)) {
            continue;
        }
        uint16_t k = 0U;
        while (k < count && !operator_history_same_event(entry, &history->entries[kinds[k].newest])) {
            ++k;
        }
        if (k == count) {
            kinds[count++] = (operator_log_kind_t){.count = 0U, .newest = i, .oldest = i, .severity = 0U};
        }
        kinds[k].count++;
        kinds[k].oldest = i;
        kinds[k].severity = entry->severity > kinds[k].severity ? entry->severity : kinds[k].severity;
    }
    return count;
}

static bool log_summary_row(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list, const operator_log_kind_t *kind)
{
    const furnace_hmi_controller_history_entry_t *entry = &explorer->history->entries[kind->newest];
    char time_text[24];
    char event[160];
    char text[192];
    controller_entry_when(explorer, entry, time_text, sizeof(time_text));
    operator_history_event_text(entry, event, sizeof(event));
    if (kind->count == 1U) {
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY_ROW_ONCE_FORMAT), event);
    }
    else {
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY_ROW_FORMAT), event,
                       (unsigned int)kind->count);
    }
    return log_row(explorer, list, controller_entry_icon(entry), controller_severity_tone(kind->severity), time_text,
                   text, OPERATOR_ACTION_LOG_SUMMARY_ENTRY, (int)kind->newest);
}

static const char *controller_log_name(uint8_t log)
{
    static const furnace_hmi_ui_string_id_t names[FURNACE_HMI_CONTROLLER_HISTORY_LOGS] = {
        FURNACE_HMI_UI_STRING_CTRL_LOG_NAME_1, FURNACE_HMI_UI_STRING_CTRL_LOG_NAME_2,
        FURNACE_HMI_UI_STRING_CTRL_LOG_NAME_3,
    };
    return ui_string(names[(log >= 1U && log <= FURNACE_HMI_CONTROLLER_HISTORY_LOGS) ? log - 1U : 0U]);
}

/* What the read could not give, and whether it is current: "" when nothing to say. */
static void controller_log_notes(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity)
{
    const furnace_hmi_controller_history_t *history = explorer->history;
    size_t used = 0U;
    uint32_t evicted = 0U;
    char part[96];

    buffer[0] = '\0';
#define OPERATOR_NOTE(text)                                                                       \
    do {                                                                                          \
        const int written = snprintf(buffer + used, capacity - used, "%s%s", used > 0U ? " " : "", \
                                     (text));                                                     \
        used = written < 0 ? used : (size_t)written >= capacity - used ? capacity - 1U            \
                                                                        : used + (size_t)written; \
    } while (0)
    if (history->state == FURNACE_HMI_HISTORY_READ && history->reading) {
        OPERATOR_NOTE(ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_READING));
    }
    if (history->state == FURNACE_HMI_HISTORY_READ &&
        (history->interrupted ||
         (explorer->state != NULL && explorer->state->availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT))) {
        OPERATOR_NOTE(ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_NOT_CURRENT));
    }
    for (uint8_t log = 1U; history->state == FURNACE_HMI_HISTORY_READ && log <= FURNACE_HMI_CONTROLLER_HISTORY_LOGS;
         ++log) {
        const furnace_hmi_controller_history_log_t *l = &history->logs[log - 1U];
        if (l->state == FURNACE_HMI_HISTORY_LOG_UNAVAILABLE || l->state == FURNACE_HMI_HISTORY_LOG_FAILED) {
            (void)snprintf(part, sizeof(part),
                           ui_string(l->state == FURNACE_HMI_HISTORY_LOG_UNAVAILABLE
                                         ? FURNACE_HMI_UI_STRING_CTRL_LOG_UNAVAILABLE_FORMAT
                                         : FURNACE_HMI_UI_STRING_CTRL_LOG_FAILED_FORMAT),
                           controller_log_name(log));
            OPERATOR_NOTE(part);
        }
        evicted = l->evicted > UINT32_MAX - evicted ? UINT32_MAX : evicted + l->evicted;
    }
    for (uint8_t log = 0U; history->state == FURNACE_HMI_HISTORY_READ && log < FURNACE_HMI_CONTROLLER_HISTORY_LOGS; ++log) {
        if (history->logs[log].truncated) {
            OPERATOR_NOTE(ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_OLDER_NOT_SHOWN));
            break;
        }
    }
    if (evicted > 0U) {
        (void)snprintf(part, sizeof(part), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_EVICTED_FORMAT),
                       (unsigned int)evicted);
        OPERATOR_NOTE(part);
    }
#undef OPERATOR_NOTE
}

/* The texts of the tiles of the Filters dialog (row: 0 severity, 1 start, 2 run, 3 period). */
static const furnace_hmi_ui_string_id_t log_severity_ids[4] = {
    FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_SEVERITY_0, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_SEVERITY_1,
    FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_SEVERITY_2, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_SEVERITY_3,
};
static const furnace_hmi_ui_string_id_t log_period_ids[4] = {
    FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_PERIOD_0, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_PERIOD_1,
    FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_PERIOD_2, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_PERIOD_3,
};

/* A start's name: "This start" for the controller's current one, else "Start <n>". */
static void log_start_text(const furnace_hmi_operator_screens_t *explorer, uint32_t boot, char *buffer,
                           size_t capacity)
{
    if (boot == log_this_start(explorer)) {
        (void)snprintf(buffer, capacity, "%s", ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_START_THIS));
    }
    else {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_START_FORMAT),
                       (unsigned int)boot);
    }
}

/* "Showing: Error or above, Start 2, ..." of the filters in use. */
static void log_filters_text(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity)
{
    const furnace_hmi_operator_log_filters_t *f = &explorer->log_filters;
    char parts[224];
    char part[160];
    size_t used = 0U;
    parts[0] = '\0';
#define OPERATOR_PART(text)                                                                             \
    do {                                                                                                \
        const int written = snprintf(parts + used, sizeof(parts) - used, "%s%s", used > 0U ? ", " : "", \
                                     (text));                                                           \
        used = written < 0 ? used : (size_t)written >= sizeof(parts) - used ? sizeof(parts) - 1U        \
                                                                            : used + (size_t)written;   \
    } while (0)
    if (f->min_severity != 0U && f->min_severity < 4U) {
        OPERATOR_PART(ui_string(log_severity_ids[f->min_severity]));
    }
    if (f->run_id != 0U) {
        (void)snprintf(part, sizeof(part), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_RUN_FORMAT),
                       (unsigned int)f->run_id);
        OPERATOR_PART(part);
    }
    else if (f->boot_id != 0U) {
        log_start_text(explorer, f->boot_id, part, sizeof(part));
        OPERATOR_PART(part);
    }
    if (f->period != 0U && f->period < 4U) {
        OPERATOR_PART(ui_string(log_period_ids[f->period]));
    }
    if (explorer->log_kind_set) {
        operator_history_event_text(&explorer->log_kind, part, sizeof(part));
        OPERATOR_PART(part);
    }
#undef OPERATOR_PART
    (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_ACTIVE_FORMAT), parts);
}

/* A compact toolbar or footer button: semibold 14, centred, dotted when it does not fit. */
static void log_compact_button(lv_obj_t *button)
{
    lv_obj_set_style_pad_hor(button, 6, LV_PART_MAIN);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label != NULL && lv_obj_check_type(label, &lv_label_class)) {
        lv_obj_set_style_text_font(label, &furnace_hmi_font_semibold_14, LV_PART_MAIN);
        lv_obj_set_size(label, lv_pct(100), lv_font_get_line_height(&furnace_hmi_font_semibold_14));
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
}

/* The Summary's page: one row per event, as many rows as fit; returns the page count. */
static bool log_build_summary(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list, uint16_t *listed,
                              uint16_t *page_count)
{
    static operator_log_kind_t kinds[FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY];
    const uint16_t count = log_summarize(explorer, kinds);
    const int32_t fit = (lv_obj_get_content_height(list) + OPERATOR_LOG_GAP) / (OPERATOR_LOG_ROW + OPERATOR_LOG_GAP);
    const uint16_t per_page = fit > 0 ? (uint16_t)fit : 1U;
    *listed = count;
    *page_count = count == 0U ? 1U : (uint16_t)((count + per_page - 1U) / per_page);
    if (explorer->device_page >= *page_count) {
        explorer->device_page = (uint8_t)(*page_count - 1U);
    }
    for (uint16_t k = (uint16_t)(explorer->device_page * per_page); k < count && k < (explorer->device_page + 1U) * per_page;
         ++k) {
        if (!log_summary_row(explorer, list, &kinds[k])) {
            return false;
        }
    }
    return true;
}

static bool log_build_entries(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list, uint16_t *listed,
                              uint16_t *page_count)
{
    const furnace_hmi_controller_history_t *history = explorer->history;
    static uint8_t pages[FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY];
    *page_count = controller_log_paginate(explorer, lv_obj_get_content_height(list), pages);
    if (explorer->device_page >= *page_count) {
        explorer->device_page = (uint8_t)(*page_count - 1U);
    }
    *listed = 0U;
    int64_t group = INT64_MIN;
    for (uint16_t index = 0U; index < history->count && index < FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY; ++index) {
        const furnace_hmi_controller_history_entry_t *entry = &history->entries[index];
        if (!controller_log_listed(explorer, entry)) {
            continue;
        }
        ++*listed;
        if (pages[index] != explorer->device_page) {
            continue;
        }
        if (controller_log_group(entry) != group) {
            group = controller_log_group(entry);
            if (!controller_log_heading(explorer, list, entry)) {
                return false;
            }
        }
        if (!controller_log_row(explorer, list, index)) {
            return false;
        }
    }
    return true;
}

static bool device_build_controller_log(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body)
{
    const furnace_hmi_controller_history_t *history = explorer->history;
    log_learn_choices(explorer);
    lv_obj_t *toolbar = create_transparent_container(body);
    if (toolbar == NULL) {
        return false;
    }
    lv_obj_set_size(toolbar, lv_pct(100), 48);
    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(toolbar, 6, LV_PART_MAIN);
    for (uint8_t filter = 0U; filter < OPERATOR_LOG_FILTER_COUNT; ++filter) {
        lv_obj_t *button = create_page_button(
            explorer, toolbar, ui_string(log_filter_ids[filter]),
            explorer->log_filter == filter ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET,
            OPERATOR_ACTION_LOG_FILTER, filter);
        if (button == NULL) {
            return false;
        }
        lv_obj_set_width(button, 0);
        lv_obj_set_flex_grow(button, 1);
        log_compact_button(button);
    }
    char notes[320];
    controller_log_notes(explorer, notes, sizeof(notes));
    if (explorer->log_filters.period != 0U && !explorer->clock_known) {
        /* Review 5: the clock became unknown after the period was chosen: nothing can be judged. */
        const size_t used = strlen(notes);
        (void)snprintf(notes + used, sizeof(notes) - used, "%s%s", used > 0U ? " " : "",
                       ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_NO_CLOCK));
    }
    else if (log_undated_left_out(explorer)) {
        const size_t used = strlen(notes);
        (void)snprintf(notes + used, sizeof(notes) - used, "%s%s", used > 0U ? " " : "",
                       ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_UNDATED));
    }
    if (notes[0] != '\0') {
        lv_obj_t *note = create_label(body, notes, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
        if (note == NULL) {
            return false;
        }
        lv_obj_set_width(note, lv_pct(100));
        lv_label_set_long_mode(note, LV_LABEL_LONG_DOT);
    }
    if (log_filters_active(explorer)) {
        char showing[288];
        log_filters_text(explorer, showing, sizeof(showing));
        lv_obj_t *line = create_transparent_container(body);
        lv_obj_t *label = line != NULL ? create_label(line, showing, &furnace_hmi_font_semibold_14, OPERATOR_TEXT) : NULL;
        lv_obj_t *clear = label != NULL
            ? create_page_button(explorer, line, ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_CLEAR),
                                 OPERATOR_TONE_QUIET, OPERATOR_ACTION_LOG_FILTERS_CLEAR, 0)
            : NULL;
        if (clear == NULL) {
            return false;
        }
        lv_obj_set_size(line, lv_pct(100), 48);
        lv_obj_set_flex_flow(line, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(line, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(line, 8, LV_PART_MAIN);
        lv_obj_set_width(label, 0);
        lv_obj_set_flex_grow(label, 1);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_size(clear, 92, 48);
        log_compact_button(clear);
    }
    lv_obj_t *list = create_transparent_container(body);
    lv_obj_t *footer = create_transparent_container(body);
    mark_edge_row(footer, OPERATOR_EDGE_TOP);
    if (list == NULL || footer == NULL) {
        return false;
    }
    lv_obj_set_width(list, lv_pct(100));
    lv_obj_set_height(list, 0);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, OPERATOR_LOG_GAP, LV_PART_MAIN);
    lv_obj_set_size(footer, lv_pct(100), 48);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(footer, 8, LV_PART_MAIN);
    lv_obj_update_layout(explorer->root);

    uint16_t listed = 0U;
    uint16_t page_count = 1U;
    if (!(explorer->log_summary ? log_build_summary(explorer, list, &listed, &page_count)
                                : log_build_entries(explorer, list, &listed, &page_count))) {
        return false;
    }
    if (listed == 0U) {
        const furnace_hmi_ui_string_id_t empty = explorer->log_filter == OPERATOR_LOG_MAINTENANCE
            ? FURNACE_HMI_UI_STRING_CTRL_LOG_MAINTENANCE_NOT_RECORDED
            : history->state != FURNACE_HMI_HISTORY_READ
                ? (history->reading ? FURNACE_HMI_UI_STRING_CTRL_LOG_READING : FURNACE_HMI_UI_STRING_CTRL_LOG_NOT_READ)
                : history->count == 0U ? FURNACE_HMI_UI_STRING_CTRL_LOG_EMPTY
                                       : FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG_EMPTY;
        if (!device_add_empty(list, ui_string(empty))) {
            return false;
        }
    }
    char count[64];
    (void)snprintf(count, sizeof(count),
                   ui_string(explorer->log_summary ? FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY_COUNT_FORMAT
                                                   : FURNACE_HMI_UI_STRING_UI_LAB_LOG_EVENT_COUNT_FORMAT),
                   (unsigned)listed,
                   explorer->state != NULL && explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE
                       ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LAST_KNOWN_SUFFIX) : "");
    lv_obj_t *count_label = create_label(footer, count, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    const furnace_hmi_operator_log_filters_t *f = &explorer->log_filters;
    const bool filtered = f->min_severity != 0U || f->period != 0U || f->boot_id != 0U || f->run_id != 0U;
    lv_obj_t *filters = count_label != NULL
        ? create_page_button(explorer, footer, ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTERS),
                             filtered ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET, OPERATOR_ACTION_LOG_FILTERS_OPEN, 0)
        : NULL;
    lv_obj_t *summary = filters != NULL
        ? create_page_button(explorer, footer, ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY),
                             explorer->log_summary ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET,
                             OPERATOR_ACTION_LOG_SUMMARY, 0)
        : NULL;
    lv_obj_t *refresh = summary != NULL
        ? create_page_button(explorer, footer, ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_REFRESH),
                             OPERATOR_TONE_QUIET, OPERATOR_ACTION_HISTORY_REFRESH, 0)
        : NULL;
    if (refresh == NULL) {
        return false;
    }
    lv_obj_set_width(count_label, 0);
    lv_obj_set_flex_grow(count_label, 1);
    lv_obj_set_height(count_label, lv_font_get_line_height(&furnace_hmi_font_regular_13));
    lv_label_set_long_mode(count_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(filters, 96);
    lv_obj_set_width(summary, 96);
    lv_obj_set_width(refresh, 96);
    log_compact_button(filters);
    log_compact_button(summary);
    log_compact_button(refresh);
    return create_pager(explorer, footer, explorer->device_page, page_count,
                        OPERATOR_ACTION_DEVICE_PREVIOUS, OPERATOR_ACTION_DEVICE_NEXT, OPERATOR_EDGE_TOP) != NULL;
}

/* ---- M21-7c: the lab's simulation in the controller's form ----------------------------------
 * The web demo does the same (simulateHistory, simulateHealth). What a controller records of
 * each simulated event, the rest left out: it records no library change, maintenance or display
 * setting (CTRL-EVENT-NAMES, CTRL-MAINTENANCE). Runs are numbered from the oldest; the lab's clock
 * is valid; one controller start. */

#define SIMULATED_BOOT 42U
#define SIMULATED_UPTIME_MS UINT64_C(12300000)
#define SIMULATED_SERVICE_S (128U * 3600U)
/* WI-H13-c2: simulation values in the controller's codes (interface, Diagnostics; SENS-08; FAULT-12). */
#define SIMULATED_THREAD_FLAGS 0x5U          /* liveness judged, stack measured, margin fine */
#define SIMULATED_CONFIGURATION_DETAIL 0x201U /* configuration VALID, settings STORED */
#define SIMULATED_MEASUREMENT_QUALIFIED 1U
#define SIMULATED_MEASUREMENT_INVALID 4U
#define SIMULATED_STORAGE_OK 1U
#define SIMULATED_STORE_READY 3U
#define SIMULATED_PROTOCOL_MAJOR 0U
#define SIMULATED_PROTOCOL_MINOR 20U
/* Wire 0.18 (furnace WI-J12): the controller reports fourteen subsystems. */
#define SIMULATED_SUBSYSTEMS 14U
#define SIMULATED_SENSORS_VALID 0x2U /* aggregate VALID */
/* A sensor fault: too few channels (5), channel 0 faulted, the measurement lost since the start. */
#define SIMULATED_SENSORS_FAULTED (0x5U | (0x1U << 8) | (0x1U << 26))
#define SIMULATED_FAN_OUTPUT 0x4U /* the platform drives a fan output */
#define SIMULATED_FAN_ON 0x1U

static bool simulated_run_start(uint8_t type)
{
    return type == FURNACE_HMI_OPERATOR_LOG_PROGRAM_STARTED || type == FURNACE_HMI_OPERATOR_LOG_MANUAL_STARTED;
}

/* The controller's RUN event code of a simulated event, 0 when none (furnace core/run codes). */
static uint32_t simulated_run_code(uint8_t type)
{
    switch (type) {
    case FURNACE_HMI_OPERATOR_LOG_PROGRAM_STARTED:
    case FURNACE_HMI_OPERATOR_LOG_MANUAL_STARTED:
        return 1U;
    case FURNACE_HMI_OPERATOR_LOG_PROGRAM_PAUSED:
        return 16U;
    case FURNACE_HMI_OPERATOR_LOG_PROGRAM_RESUMED:
        return 17U;
    case FURNACE_HMI_OPERATOR_LOG_PROGRAM_COMPLETED:
        return 18U;
    case FURNACE_HMI_OPERATOR_LOG_PROGRAM_STOPPED:
    case FURNACE_HMI_OPERATOR_LOG_MANUAL_STOPPED:
        return 19U;
    case FURNACE_HMI_OPERATOR_LOG_ALARM:
        return 20U;
    default:
        return 0U;
    }
}

/* WI-H13-c: the controller fault of a simulated alarm (furnace fault IDs), 0 when none, and its class. */
static uint8_t simulated_fault_id(uint8_t kind)
{
    static const uint8_t ids[FURNACE_HMI_FAULT_KIND_COUNT] = {
        [FURNACE_HMI_FAULT_KIND_OVER_TEMPERATURE] = 16U, /* Over-temperature, critical */
        [FURNACE_HMI_FAULT_KIND_TARGET_NOT_REACHED] = 11U,
        [FURNACE_HMI_FAULT_KIND_DOOR_OPEN] = 6U,         /* Heating interlock */
        [FURNACE_HMI_FAULT_KIND_SENSOR] = 3U,            /* critical */
    };
    return kind < FURNACE_HMI_FAULT_KIND_COUNT ? ids[kind] : 0U;
}

static furnace_hmi_controller_history_entry_t *simulated_entry(furnace_hmi_controller_history_t *history,
                                                               const furnace_hmi_operator_log_event_t *event,
                                                               uint32_t sequence, int32_t split, int32_t oldest,
                                                               int32_t newer_start)
{
    if (history->count >= FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY) {
        return NULL;
    }
    furnace_hmi_controller_history_entry_t *entry = &history->entries[history->count++];
    const bool newer = event->minute >= split;
    (void)memset(entry, 0, sizeof(*entry));
    /* Two controller starts: the older half of the log in the earlier one (WI-H13-c). */
    entry->boot_id = newer ? SIMULATED_BOOT : SIMULATED_BOOT - 1U;
    entry->log_sequence = sequence;
    entry->mono_ms = (uint64_t)(event->minute - (newer ? newer_start : oldest)) * 60000U;
    entry->wall_state = 1U;
    entry->wall_ms = (int64_t)event->minute * 60000;
    return entry;
}

static void simulate_history(furnace_hmi_operator_screens_t *explorer)
{
    furnace_hmi_controller_history_t *history = &explorer->simulated_history;
    uint32_t run = 0U;
    (void)memset(history, 0, sizeof(*history));
    history->state = FURNACE_HMI_HISTORY_READ;
    for (uint8_t log = 0U; log < FURNACE_HMI_CONTROLLER_HISTORY_LOGS; ++log) {
        history->logs[log].state = FURNACE_HMI_HISTORY_LOG_READ;
    }
    for (uint16_t index = 0U; index < explorer->log_count; ++index) {
        run += simulated_run_start(explorer->log_events[index].type) ? 1U : 0U;
    }
    const int32_t newest = explorer->log_count > 0U ? explorer->log_events[0].minute : 0;
    const int32_t oldest = explorer->log_count > 0U ? explorer->log_events[explorer->log_count - 1U].minute : 0;
    const int32_t split = oldest + (newest - oldest) / 2;
    int32_t newer_start = newest;
    for (uint16_t index = 0U; index < explorer->log_count; ++index) {
        if (explorer->log_events[index].minute >= split) {
            newer_start = explorer->log_events[index].minute;
        }
    }
    /* Newest first: an event belongs to the newest run started at or before it. */
    for (uint16_t index = 0U; index < explorer->log_count; ++index) {
        const furnace_hmi_operator_log_event_t *event = &explorer->log_events[index];
        const uint32_t code = simulated_run_code(event->type);
        const uint32_t sequence = (uint32_t)(explorer->log_count - index);
        const bool link = event->type == FURNACE_HMI_OPERATOR_LOG_LINK_LOST ||
                          event->type == FURNACE_HMI_OPERATOR_LOG_LINK_RESTORED ||
                          event->type == FURNACE_HMI_OPERATOR_LOG_DISPLAY_STARTED;
        furnace_hmi_controller_history_entry_t *entry =
            code != 0U || link ? simulated_entry(history, event, sequence, split, oldest, newer_start) : NULL;
        if (entry != NULL && code != 0U) {
            entry->event_id = 11U;
            entry->category = OPERATOR_DIAG_CATEGORY_RUN;
            entry->severity = code == 20U ? 3U : 0U; /* RUN_FAULTED is CRITICAL */
            entry->param_count = 4U;
            entry->param_types[0] = 6U;
            entry->param_values[0] = code;
            entry->param_types[1] = 2U;
            entry->param_types[2] = 1U;
            entry->param_values[2] = code == 1U ? run : 0U; /* RUN_STARTED: the run ID */
            entry->param_types[3] = 6U;
            entry->param_values[3] = run;
        }
        else if (entry != NULL) {
            entry->event_id = 15U;
            entry->category = OPERATOR_DIAG_CATEGORY_COMM;
            entry->severity = event->type == FURNACE_HMI_OPERATOR_LOG_LINK_LOST ? OPERATOR_DIAG_SEVERITY_WARNING : 0U;
            entry->param_count = 2U;
            entry->param_types[0] = 2U;
            entry->param_values[0] = event->type == FURNACE_HMI_OPERATOR_LOG_LINK_LOST ? 0U : 1U;
            entry->param_types[1] = 6U;
        }
        if (entry != NULL) {
            /* The controller's logs: errors to the critical log, the rest to the general log. */
            entry->log = entry->severity >= OPERATOR_DIAG_SEVERITY_ERROR ? 1U : 2U;
        }
        /* WI-H13-c: an alarm's fault became active just before the run faulted: critical or recoverable. */
        const uint8_t fault = event->type == FURNACE_HMI_OPERATOR_LOG_ALARM ? simulated_fault_id(event->fault) : 0U;
        furnace_hmi_controller_history_entry_t *fault_entry =
            fault != 0U ? simulated_entry(history, event, sequence, split, oldest, newer_start) : NULL;
        if (fault_entry != NULL) {
            const bool critical = fault == 16U || fault == 3U;
            const uint32_t values[8] = {fault, fault == 3U ? 1U : 0U, critical ? 3U : 2U, 1U, 1U, 0U, 0U, sequence};
            fault_entry->event_id = 12U;
            fault_entry->category = OPERATOR_DIAG_CATEGORY_FAULT;
            fault_entry->severity = critical ? 3U : OPERATOR_DIAG_SEVERITY_ERROR;
            fault_entry->log = 1U;
            fault_entry->param_count = 8U;
            for (uint8_t p = 0U; p < 8U; ++p) {
                fault_entry->param_types[p] = 6U;
                fault_entry->param_values[p] = values[p];
            }
        }
        run -= simulated_run_start(event->type) && run > 0U ? 1U : 0U;
    }
}

/* A report as the controller gives it: the health thread is never judged (UNKNOWN), so the
 * whole is never OK (controller interface, 20d-4); a faulted run makes it a fault. */
static void simulate_health(furnace_hmi_operator_screens_t *explorer)
{
    furnace_hmi_controller_health_t *health = &explorer->simulated_health;
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    (void)memset(health, 0, sizeof(*health));
    health->valid = true;
    health->current = state_is_current(state);
    health->overall = state != NULL && state->run_state == FURNACE_HMI_RUN_STATE_FAULT ? FURNACE_HMI_HEALTH_FAULT
                                                                                     : FURNACE_HMI_HEALTH_UNKNOWN;
    health->uptime_ms = SIMULATED_UPTIME_MS;
    health->boot_count = SIMULATED_BOOT;
    health->uart_available = true;
    health->uart_rx_dropped = 7U;
    health->uart_tx_dropped = 5U;
    health->uart_line_errors = 3U;
    health->subsystem_count = SIMULATED_SUBSYSTEMS;
    for (uint8_t index = 0U; index < SIMULATED_SUBSYSTEMS; ++index) {
        health->subsystems[index].subsystem = (uint8_t)(index + 1U);
        health->subsystems[index].state = index == 2U ? FURNACE_HMI_HEALTH_UNKNOWN : FURNACE_HMI_HEALTH_OK;
    }
    /* WI-H13-c2: details as the controller gives them: threads judged with their stack measured,
     * the health thread never judged, the configuration valid with stored settings. */
    for (uint8_t index = 1U; index <= 4U; ++index) {
        health->subsystems[index].detail = index == 2U ? 0U : SIMULATED_THREAD_FLAGS;
    }
    health->subsystems[7].detail = SIMULATED_CONFIGURATION_DETAIL;
    /* WI-J12: the sensor channels as the measurement; the outputs, the fan and the watchdog are never
     * proven (no feedback, no watchdog yet), so UNKNOWN. */
    const bool sensor_fault = state != NULL && state->fault_kind == FURNACE_HMI_FAULT_KIND_SENSOR;
    health->subsystems[10].state = sensor_fault ? FURNACE_HMI_HEALTH_FAULT : FURNACE_HMI_HEALTH_OK;
    health->subsystems[10].detail = sensor_fault ? SIMULATED_SENSORS_FAULTED : SIMULATED_SENSORS_VALID;
    for (uint8_t index = 11U; index < SIMULATED_SUBSYSTEMS; ++index) {
        health->subsystems[index].state = FURNACE_HMI_HEALTH_UNKNOWN;
    }
    health->subsystems[12].detail =
        SIMULATED_FAN_OUTPUT |
        (state != NULL && state->fan_running.validity != FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE &&
                 state->fan_running.value
             ? SIMULATED_FAN_ON
             : 0U);
    if (state != NULL && state->faults_known) {
        health->faults_active = state->fault_count;
    }
    health->service_valid = true;
    health->service_s = SIMULATED_SERVICE_S;
}

/* WI-H13-c2: the lab controller's measurement, storage and this display's link. A sensor fault
 * makes the measurement invalid; otherwise it is qualified. */
static void simulate_conditions(furnace_hmi_operator_screens_t *explorer)
{
    furnace_hmi_controller_conditions_t *c = &explorer->simulated_conditions;
    const furnace_hmi_dashboard_state_t *state = explorer->state;

    (void)memset(c, 0, sizeof(*c));
    c->link = state != NULL ? (uint8_t)state->availability : (uint8_t)FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE;
    if (c->link == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE) {
        return;
    }
    c->status_known = true;
    c->measurement_state = state->fault_kind == FURNACE_HMI_FAULT_KIND_SENSOR ? SIMULATED_MEASUREMENT_INVALID
                                                                             : SIMULATED_MEASUREMENT_QUALIFIED;
    c->storage = SIMULATED_STORAGE_OK;
    c->log_persistent = true;
    c->store_readiness = SIMULATED_STORE_READY;
    c->protocol_known = true;
    c->protocol_major = SIMULATED_PROTOCOL_MAJOR;
    c->protocol_minor = SIMULATED_PROTOCOL_MINOR;
}

/* With simulated answers, the Device log and Health show the lab's simulation. */
static void simulate_diagnostics(furnace_hmi_operator_screens_t *explorer)
{
    if (!explorer->simulated_responses || !explorer->log_known) {
        return;
    }
    simulate_history(explorer);
    simulate_health(explorer);
    simulate_conditions(explorer);
    explorer->history = &explorer->simulated_history;
    explorer->health = &explorer->simulated_health;
    explorer->conditions = &explorer->simulated_conditions;
}

/* An entry's details: when, which log and entry, the controller start, severity and raw parameters. */
/* When an entry was recorded: its date and time on a valid clock, else its controller start. */
static void controller_entry_full_when(const furnace_hmi_operator_screens_t *explorer,
                                       const furnace_hmi_controller_history_entry_t *entry, char *buffer,
                                       size_t capacity)
{
    if (controller_entry_dated(entry)) {
        const furnace_hmi_operator_clock_t at = civil_from_minute(controller_entry_minute(entry));
        char date[48];
        char time_text[24];
        format_short_date(explorer, date, sizeof(date), &at);
        format_clock_time(time_text, sizeof(time_text), &at, explorer->settings_candidate_24_hour);
        (void)snprintf(buffer, capacity, "%s %s", date, time_text);
    }
    else {
        char since[24];
        char start[64];
        operator_history_since_start(entry->mono_ms, since, sizeof(since));
        (void)snprintf(start, sizeof(start), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_START_HEADING_FORMAT),
                       (unsigned int)entry->boot_id);
        (void)snprintf(buffer, capacity, "%s %s", start, since);
    }
}

static bool controller_log_show_entry(furnace_hmi_operator_screens_t *explorer, uint16_t index)
{
    if (explorer->history == NULL || index >= explorer->history->count ||
        index >= FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY) {
        return false;
    }
    const furnace_hmi_controller_history_entry_t *entry = &explorer->history->entries[index];
    char severity[32];
    char text[160];
    char when[96];
    char since[24];
    char parameters[160];
    char detail[512];
    char fault[256];
    char combined[800];
    operator_history_text(entry, text, sizeof(text));
    operator_history_since_start(entry->mono_ms, since, sizeof(since));
    operator_history_parameters(entry, parameters, sizeof(parameters));
    if (controller_entry_dated(entry)) {
        controller_entry_full_when(explorer, entry, when, sizeof(when));
    }
    else {
        (void)snprintf(when, sizeof(when), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_START_HEADING_FORMAT),
                       (unsigned int)entry->boot_id);
    }
    (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_DETAIL_FORMAT), when,
                   controller_log_name(entry->log), (unsigned int)entry->log_sequence,
                   (unsigned int)entry->boot_id, since,
                   operator_severity_text(entry->severity, severity, sizeof(severity)),
                   (unsigned int)entry->event_id, parameters);
    /* WI-H13-c: a fault entry's decoded details first, and whether it is a current fault now. */
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    const bool usable = state != NULL && state_is_current(state) && state->faults_known && !state->faults_outdated;
    if (operator_fault_entry_detail(entry, usable, usable && state->fault_total <= state->fault_count,
                                    usable ? state->faults : NULL, usable ? state->fault_count : 0U, fault,
                                    sizeof(fault))) {
        (void)snprintf(combined, sizeof(combined), "%s\n\n%s", fault, detail);
        return settings_show_message(explorer, text, combined);
    }
    return settings_show_message(explorer, text, detail);
}

/* WI-H13-c: a summarized event: how often, first and last, the highest severity; Show entries. */
static bool log_show_kind(furnace_hmi_operator_screens_t *explorer, uint16_t index)
{
    const furnace_hmi_controller_history_t *history = explorer->history;
    if (history == NULL || index >= history->count || index >= FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY) {
        return false;
    }
    /* Kept apart until Show entries: Cancel leaves the event filter in use as it was (review 6). */
    explorer->log_kind_pending = history->entries[index];
    uint16_t count = 0U;
    uint16_t oldest = index;
    uint8_t severity = 0U;
    for (uint16_t i = 0U; i < history->count && i < FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY; ++i) {
        if (controller_log_listed(explorer, &history->entries[i]) &&
            operator_history_same_event(&history->entries[i], &explorer->log_kind_pending)) {
            ++count;
            oldest = i;
            severity = history->entries[i].severity > severity ? history->entries[i].severity : severity;
        }
    }
    char title[160];
    char first[96];
    char last[96];
    char severity_text[32];
    char detail[384];
    operator_history_event_text(&explorer->log_kind_pending, title, sizeof(title));
    controller_entry_full_when(explorer, &history->entries[oldest], first, sizeof(first));
    controller_entry_full_when(explorer, &history->entries[index], last, sizeof(last));
    (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY_DETAIL_FORMAT),
                   (unsigned int)count, first, last,
                   operator_severity_text(severity, severity_text, sizeof(severity_text)));
    return open_dialog(explorer, title, detail, OPERATOR_ACTION_LOG_SUMMARY_SHOW,
                       ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY_SHOW), OPERATOR_TONE_PRIMARY);
}

/* ---- M21-7c, WI-H13-c2: the controller's health as a dashboard of sections ----------------- */

static void device_card_status(operator_card_t *card, const char *text, operator_status_t status);

static operator_status_t health_status(uint8_t state)
{
    return state == FURNACE_HMI_HEALTH_OK ? OPERATOR_STATUS_OK
         : state == FURNACE_HMI_HEALTH_WARNING ? OPERATOR_STATUS_DUE
         : state == FURNACE_HMI_HEALTH_FAULT ? OPERATOR_STATUS_FAULT : OPERATOR_STATUS_NEUTRAL;
}

static const furnace_hmi_ui_string_id_t health_section_names[OPERATOR_HEALTH_SECTIONS] = {
    FURNACE_HMI_UI_STRING_HEALTH_SECTION_1, FURNACE_HMI_UI_STRING_HEALTH_SECTION_2,
    FURNACE_HMI_UI_STRING_HEALTH_SECTION_3, FURNACE_HMI_UI_STRING_HEALTH_SECTION_4,
    FURNACE_HMI_UI_STRING_HEALTH_SECTION_5, FURNACE_HMI_UI_STRING_HEALTH_SECTION_6,
};

static operator_health_inputs_t health_inputs(const furnace_hmi_operator_screens_t *explorer)
{
    const operator_health_inputs_t inputs = {
        .health = explorer->health,
        .conditions = explorer->conditions,
        .recording = explorer->recording,
        .state = explorer->state,
    };
    return inputs;
}

/* Last reported, not current: the states keep their words but lose their colours (ADR-0020). */
static bool health_is_stale(const furnace_hmi_operator_screens_t *explorer)
{
    return !explorer->health->current ||
           (explorer->state != NULL && explorer->state->availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT);
}

/* One part: its name and state on a line, its detail below; the edge takes its state. A fact has
 * no state: its value is the line below, in the text colour. */
static bool health_add_row(lv_obj_t *parent, const operator_health_row_t *part, bool stale)
{
    const bool fact = part->state == OPERATOR_HEALTH_FACT;
    const operator_status_t status = stale || fact ? OPERATOR_STATUS_NEUTRAL : health_status(part->state);
    lv_obj_t *row = create_panel(parent, false);
    if (row == NULL) {
        return false;
    }
    operator_theme_edge(row, fact ? OPERATOR_TONE_FLAT : status_tone(status), OPERATOR_EDGE_LEFT);
    /* 38 px: Runtime's eight rows fit 800 x 480. */
    lv_obj_set_size(row, lv_pct(100), 38);
    lv_obj_set_style_pad_hor(row, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(row, 0, LV_PART_MAIN);
    lv_obj_set_layout(row, LV_LAYOUT_GRID);
    static const int32_t columns[] = { LV_GRID_FR(1), LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST };
    static const int32_t rows[] = { LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST };
    lv_obj_set_grid_dsc_array(row, columns, rows);
    lv_obj_t *name = create_label(row, part->name, &furnace_hmi_font_semibold_14, OPERATOR_TEXT);
    lv_obj_t *caption = create_label(row, part->detail, &furnace_hmi_font_regular_13,
                                     fact ? OPERATOR_TEXT : OPERATOR_MUTED);
    if (name == NULL || caption == NULL) {
        return false;
    }
    /* One line each, ending in dots: LONG_DOT needs a fixed height. */
    lv_obj_set_height(name, lv_font_get_line_height(&furnace_hmi_font_semibold_14));
    lv_obj_set_height(caption, lv_font_get_line_height(&furnace_hmi_font_regular_13));
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_label_set_long_mode(caption, LV_LABEL_LONG_DOT);
    lv_obj_set_grid_cell(name, LV_GRID_ALIGN_STRETCH, 0, fact ? 2 : 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(caption, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_CENTER, 1, 1);
    if (!fact) {
        lv_obj_t *state = create_label(row, operator_health_state_text(part->state), &furnace_hmi_font_semibold_14,
                                       status == OPERATOR_STATUS_NEUTRAL ? OPERATOR_MUTED : status_color(status));
        if (state == NULL) {
            return false;
        }
        lv_obj_set_grid_cell(state, LV_GRID_ALIGN_END, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    }
    return true;
}

/* The overall state's heading (with Back in a section), "last reported" and the fault counts. */
static bool health_add_heading(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body, const char *title,
                               bool back, bool stale)
{
    if (!device_add_toolbar(explorer, body, title, back, false, 0U)) {
        return false;
    }
    if (!stale) {
        return true;
    }
    /* In a section the note ends the toolbar's row, so every part still fits below it. */
    lv_obj_t *note = create_label(back ? lv_obj_get_child(body, -1) : body, ui_string(FURNACE_HMI_UI_STRING_HEALTH_STALE),
                                  &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    return note != NULL;
}

static bool health_add_faults(lv_obj_t *body, const furnace_hmi_controller_health_t *health)
{
    char faults[32];
    char faults_detail[64];
    char faults_line[128];

    (void)snprintf(faults, sizeof(faults), ui_string(FURNACE_HMI_UI_STRING_HEALTH_FAULTS_FORMAT),
                   (unsigned int)health->faults_active);
    (void)snprintf(faults_detail, sizeof(faults_detail), ui_string(FURNACE_HMI_UI_STRING_HEALTH_FAULTS_DETAIL_FORMAT),
                   (unsigned int)health->faults_latched, (unsigned int)health->faults_unacknowledged);
    /* The fault counts on one line (the entries themselves are in the Faults dialog). */
    (void)snprintf(faults_line, sizeof(faults_line), ui_string(FURNACE_HMI_UI_STRING_HEALTH_FAULTS_LINE_FORMAT),
                   ui_string(FURNACE_HMI_UI_STRING_HEALTH_FAULTS), faults, faults_detail);
    return create_label(body, faults_line, &furnace_hmi_font_regular_14,
                        health->faults_active > 0U ? status_color(OPERATOR_STATUS_FAULT) : OPERATOR_TEXT) != NULL;
}

/* One section: its parts with their details, Back to the dashboard. */
static bool device_build_health_section(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body,
                                        operator_health_section_t section)
{
    const operator_health_inputs_t inputs = health_inputs(explorer);
    const bool stale = health_is_stale(explorer);
    operator_health_summary_t summary;
    operator_health_row_t parts[OPERATOR_HEALTH_ROWS];
    char title[96];

    operator_health_summary(section, &inputs, &summary);
    if (summary.state == OPERATOR_HEALTH_FACT) {
        (void)snprintf(title, sizeof(title), "%s", ui_string(health_section_names[section]));
    } else {
        (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_HEALTH_PART_FORMAT),
                       ui_string(health_section_names[section]), summary.state_text);
    }
    if (!health_add_heading(explorer, body, title, true, stale)) {
        return false;
    }
    lv_obj_t *list = create_transparent_container(body);
    if (list == NULL) {
        return false;
    }
    lv_obj_set_width(list, lv_pct(100));
    lv_obj_set_height(list, 0);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 3, LV_PART_MAIN);
    const uint8_t count = operator_health_rows(section, &inputs, parts, OPERATOR_HEALTH_ROWS);
    for (uint8_t index = 0U; index < count; ++index) {
        if (!health_add_row(list, &parts[index], stale)) {
            return false;
        }
    }
    return true;
}

/* The dashboard: the overall state, the fault counts and a card per section; a tap opens it. */
static bool device_build_health(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body)
{
    const furnace_hmi_controller_health_t *health = explorer->health;
    char overall[64];
    if (health == NULL || !health->valid) {
        return device_add_toolbar(explorer, body, ui_string(FURNACE_HMI_UI_STRING_HEALTH_TITLE), false, false, 0U) &&
               device_add_empty(body, ui_string(FURNACE_HMI_UI_STRING_HEALTH_NOT_REPORTED));
    }
    if (explorer->health_section > 0U && explorer->health_section <= OPERATOR_HEALTH_SECTIONS) {
        return device_build_health_section(explorer, body, (operator_health_section_t)(explorer->health_section - 1U));
    }
    explorer->health_section = 0U;
    (void)snprintf(overall, sizeof(overall), "%s: %s", ui_string(FURNACE_HMI_UI_STRING_HEALTH_TITLE),
                   operator_health_state_text(health->overall));
    const bool stale = health_is_stale(explorer);
    if (!health_add_heading(explorer, body, overall, false, stale) || !health_add_faults(body, health)) {
        return false;
    }
    lv_obj_t *grid = create_card_grid(body, 3U, 2U);
    if (grid == NULL) {
        return false;
    }
    const operator_health_inputs_t inputs = health_inputs(explorer);
    for (uint8_t section = 0U; section < OPERATOR_HEALTH_SECTIONS; ++section) {
        operator_health_summary_t summary;

        operator_health_summary((operator_health_section_t)section, &inputs, &summary);
        operator_card_t card = {
            .label = ui_string(health_section_names[section]),
            .value = summary.line,
            .caption = summary.caption,
            .edge = OPERATOR_TONE_FLAT,
            .action = OPERATOR_ACTION_HEALTH_SECTION,
            .action_value = section,
            .column = (uint8_t)(section % 3U),
            .row = (uint8_t)(section / 3U),
            .value_font = &furnace_hmi_font_semibold_14,
        };
        if (summary.state != OPERATOR_HEALTH_FACT) {
            device_card_status(&card, summary.state_text, stale ? OPERATOR_STATUS_NEUTRAL : health_status(summary.state));
        } else {
            card.edge = OPERATOR_TONE_NEUTRAL;
        }
        if (create_card(explorer, grid, &card) == NULL) {
            return false;
        }
    }
    return true;
}


/* Status tag and edge of a Device card: warning icon for due and fault,
 * check for up to date. */
static void device_card_status(operator_card_t *card, const char *text, operator_status_t status)
{
    card->tag = text;
    card->tag_color = status_color(status);
    card->has_tag_icon = status != OPERATOR_STATUS_NEUTRAL;
    card->tag_icon = status == OPERATOR_STATUS_OK ? FURNACE_HMI_ICON_CHECK_CIRCLE : FURNACE_HMI_ICON_WARNING;
    card->edge = status_tone(status);
}

/* Paged card list: two columns and two or three rows (fewer items get taller
 * cards), the count and pager below. */
static lv_obj_t *device_create_card_page(lv_obj_t *body, size_t item_count)
{
    return create_card_grid(body, 2U, item_count <= 4U ? 2U : 3U);
}

/* The empty text of a card page fills the whole grid. */
static bool device_add_card_empty(lv_obj_t *grid, const char *text)
{
    if (!device_add_empty(grid, text)) {
        return false;
    }
    lv_obj_t *empty = lv_obj_get_child(grid, -1);
    lv_obj_set_grid_cell(empty, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 0, 2);
    return true;
}

static bool device_build_overview(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *body
)
{
    if (create_label(body, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_RUNTIME_SERVICE),
                     &furnace_hmi_font_semibold_20, OPERATOR_TEXT) == NULL ||
        create_label(body, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_RUNTIME_SUBTITLE),
                     &furnace_hmi_font_regular_13, OPERATOR_MUTED) == NULL) {
        return false;
    }
    lv_obj_t *grid = create_card_grid(body, 3U, 2U);
    if (grid == NULL) {
        return false;
    }
    static const furnace_hmi_ui_string_id_t metrics[][3] = {
        { FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_POWERED_ON_TIME,
          FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_POWERED_ON_VALUE,
          FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FURNACE_LIFETIME },
        { FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_PROGRAM_RUNTIME,
          FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_PROGRAM_RUNTIME_VALUE,
          FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_EXCLUDES_MANUAL_PAUSES },
        { FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FAN_RUNTIME,
          FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FAN_RUNTIME_VALUE,
          FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CONFIRMED_ROTATION },
    };
    for (uint8_t index = 0U; index < 3U; ++index) {
        const operator_card_t metric = {
            .label = ui_string(metrics[index][0]),
            .value = ui_string(metrics[index][1]),
            .caption = ui_string(metrics[index][2]),
            .edge = OPERATOR_TONE_FLAT,
            .column = index,
        };
        if (create_card(explorer, grid, &metric) == NULL) {
            return false;
        }
    }

    operator_device_notice_ref_t notices[
        FURNACE_HMI_OPERATOR_DEVICE_MAX_COMPONENTS *
        FURNACE_HMI_OPERATOR_DEVICE_MAX_TASKS + 1U];
    const size_t service_count = device_collect_notices(
        explorer, OPERATOR_DEVICE_FILTER_SERVICE, notices, sizeof(notices) / sizeof(notices[0]));
    char service_caption[160];
    if (explorer->device_catalogue.component_count == 0U) {
        (void)snprintf(service_caption, sizeof(service_caption), "%s",
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_NO_COMPONENTS));
    }
    else if (service_count > 0U) {
        const furnace_hmi_operator_device_component_t *part =
            &explorer->device_catalogue.components[notices[0].component];
        (void)snprintf(service_caption, sizeof(service_caption),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CARD_DETAIL_FORMAT),
                       part->name, part->tasks[notices[0].task].remaining);
    }
    else {
        (void)snprintf(service_caption, sizeof(service_caption), "%s",
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_NO_SERVICE_ATTENTION));
    }
    const size_t error_count = device_collect_notices(
        explorer, OPERATOR_DEVICE_FILTER_ERRORS, notices, sizeof(notices) / sizeof(notices[0]));
    const bool stale = explorer->state != NULL &&
        explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE;
    char service_value[32];
    char error_value[32];
    (void)snprintf(service_value, sizeof(service_value),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_TASK_COUNT_FORMAT),
                   (unsigned)service_count);
    (void)snprintf(error_value, sizeof(error_value),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_ACTIVE_COUNT_FORMAT),
                   (unsigned)error_count);
    /* Last service: the date before " / " in the newest history record. */
    char last_date[32];
    const char *newest = device_history_detail(explorer, 0U);
    const char *separator = strstr(newest, " / ");
    const size_t date_length = separator != NULL ? (size_t)(separator - newest) : strlen(newest);
    (void)snprintf(last_date, sizeof(last_date), "%.*s", (int)date_length, newest);

    const operator_card_t cards[] = {
        {
            .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SERVICE_ATTENTION),
            .value = service_value,
            .caption = service_caption,
            .icon = FURNACE_HMI_ICON_WARNING,
            .has_icon = service_count > 0U,
            .edge = service_count > 0U ? OPERATOR_TONE_PRIMARY : OPERATOR_TONE_NEUTRAL,
            .action = OPERATOR_ACTION_DEVICE_TAB,
            .action_value = OPERATOR_DEVICE_TAB_NOTIFICATIONS,
            .column = 0U,
            .row = 1U,
        },
        {
            .label = stale ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LAST_REPORTED_ERRORS)
                           : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CURRENT_ERRORS),
            .value = error_value,
            .caption = error_count > 0U
                ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FAULT_ROW_TITLE)
                : stale ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_NO_ERRORS_LAST_SNAPSHOT)
                        : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_NO_CURRENT_REPORTED_ERRORS),
            .icon = FURNACE_HMI_ICON_WARNING,
            .has_icon = error_count > 0U,
            .edge = error_count > 0U ? OPERATOR_TONE_DANGER : OPERATOR_TONE_NEUTRAL,
            .action = OPERATOR_ACTION_DEVICE_LOG_ALARMS,
            .action_value = 0,
            .column = 1U,
            .row = 1U,
        },
        {
            .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LAST_SERVICE),
            .value = last_date,
            .caption = device_history_title(explorer, 0U),
            .icon = FURNACE_HMI_ICON_HISTORY,
            .has_icon = true,
            .edge = OPERATOR_TONE_NEUTRAL,
            .action = OPERATOR_ACTION_DEVICE_TAB,
            .action_value = OPERATOR_DEVICE_TAB_HISTORY,
            .column = 2U,
            .row = 1U,
        },
    };
    for (size_t index = 0U; index < sizeof(cards) / sizeof(cards[0]); ++index) {
        if (create_card(explorer, grid, &cards[index]) == NULL) {
            return false;
        }
    }
    return true;
}

/* Maintenance: every catalogue task, worst first; an active controller fault leads. */
static size_t device_collect_tasks(
    const furnace_hmi_operator_screens_t *explorer,
    operator_device_notice_ref_t *refs,
    size_t capacity
)
{
    size_t count = 0U;
    if (explorer->state != NULL &&
        explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT &&
        explorer->state->run_state == FURNACE_HMI_RUN_STATE_FAULT && count < capacity) {
        refs[count++] = (operator_device_notice_ref_t){ true, 0U, 0U };
    }
    static const furnace_hmi_operator_device_task_state_t order[] = {
        FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE,
        FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE_SOON,
        FURNACE_HMI_OPERATOR_DEVICE_TASK_UNKNOWN,
        FURNACE_HMI_OPERATOR_DEVICE_TASK_CONDITION,
        FURNACE_HMI_OPERATOR_DEVICE_TASK_UP_TO_DATE,
    };
    for (size_t rank = 0U; rank < sizeof(order) / sizeof(order[0]); ++rank) {
        for (uint8_t component = 0U;
             component < explorer->device_catalogue.component_count && count < capacity;
             ++component) {
            const furnace_hmi_operator_device_component_t *part =
                &explorer->device_catalogue.components[component];
            for (uint8_t task = 0U; task < part->task_count && count < capacity; ++task) {
                if (part->tasks[task].task_state == order[rank]) {
                    refs[count++] = (operator_device_notice_ref_t){ false, component, task };
                }
            }
        }
    }
    return count;
}

static bool device_build_maintenance(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *body
)
{
    if (!device_add_toolbar(
            explorer, body, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MAINTENANCE),
            false, false, 0U)) {
        return false;
    }
    operator_device_notice_ref_t refs[
        FURNACE_HMI_OPERATOR_DEVICE_MAX_COMPONENTS *
        FURNACE_HMI_OPERATOR_DEVICE_MAX_TASKS + 1U];
    const size_t count = device_collect_tasks(explorer, refs, sizeof(refs) / sizeof(refs[0]));
    const size_t pages = count == 0U ? 1U : (count + OPERATOR_DEVICE_CARD_PAGE_SIZE - 1U) /
                                            OPERATOR_DEVICE_CARD_PAGE_SIZE;
    if (explorer->device_page >= pages) {
        explorer->device_page = (uint8_t)(pages - 1U);
    }
    lv_obj_t *grid = device_create_card_page(body, count);
    if (grid == NULL) {
        return false;
    }
    const size_t first = (size_t)explorer->device_page * OPERATOR_DEVICE_CARD_PAGE_SIZE;
    for (size_t index = first; index < count && index < first + OPERATOR_DEVICE_CARD_PAGE_SIZE; ++index) {
        const operator_device_notice_ref_t *ref = &refs[index];
        const size_t slot = index - first;
        operator_card_t card = {
            .value_font = &furnace_hmi_font_semibold_18,
            .column = (uint8_t)(slot % 2U),
            .row = (uint8_t)(slot / 2U),
        };
        if (ref->fault) {
            card.label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CONTROLLER);
            card.value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FAULT_ROW_TITLE);
            card.caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FAULT_ROW_DETAIL);
            device_card_status(&card, ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_FAULT), OPERATOR_STATUS_FAULT);
            card.action = OPERATOR_ACTION_DEVICE_NOTICE;
            card.action_value = OPERATOR_DEVICE_FAULT_NOTICE;
        }
        else {
            const furnace_hmi_operator_device_component_t *part =
                &explorer->device_catalogue.components[ref->component];
            const furnace_hmi_operator_device_task_t *task = &part->tasks[ref->task];
            card.label = part->name;
            card.value = task->name;
            card.caption = task->remaining;
            device_card_status(&card, device_task_state_text(task->task_state),
                               device_task_status(task->task_state));
            card.action = OPERATOR_ACTION_DEVICE_TASK;
            card.action_value = ((int)ref->component << 8) | (int)ref->task;
        }
        if (create_card(explorer, grid, &card) == NULL) {
            return false;
        }
    }
    if (count == 0U &&
        !device_add_card_empty(grid, explorer->device_catalogue.component_count == 0U
            ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_NO_COMPONENTS)
            : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_NO_TASKS))) {
        return false;
    }
    return device_add_footer(explorer, body, (uint16_t)count, OPERATOR_DEVICE_CARD_PAGE_SIZE);
}

static bool device_build_history(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *body
)
{
    if (!device_add_toolbar(
            explorer, body, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SERVICE_HISTORY),
            false, false, 0U)) {
        return false;
    }
    const uint16_t count = (uint16_t)device_history_count(explorer);
    lv_obj_t *grid = device_create_card_page(body, count);
    if (grid == NULL) {
        return false;
    }
    const uint16_t pages = (uint16_t)((count + OPERATOR_DEVICE_CARD_PAGE_SIZE - 1U) /
                                      OPERATOR_DEVICE_CARD_PAGE_SIZE);
    if (explorer->device_page >= pages) {
        explorer->device_page = (uint8_t)(pages - 1U);
    }
    const uint16_t first = (uint16_t)(explorer->device_page * OPERATOR_DEVICE_CARD_PAGE_SIZE);
    for (uint16_t index = first; index < count && index < first + OPERATOR_DEVICE_CARD_PAGE_SIZE; ++index) {
        const uint16_t slot = (uint16_t)(index - first);
        const size_t fixed = index - (size_t)explorer->service_record_count;
        const operator_card_t card = {
            .label = index < explorer->service_record_count
                ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_MAINTENANCE_RECORD)
                : fixed == 1U
                    ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_ACKNOWLEDGEMENT)
                    : fixed == 2U
                        ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_REPLACEMENT)
                        : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_INSPECTION),
            .value = device_history_title(explorer, index),
            .caption = device_history_detail(explorer, index),
            .edge = OPERATOR_TONE_NEUTRAL,
            .action = OPERATOR_ACTION_DEVICE_HISTORY,
            .action_value = index,
            .value_font = &furnace_hmi_font_semibold_18,
            .column = (uint8_t)(slot % 2U),
            .row = (uint8_t)(slot / 2U),
        };
        if (create_card(explorer, grid, &card) == NULL) {
            return false;
        }
    }
    return device_add_footer(explorer, body, count, OPERATOR_DEVICE_CARD_PAGE_SIZE);
}

static bool device_build_info(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *body
)
{
    if (!device_add_toolbar(
            explorer, body, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_INFO),
            false, false, 0U)) {
        return false;
    }
    lv_obj_t *grid = create_card_grid(body, 3U, 2U);
    if (grid == NULL) {
        return false;
    }
    char parts[48];
    (void)snprintf(parts, sizeof(parts),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CONFIGURED_PARTS_FORMAT),
                   (unsigned)explorer->device_catalogue.component_count);
    const char *values[][2] = {
        { ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_MODEL_VALUE),
          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SERIAL_VALUE) },
        { ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FIRMWARE_VERSION),
          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SCOPE_DISPLAY) },
        { ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FIRMWARE_VERSION),
          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_CONTROL_CPU) },
        { explorer->device_catalogue.revision, parts },
        { ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SUPPORT_VALUE),
          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_DOCUMENTS_CONTACTS) },
    };
    /* Three facts over Catalogue and a two-column Support card (web span 2). */
    for (uint8_t index = 0U; index < OPERATOR_DEVICE_INFO_COUNT; ++index) {
        const operator_card_t card = {
            .label = ui_string(device_info_label_ids[index]),
            .value = values[index][0],
            .caption = values[index][1],
            .edge = OPERATOR_TONE_NEUTRAL,
            .action = OPERATOR_ACTION_DEVICE_INFO,
            .action_value = index,
            .value_font = &furnace_hmi_font_semibold_18,
            .column = (uint8_t)(index % 3U),
            .row = (uint8_t)(index / 3U),
            .column_span = index == OPERATOR_DEVICE_INFO_SUPPORT ? 2U : 1U,
        };
        if (create_card(explorer, grid, &card) == NULL) {
            return false;
        }
    }
    return true;
}

static bool device_build_unavailable(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *body
)
{
    const uint8_t tab = explorer->device_tab < OPERATOR_DEVICE_TAB_COUNT
        ? explorer->device_tab : OPERATOR_DEVICE_TAB_OVERVIEW;
    return device_add_toolbar(explorer, body, ui_string(device_tab_ids[tab]),
                              false, false, 0U) &&
           device_add_empty(
               body, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_UNAVAILABLE));
}

static bool device_build(
    furnace_hmi_operator_screens_t *explorer
)
{
    lv_obj_set_flex_flow(explorer->content, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(explorer->content, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_row(explorer->content, 0, LV_PART_MAIN);
    lv_obj_t *rail = create_transparent_container(explorer->content);
    lv_obj_t *body = create_transparent_container(explorer->content);
    if (rail == NULL || body == NULL) {
        return false;
    }
    lv_obj_set_width(rail, nav_column_width(explorer));
    lv_obj_set_height(rail, lv_pct(100));
    lv_obj_set_flex_flow(rail, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(rail, 6, LV_PART_MAIN);
    lv_obj_set_width(body, 0);
    lv_obj_set_height(body, lv_pct(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 8, LV_PART_MAIN);
    for (uint8_t tab = 0U; tab < OPERATOR_DEVICE_TAB_COUNT; ++tab) {
        if (!device_add_category_button(explorer, rail, tab)) {
            return false;
        }
    }
    /* List tabs mark staleness in their footer ("Last known"); a banner above
     * five rows and the pager would push the footer off the page. */
    if (explorer->state != NULL &&
        explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE &&
        explorer->device_tab == OPERATOR_DEVICE_TAB_OVERVIEW &&
        create_label(body, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_STALE_BANNER),
                     &furnace_hmi_font_regular_14, OPERATOR_MUTED) == NULL) {
        return false;
    }
    /* M21-7c: the controller's log and health, each saying itself what it lacks. */
    simulate_diagnostics(explorer);
    if (explorer->history != NULL && explorer->device_tab == OPERATOR_DEVICE_TAB_COMPONENTS) {
        return device_build_controller_log(explorer, body);
    }
    if (explorer->device_tab == OPERATOR_DEVICE_TAB_HEALTH) {
        return explorer->health != NULL ? device_build_health(explorer, body)
                                        : device_build_unavailable(explorer, body);
    }
    /* Without the controller's catalogue and log there is nothing to verify: no assumed records. */
    if ((explorer->state != NULL &&
         explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE) ||
        !explorer->device_catalogue_known || !explorer->log_known) {
        return device_build_unavailable(explorer, body);
    }
    switch (explorer->device_tab) {
    case OPERATOR_DEVICE_TAB_OVERVIEW:
        return device_build_overview(explorer, body);
    case OPERATOR_DEVICE_TAB_COMPONENTS:
        return device_build_controller_log(explorer, body);
    case OPERATOR_DEVICE_TAB_NOTIFICATIONS:
        return device_build_maintenance(explorer, body);
    case OPERATOR_DEVICE_TAB_HISTORY:
        return device_build_history(explorer, body);
    case OPERATOR_DEVICE_TAB_INFO:
        return device_build_info(explorer, body);
    default:
        explorer->device_tab = OPERATOR_DEVICE_TAB_OVERVIEW;
        return device_build_overview(explorer, body);
    }
}

static void recording_duration_text(uint32_t ms, char *buffer, size_t capacity);
static void reference_text(char *buffer, size_t capacity, int32_t decicelsius);

/* ---- Programs > Run history (WI-H13; owner 2026-11-30; controller interface "Run records") -- */

/* RUN_RECORD session kinds and stage kinds (controller interface). */
#define OPERATOR_RUN_SESSION_MANUAL 2U
#define OPERATOR_RUN_STAGE_HEATING 1U
#define OPERATOR_RUN_STAGE_HOLD 2U

/* One simulated point every 6 min over a 4 h program: 40 points (labs only). */
#define OPERATOR_SIMULATED_TRACE_POINTS 40U
#define OPERATOR_SIMULATED_TRACE_MS 360000U

/*
 * The labs' controller keeps three runs: a completed program, a stopped Manual session and a
 * program cut by a restart (never resumed). Simulation values; names are the labs' programs.
 */
static void simulate_run_summary(furnace_hmi_controller_run_summary_t *s, uint32_t sequence, uint8_t kind,
                                 furnace_hmi_ui_string_id_t name, uint8_t outcome, uint8_t stages,
                                 int64_t start_minute)
{
    (void)memset(s, 0, sizeof(*s));
    s->sequence = sequence;
    s->state = FURNACE_HMI_RUN_RECORD_CLOSED;
    s->run_id = 100U + sequence;
    s->session_kind = kind;
    if (kind != OPERATOR_RUN_SESSION_MANUAL) {
        s->program_id = sequence == 3U ? 1U : 2U;
        s->program_revision = 1U;
        copy_text_bounded(s->program_name, sizeof(s->program_name), ui_string(name));
    }
    s->stage_count = stages;
    s->stage_index = (uint8_t)(stages > 0U ? stages - 1U : 0U);
    s->start_temperature = 250;
    s->start_wall_known = true;
    s->start_wall_ms = start_minute * 60000LL;
    s->run_elapsed_ms = (uint64_t)OPERATOR_SIMULATED_TRACE_POINTS * OPERATOR_SIMULATED_TRACE_MS;
    s->running_ms = s->run_elapsed_ms - 600000U;
    s->paused_ms = 600000U;
    s->outcome = outcome;
    s->trace_interval_ms = OPERATOR_SIMULATED_TRACE_MS;
    s->trace_count = (uint16_t)OPERATOR_SIMULATED_TRACE_POINTS;
}

static void simulate_run_records(furnace_hmi_operator_screens_t *explorer)
{
    furnace_hmi_controller_run_records_t *l = &explorer->simulated_run_records;
    (void)memset(l, 0, sizeof(*l));
    l->state = FURNACE_HMI_RUN_READ_DONE;
    l->stored = 3U;
    l->count = 3U;
    /* 2026-11-29 14:00, 2026-11-28 09:30 and 2026-11-27 07:15 UTC. */
    simulate_run_summary(&l->summaries[0], 3U, 1U, FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_EPOXY_1, 1U, 4U, 29932680LL);
    simulate_run_summary(&l->summaries[1], 2U, OPERATOR_RUN_SESSION_MANUAL, FURNACE_HMI_UI_STRING_COUNT, 3U, 1U,
                         29930970LL);
    simulate_run_summary(&l->summaries[2], 1U, 1U, FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_EPOXY_2,
                         FURNACE_HMI_RUN_OUTCOME_INTERRUPTED_BY_RESTART, 3U, 29929395LL);
    l->summaries[2].program_id = 99U; /* No longer in the simulated library. */
    explorer->run_records = l;
    explorer->run_record = &explorer->simulated_run_record;
}

/* The lab's controller opens a listed record at once: fixed historical data, independent of later edits. */
static void simulate_run_record(furnace_hmi_operator_screens_t *explorer, uint32_t sequence)
{
    furnace_hmi_controller_run_record_t *r = &explorer->simulated_run_record;
    const furnace_hmi_controller_run_records_t *l = &explorer->simulated_run_records;
    (void)memset(r, 0, sizeof(*r));
    r->state = FURNACE_HMI_RUN_READ_NOT_FOUND;
    for (uint8_t index = 0U; index < l->count; ++index) {
        if (l->summaries[index].sequence == sequence) {
            r->summary = l->summaries[index];
            r->state = FURNACE_HMI_RUN_READ_DONE;
        }
    }
    if (r->state != FURNACE_HMI_RUN_READ_DONE) {
        return;
    }
    static const int32_t targets[] = { 1200, 1200, 1500 };
    static const int32_t epoxy[] = { 400, 400, 600, 600 };
    const bool first = sequence == 3U;
    const uint32_t duration = first ? 3600000U : 4800000U;
    r->stage_count = r->summary.stage_count;
    for (uint8_t index = 0U; index < r->stage_count; ++index) {
        furnace_hmi_controller_run_stage_t *s = &r->stages[index];
        s->kind = index % 2U != 0U ? OPERATOR_RUN_STAGE_HOLD : OPERATOR_RUN_STAGE_HEATING;
        s->result = 3U; /* COMPLETED */
        s->target = first ? epoxy[index] : targets[index];
        s->entered_ms = (uint32_t)index * duration;
        s->finished_ms = s->entered_ms + duration;
        s->max_deviation = 8 + (int32_t)index * 3;
    }
    if (r->summary.outcome == FURNACE_HMI_RUN_OUTCOME_INTERRUPTED_BY_RESTART && r->stage_count > 0U) {
        r->stages[r->stage_count - 1U].result = 5U; /* ABANDONED */
    }
    r->trace_interval_ms = r->summary.trace_interval_ms;
    r->trace_count = r->summary.trace_count;
    for (uint16_t index = 0U; index < r->trace_count; ++index) {
        const int32_t setpoint = first ? (index < 10U ? 250 + (int32_t)index * 15 : index < 20U ? 400 :
                                           index < 30U ? 400 + ((int32_t)index - 20) * 20 : 600)
                               : index < 13U ? 250 + (int32_t)index * 73
                               : index < 26U ? 1200 : 1200 + ((int32_t)index - 26) * 25;
        furnace_hmi_controller_trace_point_t *p = &r->trace[index];
        p->setpoint = (int16_t)setpoint;
        p->low = (int16_t)(setpoint - 12 - (int32_t)(index % 3U) * 4);
        p->high = (int16_t)(setpoint + 6 + (int32_t)(index % 4U) * 3);
    }
}

static furnace_hmi_ui_string_id_t run_outcome_text(const furnace_hmi_controller_run_summary_t *s)
{
    static const furnace_hmi_ui_string_id_t outcomes[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_ACTIVE, FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_COMPLETED,
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_DEVIATIONS, FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_STOPPED,
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_FAULT, FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_PROTECTION,
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_CRITICAL, FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_RUNTIME_LIMIT,
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_MANUAL_TIME, FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_RESTART,
    };
    return s->outcome < sizeof(outcomes) / sizeof(outcomes[0]) ? outcomes[s->outcome] : FURNACE_HMI_UI_STRING_COUNT;
}

static void run_outcome(const furnace_hmi_controller_run_summary_t *s, char *buffer, size_t capacity)
{
    const furnace_hmi_ui_string_id_t id = run_outcome_text(s);
    if (id != FURNACE_HMI_UI_STRING_COUNT) {
        copy_text_bounded(buffer, capacity, ui_string(id));
    } else {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_CODE_FORMAT),
                       (unsigned int)s->outcome);
    }
}

static void run_name(const furnace_hmi_controller_run_summary_t *s, char *buffer, size_t capacity)
{
    copy_text_bounded(buffer, capacity, s->session_kind == OPERATOR_RUN_SESSION_MANUAL || s->program_name[0] == '\0'
                                            ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_MANUAL)
                                            : s->program_name);
}

/* "45 min", "2 h 05 min" (minutes rounded down). */
static void run_duration(uint64_t ms, char *buffer, size_t capacity)
{
    const uint64_t minutes = ms / 60000U;
    if (minutes < 60U) {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_DURATION_MINUTES_FORMAT),
                       (unsigned int)minutes);
    } else {
        const uint64_t hours = minutes / 60U;
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_DURATION_HOURS_FORMAT),
                       (unsigned int)(hours > UINT32_MAX ? UINT32_MAX : hours), (unsigned int)(minutes % 60U));
    }
}

/* The Start's date and time on the controller's clock, or that it was not set. */
static void run_started(const furnace_hmi_operator_screens_t *explorer, const furnace_hmi_controller_run_summary_t *s,
                        char *buffer, size_t capacity)
{
    const int64_t minute = s->start_wall_ms / 60000;
    if (!s->start_wall_known || minute < 0 || minute > INT32_MAX) {
        copy_text_bounded(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_TIME_UNKNOWN));
        return;
    }
    const furnace_hmi_operator_clock_t at = civil_from_minute((int32_t)minute);
    char date[48];
    char time_text[24];
    format_short_date(explorer, date, sizeof(date), &at);
    format_clock_time(time_text, sizeof(time_text), &at, explorer->settings_candidate_24_hour);
    (void)snprintf(buffer, capacity, "%s %s", date, time_text);
}

static operator_status_t run_tone(const furnace_hmi_controller_run_summary_t *s)
{
    switch (s->outcome) {
    case 1U:
    case 8U:
        return OPERATOR_STATUS_OK;
    case 2U:
    case 3U:
    case 7U:
        return OPERATOR_STATUS_DUE;
    case 0U:
        return OPERATOR_STATUS_NEUTRAL;
    default:
        return OPERATOR_STATUS_FAULT;
    }
}

/* Back, the page title, a spacer: the run pages' toolbar; the caller adds its own buttons. */
static lv_obj_t *run_toolbar(furnace_hmi_operator_screens_t *explorer, operator_action_t back_action, const char *title)
{
    lv_obj_t *toolbar = create_transparent_container(explorer->content);
    if (toolbar == NULL) {
        return NULL;
    }
    lv_obj_set_size(toolbar, lv_pct(100), 48);
    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(toolbar, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *back = create_page_button(explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK),
                                        OPERATOR_TONE_NAV, back_action, 0);
    lv_obj_t *label = create_label(toolbar, title, &furnace_hmi_font_regular_24, OPERATOR_TEXT);
    if (back == NULL || label == NULL) {
        return NULL;
    }
    lv_obj_set_width(back, 95);
    lv_obj_set_width(label, 0);
    lv_obj_set_flex_grow(label, 1);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    return toolbar;
}

static bool run_note(lv_obj_t *parent, const char *text)
{
    return create_label(parent, text, &furnace_hmi_font_regular_16, OPERATOR_MUTED) != NULL;
}

static bool build_run_history(furnace_hmi_operator_screens_t *explorer)
{
    /* Opening the page lists the records (the labs simulate them). */
    if (!explorer->run_history_shown) {
        explorer->run_history_shown = true;
        explorer->run_records_read_wanted = !explorer->simulated_responses;
    }
    lv_obj_set_flex_flow(explorer->content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(explorer->content, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *toolbar = run_toolbar(explorer, OPERATOR_ACTION_BACK_PROGRAMS,
                                    ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY));
    if (toolbar == NULL) {
        return false;
    }
    const furnace_hmi_controller_run_records_t *l = explorer->run_records;
    if (!explorer->simulated_responses) {
        lv_obj_t *refresh = create_page_button(explorer, toolbar, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_REFRESH),
                                               OPERATOR_TONE_TILE, OPERATOR_ACTION_RUN_HISTORY_REFRESH, 0);
        if (refresh == NULL) {
            return false;
        }
        lv_obj_set_width(refresh, 150);
        if (l != NULL && l->reading) {
            lv_obj_add_state(refresh, LV_STATE_DISABLED);
        }
    }
    const uint8_t count = l == NULL ? 0U
                        : l->count < FURNACE_HMI_CONTROLLER_RUN_RECORDS ? l->count : FURNACE_HMI_CONTROLLER_RUN_RECORDS;
    char note[96];
    if (l == NULL || (count == 0U && l->state == FURNACE_HMI_RUN_READ_NONE)) {
        return run_note(explorer->content,
                        ui_string(l != NULL && l->reading ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_READING
                                                          : FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_NOT_READ));
    }
    if (count == 0U) {
        const furnace_hmi_ui_string_id_t id = l->state == FURNACE_HMI_RUN_READ_UNAVAILABLE
                                                  ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_UNAVAILABLE
                                              : l->state == FURNACE_HMI_RUN_READ_FAILED
                                                  ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_FAILED
                                                  : FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_EMPTY;
        return run_note(explorer->content, ui_string(id));
    }
    lv_obj_t *list = create_transparent_container(explorer->content);
    if (list == NULL) {
        return false;
    }
    lv_obj_set_width(list, lv_pct(100));
    lv_obj_set_height(list, 1);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    for (uint8_t index = 0U; index < count; ++index) {
        const furnace_hmi_controller_run_summary_t *s = &l->summaries[index];
        char when[80];
        char name[sizeof(((furnace_hmi_controller_run_summary_t *)0)->program_name)];
        char outcome[64];
        char duration[32];
        char text[256];
        run_started(explorer, s, when, sizeof(when));
        run_name(s, name, sizeof(name));
        run_outcome(s, outcome, sizeof(outcome));
        run_duration(s->run_elapsed_ms, duration, sizeof(duration));
        (void)snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_ROW_FORMAT), name, outcome,
                       duration);
        if (!log_row(explorer, list, s->outcome == 0U ? FURNACE_HMI_ICON_PLAY : FURNACE_HMI_ICON_HISTORY, run_tone(s),
                     when, text, OPERATOR_ACTION_OPEN_RUN_RECORD, (int)index)) {
            return false;
        }
    }
    if (l->stored > count) {
        (void)snprintf(note, sizeof(note), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_MORE_FORMAT),
                       (unsigned int)count, (unsigned int)l->stored);
        if (!run_note(explorer->content, note)) {
            return false;
        }
    }
    const furnace_hmi_ui_string_id_t status = l->reading ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_UPDATING
                                            : l->interrupted ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_INTERRUPTED
                                            : l->state == FURNACE_HMI_RUN_READ_FAILED
                                                ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_FAILED
                                                : FURNACE_HMI_UI_STRING_COUNT;
    return status == FURNACE_HMI_UI_STRING_COUNT || run_note(explorer->content, ui_string(status));
}

/* A labelled fact of the open record, one per row of the facts column. */
static bool run_fact(lv_obj_t *column, const char *label, const char *value)
{
    lv_obj_t *caption = create_label(column, label, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    lv_obj_t *text = create_label(column, value, &furnace_hmi_font_regular_16, OPERATOR_TEXT);
    if (caption == NULL || text == NULL) {
        return false;
    }
    lv_obj_set_width(text, lv_pct(100));
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    return true;
}

/* The trace as a chart: the setpoint, and the highest and lowest valid temperature per point. */
static bool run_trace_chart(lv_obj_t *parent, const furnace_hmi_controller_run_record_t *r)
{
    const uint16_t count = r->trace_count < FURNACE_HMI_CONTROLLER_TRACE_POINTS ? r->trace_count
                                                                                : FURNACE_HMI_CONTROLLER_TRACE_POINTS;
    int32_t low = INT32_MAX;
    int32_t high = INT32_MIN;
    for (uint16_t index = 0U; index < count; ++index) {
        const int16_t values[] = { r->trace[index].low, r->trace[index].high, r->trace[index].setpoint };
        for (size_t v = 0U; v < sizeof(values) / sizeof(values[0]); ++v) {
            if (values[v] != FURNACE_HMI_TRACE_NO_VALUE) {
                low = values[v] < low ? values[v] : low;
                high = values[v] > high ? values[v] : high;
            }
        }
    }
    if (count == 0U || low > high) {
        return run_note(parent, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_TRACE_EMPTY));
    }
    /* Whole 10 °C steps around the values (0.1 °C units). */
    low = (low / 100 - (low < 0 ? 1 : 0)) * 100;
    high = (high / 100 + 1) * 100;
    lv_obj_t *chart = lv_chart_create(parent);
    if (chart == NULL) {
        return false;
    }
    operator_theme_panel(chart);
    lv_obj_set_width(chart, lv_pct(100));
    lv_obj_set_height(chart, 1);
    lv_obj_set_flex_grow(chart, 1);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, count > 1U ? count : 2U);
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_PRIMARY_Y, low, high);
    lv_chart_set_div_line_count(chart, 5, 0);
    lv_obj_set_style_line_color(chart, OPERATOR_GRAPH_GRID, LV_PART_MAIN);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR); /* no point markers */
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    lv_chart_series_t *setpoint = lv_chart_add_series(chart, OPERATOR_PLANNED, LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_series_t *highest = lv_chart_add_series(chart, OPERATOR_THEME_AMBER, LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_series_t *lowest = lv_chart_add_series(chart, OPERATOR_MUTED, LV_CHART_AXIS_PRIMARY_Y);
    if (setpoint == NULL || highest == NULL || lowest == NULL) {
        return false;
    }
    for (uint16_t index = 0U; index < count; ++index) {
        const furnace_hmi_controller_trace_point_t *p = &r->trace[index];
        lv_chart_set_next_value(chart, setpoint, p->setpoint == FURNACE_HMI_TRACE_NO_VALUE ? LV_CHART_POINT_NONE : p->setpoint);
        lv_chart_set_next_value(chart, highest, p->high == FURNACE_HMI_TRACE_NO_VALUE ? LV_CHART_POINT_NONE : p->high);
        lv_chart_set_next_value(chart, lowest, p->low == FURNACE_HMI_TRACE_NO_VALUE ? LV_CHART_POINT_NONE : p->low);
    }
    if (count == 1U) {
        lv_chart_set_next_value(chart, setpoint, LV_CHART_POINT_NONE);
        lv_chart_set_next_value(chart, highest, LV_CHART_POINT_NONE);
        lv_chart_set_next_value(chart, lowest, LV_CHART_POINT_NONE);
    }
    lv_chart_refresh(chart);
    char range[64];
    char from[16];
    char to[16];
    format_decicelsius(low, from, sizeof(from));
    format_decicelsius(high, to, sizeof(to));
    (void)snprintf(range, sizeof(range), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_RANGE_FORMAT), from, to);
    return create_label(parent, range, &furnace_hmi_font_regular_13, OPERATOR_MUTED) != NULL &&
           create_label(parent, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_TRACE_LEGEND), &furnace_hmi_font_regular_13,
                        OPERATOR_MUTED) != NULL;
}

static void run_stage_result(uint8_t result, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t results[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_NOT_REACHED, FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_SKIPPED,
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_ACTIVE, FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_COMPLETED,
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_ALREADY_REACHED, FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_ABANDONED,
    };
    if (result < sizeof(results) / sizeof(results[0])) {
        copy_text_bounded(buffer, capacity, ui_string(results[result]));
    } else {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_RESULT_FORMAT),
                       (unsigned int)result);
    }
}

static bool run_stage_rows(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list,
                           const furnace_hmi_controller_run_record_t *r)
{
    if (r->stage_count == 0U) {
        return run_note(list, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_NO_STAGES));
    }
    for (uint8_t index = 0U; index < r->stage_count && index < FURNACE_HMI_CONTROLLER_RUN_STAGES; ++index) {
        const furnace_hmi_controller_run_stage_t *s = &r->stages[index];
        char target[16];
        char title[64];
        char result[48];
        char duration[32];
        char deviation[16];
        char detail[160];
        format_decicelsius(s->target, target, sizeof(target));
        if (s->kind == OPERATOR_RUN_STAGE_HEATING || s->kind == OPERATOR_RUN_STAGE_HOLD) {
            (void)snprintf(title, sizeof(title),
                           ui_string(s->kind == OPERATOR_RUN_STAGE_HEATING ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_HEATING_FORMAT
                                                                          : FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_HOLD_FORMAT),
                           (unsigned int)(index + 1U), target);
        } else {
            (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_OTHER_FORMAT),
                           (unsigned int)(index + 1U), (unsigned int)s->kind);
        }
        run_stage_result(s->result, result, sizeof(result));
        run_duration(s->finished_ms > s->entered_ms ? (uint64_t)(s->finished_ms - s->entered_ms) : 0U, duration,
                     sizeof(duration));
        format_decicelsius(s->max_deviation, deviation, sizeof(deviation));
        (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_DETAIL_FORMAT), result,
                       duration, deviation);
        const operator_status_t tone = s->result == 5U ? OPERATOR_STATUS_FAULT
                                     : s->result == 3U || s->result == 4U ? OPERATOR_STATUS_OK : OPERATOR_STATUS_NEUTRAL;
        if (!log_row(explorer, list, s->kind == OPERATOR_RUN_STAGE_HOLD ? FURNACE_HMI_ICON_CLOCK : FURNACE_HMI_ICON_CHART,
                     tone, title, detail, OPERATOR_ACTION_RUN_STAGE_ROW, (int)index)) {
            return false;
        }
    }
    return true;
}

/* WI-H14. Resolve again on tap. Only authored data from this exact revision can seed a draft. */
static const furnace_hmi_operator_program_t *run_source(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_controller_run_record_t *r = explorer->run_record;
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    if (r == NULL || r->reading || r->interrupted || r->state != FURNACE_HMI_RUN_READ_DONE ||
        r->summary.sequence == 0U || r->summary.sequence != explorer->run_record_open_sequence ||
        (r->summary.state != FURNACE_HMI_RUN_RECORD_ENDED && r->summary.state != FURNACE_HMI_RUN_RECORD_CLOSED) ||
        r->summary.session_kind != 1U ||
        r->summary.program_id == 0U || r->summary.program_revision == 0U ||
        r->stage_count == 0U || r->stage_count != r->summary.stage_count ||
        !state_is_current(state) || state->run_state == FURNACE_HMI_RUN_STATE_FAULT ||
        (state->run_state != FURNACE_HMI_RUN_STATE_IDLE && state->run_state != FURNACE_HMI_RUN_STATE_COMPLETE &&
         state->run_phase != FURNACE_HMI_RUN_PHASE_COOLING) ||
        !editing_offered(explorer) || r->stage_count > explorer->program_limits.max_stages ||
        !explorer->library_known || explorer->library_updating ||
        (!explorer->simulated_responses && explorer->library_state != FURNACE_HMI_OPERATOR_LIBRARY_CURRENT)) {
        return NULL;
    }
    for (size_t slot = 0U; slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS; ++slot) {
        const furnace_hmi_operator_program_t *p = &explorer->programs[slot];
        if (program_listed(explorer, slot) && p->id == r->summary.program_id &&
            p->revision == r->summary.program_revision && !p->damaged && !p->inexact &&
            p->stage_count == r->stage_count) {
            return p;
        }
    }
    return NULL;
}

static bool build_run_record(furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_controller_run_record_t *r = explorer->run_record;
    char name[sizeof(((furnace_hmi_controller_run_summary_t *)0)->program_name)];
    if (r != NULL && (explorer->simulated_responses || r->summary.sequence == explorer->run_record_open_sequence)) {
        run_name(&r->summary, name, sizeof(name));
    } else {
        copy_text_bounded(name, sizeof(name), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY));
    }
    lv_obj_set_flex_flow(explorer->content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(explorer->content, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *toolbar = run_toolbar(explorer, OPERATOR_ACTION_RUN_HISTORY, name);
    if (toolbar == NULL) {
        return false;
    }
    /* Until the host's record is the one asked for, the previous one is not shown as this one. */
    const bool other = r != NULL && !explorer->simulated_responses &&
                       r->summary.sequence != explorer->run_record_open_sequence;
    if (r == NULL || other || r->reading || r->state != FURNACE_HMI_RUN_READ_DONE) {
        const furnace_hmi_ui_string_id_t id = r == NULL || other || r->reading || r->state == FURNACE_HMI_RUN_READ_NONE
                                                  ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_RECORD_READING
                                              : r->state == FURNACE_HMI_RUN_READ_NOT_FOUND
                                                  ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_RECORD_NOT_FOUND
                                              : r->state == FURNACE_HMI_RUN_READ_UNAVAILABLE
                                                  ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_RECORD_UNAVAILABLE
                                                  : FURNACE_HMI_UI_STRING_UI_LAB_RUN_RECORD_FAILED;
        if (r != NULL && r->interrupted &&
            !run_note(explorer->content, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_RECORD_INTERRUPTED))) {
            return false;
        }
        return run_note(explorer->content, ui_string(id));
    }
    /* Trace or Stages: two views of the one record. */
    const struct {
        furnace_hmi_ui_string_id_t text;
        bool stages;
    } views[] = { { FURNACE_HMI_UI_STRING_UI_LAB_RUN_TRACE, false }, { FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGES, true } };
    for (size_t index = 0U; index < sizeof(views) / sizeof(views[0]); ++index) {
        lv_obj_t *button = create_page_button(explorer, toolbar, ui_string(views[index].text),
                                              explorer->run_record_stages_view == views[index].stages
                                                  ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET,
                                              OPERATOR_ACTION_RUN_RECORD_VIEW, views[index].stages ? 1 : 0);
        if (button == NULL) {
            return false;
        }
        lv_obj_set_width(button, 130);
    }
    lv_obj_t *columns = create_transparent_container(explorer->content);
    if (columns == NULL) {
        return false;
    }
    lv_obj_set_width(columns, lv_pct(100));
    lv_obj_set_height(columns, 1);
    lv_obj_set_flex_grow(columns, 1);
    lv_obj_set_flex_flow(columns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(columns, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *body = create_transparent_container(columns);
    /* The facts beside the trace; the stages take the whole width. */
    lv_obj_t *facts = explorer->run_record_stages_view ? NULL : create_panel(columns, false);
    if (body == NULL || (facts == NULL && !explorer->run_record_stages_view)) {
        return false;
    }
    lv_obj_set_width(body, 0);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_height(body, lv_pct(100));
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 4, LV_PART_MAIN);
    if (run_source(explorer) != NULL) {
        lv_obj_t *reuse = create_page_button(explorer, body, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_REUSE),
                                             OPERATOR_TONE_QUIET, OPERATOR_ACTION_RUN_REUSE, 0);
        if (reuse == NULL) {
            return false;
        }
        lv_obj_set_width(reuse, lv_pct(100));
    } else if (!run_note(body, ui_string(r->summary.session_kind == OPERATOR_RUN_SESSION_MANUAL
                                                     ? FURNACE_HMI_UI_STRING_UI_LAB_RUN_MANUAL_ONLY
                                                     : FURNACE_HMI_UI_STRING_UI_LAB_RUN_NO_SOURCE))) {
        return false;
    }
    if (explorer->run_record_stages_view) {
        lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
        return run_stage_rows(explorer, body, r);
    }
    lv_obj_set_size(facts, 230, lv_pct(100));
    lv_obj_set_flex_flow(facts, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(facts, 2, LV_PART_MAIN);
    {
        char interval[32];
        char caption[96];
        recording_duration_text(r->trace_interval_ms, interval, sizeof(interval));
        (void)snprintf(caption, sizeof(caption), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_TRACE_CAPTION_FORMAT), interval);
        if (create_label(body, caption, &furnace_hmi_font_regular_13, OPERATOR_MUTED) == NULL || !run_trace_chart(body, r)) {
            return false;
        }
    }
    const furnace_hmi_controller_run_summary_t *s = &r->summary;
    static const furnace_hmi_ui_string_id_t states[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_STATE_ACTIVE, FURNACE_HMI_UI_STRING_UI_LAB_RUN_STATE_ENDED,
        FURNACE_HMI_UI_STRING_UI_LAB_RUN_STATE_CLOSED,
    };
    char started[80];
    char outcome[64];
    char elapsed[32];
    char running[32];
    char paused[32];
    char start_temperature[24];
    run_started(explorer, s, started, sizeof(started));
    run_outcome(s, outcome, sizeof(outcome));
    run_duration(s->run_elapsed_ms, elapsed, sizeof(elapsed));
    run_duration(s->running_ms, running, sizeof(running));
    run_duration(s->paused_ms, paused, sizeof(paused));
    reference_text(start_temperature, sizeof(start_temperature), s->start_temperature);
    return run_fact(facts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STARTED), started) &&
           run_fact(facts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME), outcome) &&
           run_fact(facts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_ELAPSED), elapsed) &&
           run_fact(facts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_RUNNING_TIME), running) &&
           run_fact(facts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_PAUSED_TIME), paused) &&
           run_fact(facts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_START_TEMPERATURE), start_temperature) &&
           (s->state < FURNACE_HMI_RUN_RECORD_ACTIVE || s->state > FURNACE_HMI_RUN_RECORD_CLOSED ||
            run_fact(facts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STATE), ui_string(states[s->state - 1U])));
}

/* Open the listed record at index: the host reads it, or the labs' controller answers at once. */
static void open_run_record(furnace_hmi_operator_screens_t *explorer, int index)
{
    const furnace_hmi_controller_run_records_t *l = explorer->run_records;
    if (l == NULL || index < 0 || index >= (int)l->count || index >= (int)FURNACE_HMI_CONTROLLER_RUN_RECORDS) {
        return;
    }
    const uint32_t sequence = l->summaries[index].sequence;
    explorer->run_record_open_sequence = sequence;
    explorer->run_record_stages_view = false;
    if (explorer->simulated_responses) {
        simulate_run_record(explorer, sequence);
    } else {
        explorer->run_record_open_wanted = true;
    }
    (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD);
}

static bool build_device(furnace_hmi_operator_screens_t *explorer)
{
    return device_build(explorer);
}

enum {
    OPERATOR_SETTINGS_TAB_DISPLAY = 0,
    OPERATOR_SETTINGS_TAB_TIME,
    OPERATOR_SETTINGS_TAB_CONNECTIONS,
    OPERATOR_SETTINGS_TAB_SYSTEM,
    /* M21-7d (interface Q17): after System, so the earlier categories keep their numbers. */
    OPERATOR_SETTINGS_TAB_PROGRAMS,
    /* WI-H13 (owner 2026-11-30): the controller's recording settings, last for the same reason. */
    OPERATOR_SETTINGS_TAB_RECORDING,
    OPERATOR_SETTINGS_TAB_COUNT,
};

enum {
    OPERATOR_SETTINGS_NUMBER_BRIGHTNESS = 0,
    OPERATOR_SETTINGS_NUMBER_DIM,
    OPERATOR_SETTINGS_NUMBER_COUNT,
};

static const furnace_hmi_ui_string_id_t settings_tab_ids[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DISPLAY_INTERACTION,
    FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_TIME,
    FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CONNECTIONS,
    FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SYSTEM,
    FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_PROGRAMS,
    FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RECORDING,
};

/* Connections is listed only when the controller reports server/Bluetooth enabled. */
static bool settings_tab_available(const furnace_hmi_operator_screens_t *explorer, uint8_t tab)
{
    return tab < OPERATOR_SETTINGS_TAB_COUNT &&
           (tab != OPERATOR_SETTINGS_TAB_CONNECTIONS || explorer->settings_connections_enabled);
}

static bool settings_dirty(const furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL) {
        return false;
    }
    for (size_t index = 0U; index < OPERATOR_SETTINGS_NUMBER_COUNT; ++index) {
        if (explorer->settings_saved_numeric[index] != explorer->settings_candidate_numeric[index]) {
            return true;
        }
    }
    return explorer->settings_saved_reduced_motion != explorer->settings_candidate_reduced_motion ||
           explorer->settings_saved_running_view != explorer->settings_candidate_running_view ||
           explorer->settings_saved_24_hour != explorer->settings_candidate_24_hour ||
           explorer->settings_saved_date_format != explorer->settings_candidate_date_format ||
           explorer->settings_saved_theme != explorer->settings_candidate_theme ||
           explorer->settings_saved_language != explorer->settings_candidate_language;
}

static void settings_copy_candidate_to_saved(furnace_hmi_operator_screens_t *explorer)
{
    memcpy(explorer->settings_saved_numeric, explorer->settings_candidate_numeric,
           sizeof(explorer->settings_saved_numeric));
    explorer->settings_saved_reduced_motion = explorer->settings_candidate_reduced_motion;
    explorer->settings_saved_running_view = explorer->settings_candidate_running_view;
    explorer->settings_saved_24_hour = explorer->settings_candidate_24_hour;
    explorer->settings_saved_date_format = explorer->settings_candidate_date_format;
    explorer->settings_saved_theme = explorer->settings_candidate_theme;
    explorer->settings_saved_language = explorer->settings_candidate_language;
}

static void settings_restore_saved(furnace_hmi_operator_screens_t *explorer)
{
    memcpy(explorer->settings_candidate_numeric, explorer->settings_saved_numeric,
           sizeof(explorer->settings_candidate_numeric));
    explorer->settings_candidate_reduced_motion = explorer->settings_saved_reduced_motion;
    explorer->settings_candidate_running_view = explorer->settings_saved_running_view;
    explorer->settings_candidate_24_hour = explorer->settings_saved_24_hour;
    explorer->settings_candidate_date_format = explorer->settings_saved_date_format;
    explorer->settings_candidate_theme = explorer->settings_saved_theme;
    explorer->settings_candidate_language = explorer->settings_saved_language;
}

/* Theme and language preview while edited: the unsaved choice is shown at
 * once; Discard and Reset show the restored one. A change restyles and
 * relabels everything (GUI context); otherwise only the page is rebuilt. */
static bool settings_apply_presentation(furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_theme_id_t theme = (furnace_hmi_theme_id_t)explorer->settings_candidate_theme;
    const furnace_hmi_ui_language_t language = (furnace_hmi_ui_language_t)explorer->settings_candidate_language;
    if (operator_theme_selected() == theme && furnace_hmi_ui_language() == language) {
        return rebuild_page(explorer);
    }
    (void)operator_theme_select(theme);
    (void)furnace_hmi_ui_set_language(language);
    return furnace_hmi_operator_screens_refresh_presentation(explorer);
}

/* Theme and Language are choices only when there is more than one. */
static bool settings_theme_choice_available(void)
{
    return furnace_hmi_theme((furnace_hmi_theme_id_t)1) != NULL;
}

static bool settings_language_choice_available(void)
{
    return furnace_hmi_ui_language_tag((furnace_hmi_ui_language_t)1) != NULL;
}

static const char *settings_running_view_text(uint8_t view)
{
    static const furnace_hmi_ui_string_id_t ids[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_GRAPH,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SPLIT,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_FURNACE,
    };
    return ui_string(ids[view % 3U]);
}

static const char *settings_tab_subtitle(uint8_t tab)
{
    static const furnace_hmi_ui_string_id_t ids[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SUBTITLE_DISPLAY,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SUBTITLE_TIME,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SUBTITLE_CONNECTIONS,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SUBTITLE_SYSTEM,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SUBTITLE_PROGRAMS,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SUBTITLE_RECORDING,
    };
    return ui_string(ids[tab % OPERATOR_SETTINGS_TAB_COUNT]);
}

/* Brightness: ten 10 % steps, 10-100 %. */
#define OPERATOR_SETTINGS_BRIGHTNESS_MIN 10
#define OPERATOR_SETTINGS_BRIGHTNESS_MAX 100
#define OPERATOR_SETTINGS_BRIGHTNESS_STEP 10

/* Choice dialogs: Dim when idle and Default Running view. */
enum {
    OPERATOR_SETTINGS_CHOICE_DIM = 0,
    OPERATOR_SETTINGS_CHOICE_VIEW,
    OPERATOR_SETTINGS_CHOICE_THEME,
    OPERATOR_SETTINGS_CHOICE_LANGUAGE,
    OPERATOR_SETTINGS_CHOICE_DATE_FORMAT,
    OPERATOR_SETTINGS_CHOICE_COUNT,
};

/* Idle dim delays in minutes; 0 is Off. */
static const uint8_t settings_dim_choices[] = { 0U, 1U, 2U, 5U, 10U, 30U };

static void format_dim_minutes(char *buffer, size_t capacity, int32_t minutes)
{
    if (minutes <= 0) {
        (void)snprintf(buffer, capacity, "%s", ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_OFF));
    }
    else {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_MINUTES_FORMAT),
                       (unsigned)minutes);
    }
}

static uint8_t settings_choice_count(uint8_t kind)
{
    switch (kind) {
    case OPERATOR_SETTINGS_CHOICE_DIM:
        return (uint8_t)(sizeof(settings_dim_choices) / sizeof(settings_dim_choices[0]));
    case OPERATOR_SETTINGS_CHOICE_THEME:
        return (uint8_t)FURNACE_HMI_THEME_COUNT;
    case OPERATOR_SETTINGS_CHOICE_LANGUAGE:
        return (uint8_t)FURNACE_HMI_UI_LANGUAGE_COUNT;
    case OPERATOR_SETTINGS_CHOICE_DATE_FORMAT:
        return 5U;
    default:
        return 3U;
    }
}

static void settings_apply_choice(
    furnace_hmi_operator_screens_t *explorer,
    uint8_t kind,
    uint8_t index
)
{
    if (index >= settings_choice_count(kind)) {
        return;
    }
    switch (kind) {
    case OPERATOR_SETTINGS_CHOICE_DIM:
        explorer->settings_candidate_numeric[OPERATOR_SETTINGS_NUMBER_DIM] = settings_dim_choices[index];
        break;
    case OPERATOR_SETTINGS_CHOICE_THEME:
        explorer->settings_candidate_theme = index;
        break;
    case OPERATOR_SETTINGS_CHOICE_LANGUAGE:
        explorer->settings_candidate_language = index;
        break;
    case OPERATOR_SETTINGS_CHOICE_DATE_FORMAT:
        explorer->settings_candidate_date_format = index;
        break;
    default:
        explorer->settings_candidate_running_view = index;
        break;
    }
}

/* ---- Simulated controller clock ------------------------------------------- */
enum {
    OPERATOR_CLOCK_DAY = 0,
    OPERATOR_CLOCK_MONTH,
    OPERATOR_CLOCK_YEAR,
    OPERATOR_CLOCK_HOUR,
    OPERATOR_CLOCK_MINUTE,
    OPERATOR_CLOCK_AM_PM,
    OPERATOR_CLOCK_FIELD_COUNT,
};

/* The controller accepts 2025 to 2099 UTC (M21-7e, owner O3): the picker offers no other year. */
#define OPERATOR_CLOCK_YEAR_MIN 2025
#define OPERATOR_CLOCK_YEAR_MAX 2099

static uint8_t clock_days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t days[] = { 31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U };
    const bool leap = (year % 4U == 0U && year % 100U != 0U) || year % 400U == 0U;
    if (month == 2U && leap) {
        return 29U;
    }
    return month >= 1U && month <= 12U ? days[month - 1U] : 31U;
}

/* Day of the week, 0 = Sunday (Sakamoto's method). */
static uint8_t clock_weekday(const furnace_hmi_operator_clock_t *clock)
{
    static const uint8_t offsets[] = { 0U, 3U, 2U, 5U, 0U, 3U, 5U, 1U, 4U, 6U, 2U, 4U };
    const unsigned year = clock->month < 3U ? clock->year - 1U : clock->year;
    return (uint8_t)((year + year / 4U - year / 100U + year / 400U +
                      offsets[(clock->month + 11U) % 12U] + clock->day) % 7U);
}

static uint8_t clock_wrap(int value, int minimum, int maximum)
{
    return (uint8_t)(value < minimum ? maximum : value > maximum ? minimum : value);
}

/* Step one field of the dialog draft; a shorter month or a non-leap year pulls
 * the day back (31 Jan -> 28 Feb). Hours, minutes and days wrap; years clamp. */
static void clock_step(furnace_hmi_operator_clock_t *clock, uint8_t field, int direction)
{
    switch (field) {
    case OPERATOR_CLOCK_DAY:
        clock->day = clock_wrap(clock->day + direction, 1, clock_days_in_month(clock->year, clock->month));
        break;
    case OPERATOR_CLOCK_MONTH:
        clock->month = clock_wrap(clock->month + direction, 1, 12);
        break;
    case OPERATOR_CLOCK_YEAR: {
        const int year = (int)clock->year + direction;
        clock->year = (uint16_t)(year < OPERATOR_CLOCK_YEAR_MIN ? OPERATOR_CLOCK_YEAR_MIN
                                 : year > OPERATOR_CLOCK_YEAR_MAX ? OPERATOR_CLOCK_YEAR_MAX : year);
        break;
    }
    case OPERATOR_CLOCK_HOUR:
        clock->hour = clock_wrap(clock->hour + direction, 0, 23);
        break;
    case OPERATOR_CLOCK_MINUTE:
        clock->minute = clock_wrap(clock->minute + direction, 0, 59);
        break;
    case OPERATOR_CLOCK_AM_PM:
        clock->hour = (uint8_t)((clock->hour + 12U) % 24U);
        break;
    default:
        break;
    }
    const uint8_t last = clock_days_in_month(clock->year, clock->month);
    if (clock->day > last) {
        clock->day = last;
    }
}

static const char *clock_month_text(uint8_t month)
{
    static const furnace_hmi_ui_string_id_t ids[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_MONTH_JAN, FURNACE_HMI_UI_STRING_UI_LAB_MONTH_FEB,
        FURNACE_HMI_UI_STRING_UI_LAB_MONTH_MAR, FURNACE_HMI_UI_STRING_UI_LAB_MONTH_APR,
        FURNACE_HMI_UI_STRING_UI_LAB_MONTH_MAY, FURNACE_HMI_UI_STRING_UI_LAB_MONTH_JUN,
        FURNACE_HMI_UI_STRING_UI_LAB_MONTH_JUL, FURNACE_HMI_UI_STRING_UI_LAB_MONTH_AUG,
        FURNACE_HMI_UI_STRING_UI_LAB_MONTH_SEP, FURNACE_HMI_UI_STRING_UI_LAB_MONTH_OCT,
        FURNACE_HMI_UI_STRING_UI_LAB_MONTH_NOV, FURNACE_HMI_UI_STRING_UI_LAB_MONTH_DEC,
    };
    return ui_string(ids[(month + 11U) % 12U]);
}

static void format_clock_hour(char *buffer, size_t capacity, uint8_t hour, bool twenty_four_hour)
{
    if (twenty_four_hour) {
        (void)snprintf(buffer, capacity, "%02u", (unsigned)hour);
    }
    else {
        (void)snprintf(buffer, capacity, "%u", (unsigned)(hour % 12U == 0U ? 12U : hour % 12U));
    }
}

static void format_clock_time(
    char *buffer,
    size_t capacity,
    const furnace_hmi_operator_clock_t *clock,
    bool twenty_four_hour
)
{
    char hour[8];
    char minute[8];
    format_clock_hour(hour, sizeof(hour), clock->hour, twenty_four_hour);
    (void)snprintf(minute, sizeof(minute), "%02u", (unsigned)clock->minute);
    const char *const names[] = { "hour", "minute", "period" };
    const char *const values[] = {
        hour, minute,
        ui_string(clock->hour < 12U ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_AM
                                    : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_PM),
    };
    format_pattern(buffer, capacity,
                   ui_string(twenty_four_hour ? FURNACE_HMI_UI_STRING_UI_LAB_TIME_24H_PATTERN
                                              : FURNACE_HMI_UI_STRING_UI_LAB_TIME_12H_PATTERN),
                   names, values, sizeof(names) / sizeof(names[0]));
}

static void format_date_as(char *buffer, size_t capacity, const furnace_hmi_operator_clock_t *clock, uint8_t format);

/* Web clockDateText: "{weekday} {date}", the date in the chosen format. */
static void format_clock_date(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity,
                              const furnace_hmi_operator_clock_t *clock)
{
    static const furnace_hmi_ui_string_id_t weekdays[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_WEEKDAY_SUNDAY, FURNACE_HMI_UI_STRING_UI_LAB_WEEKDAY_MONDAY,
        FURNACE_HMI_UI_STRING_UI_LAB_WEEKDAY_TUESDAY, FURNACE_HMI_UI_STRING_UI_LAB_WEEKDAY_WEDNESDAY,
        FURNACE_HMI_UI_STRING_UI_LAB_WEEKDAY_THURSDAY, FURNACE_HMI_UI_STRING_UI_LAB_WEEKDAY_FRIDAY,
        FURNACE_HMI_UI_STRING_UI_LAB_WEEKDAY_SATURDAY,
    };
    char date[48];
    format_date_as(date, sizeof(date), clock, explorer->settings_candidate_date_format);
    const char *const names[] = { "weekday", "date" };
    const char *const values[] = { ui_string(weekdays[clock_weekday(clock)]), date };
    format_pattern(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DATE_LONG_PATTERN),
                   names, values, sizeof(names) / sizeof(names[0]));
}

static lv_obj_t *create_settings_category_button(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    uint8_t tab
)
{
    lv_obj_t *button = create_page_button(explorer, parent, ui_string(settings_tab_ids[tab]),
                                           OPERATOR_TONE_QUIET, OPERATOR_ACTION_SETTINGS_TAB, tab);
    if (button == NULL) {
        return NULL;
    }
    static const furnace_hmi_icon_t settings_tab_icons[] = {
        FURNACE_HMI_ICON_SUN, FURNACE_HMI_ICON_CLOCK, FURNACE_HMI_ICON_SIGNAL, FURNACE_HMI_ICON_POWER,
        FURNACE_HMI_ICON_PROGRAM, FURNACE_HMI_ICON_CHART,
    };
    const bool active = explorer->settings_tab == tab;
    style_rail_button(button, settings_tab_icons[tab % (sizeof(settings_tab_icons) / sizeof(settings_tab_icons[0]))]);
    operator_theme_button(button, active ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_QUIET,
                        OPERATOR_EDGE_RIGHT);
    return button;
}

static bool settings_modal_shell(
    furnace_hmi_operator_screens_t *explorer,
    const char *title_text,
    const char *detail_text,
    lv_obj_t **dialog_out,
    lv_obj_t **actions_out
)
{
    clear_modal(explorer);
    lv_obj_t *overlay = lv_obj_create(explorer->root);
    if (overlay == NULL) {
        return false;
    }
    explorer->modal = overlay;
    lv_obj_set_width(overlay, lv_pct(100));
    const int32_t root_height = lv_obj_get_height(explorer->root);
    lv_obj_set_height(overlay, root_height);
    operator_theme_background(overlay, FURNACE_HMI_COLOR_SCRIM, LV_PART_MAIN);
    lv_obj_set_style_border_width(overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(overlay, 0, LV_PART_MAIN);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_FLOATING);
    remove_scroll(overlay);

    lv_obj_t *dialog = create_panel(overlay, false);
    if (dialog == NULL) {
        clear_modal(explorer);
        return false;
    }
    operator_theme_dialog(dialog, false);
    lv_obj_set_width(dialog, dialog_width(explorer));
    lv_obj_set_height(dialog, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(dialog, OPERATOR_DIALOG_PADDING, LV_PART_MAIN);
    lv_obj_set_style_pad_row(dialog, OPERATOR_DIALOG_GAP, LV_PART_MAIN);
    lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);
    lv_obj_center(dialog);
    lv_obj_t *title = create_label(dialog, title_text, &furnace_hmi_font_semibold_20, OPERATOR_TEXT);
    lv_obj_t *detail = create_label(dialog, detail_text, &furnace_hmi_font_regular_14, OPERATOR_TEXT);
    lv_obj_t *actions = create_transparent_container(dialog);
    mark_edge_row(actions, OPERATOR_EDGE_TOP);
    if (title == NULL || detail == NULL || actions == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(detail, lv_pct(100));
    lv_obj_set_width(actions, lv_pct(100));
    lv_obj_set_height(actions, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(actions, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(actions, 8, LV_PART_MAIN);
    *dialog_out = dialog;
    *actions_out = actions;
    return true;
}

/* A dialog's corner X (web .dialog-close): closes without doing anything else.
 * The title keeps clear of it. */
static bool add_dialog_close(furnace_hmi_operator_screens_t *explorer, lv_obj_t *dialog)
{
    lv_obj_t *title = lv_obj_get_child(dialog, 0);
    lv_obj_t *close = create_modal_button(explorer, dialog, "", OPERATOR_TONE_TILE, OPERATOR_ACTION_CLOSE_MODAL, 0);
    if (title == NULL || close == NULL ||
        !add_button_icon(close, FURNACE_HMI_ICON_CLOSE, OPERATOR_ICON_ONLY, OPERATOR_ICON_ONLY_SIZE)) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_add_flag(close, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(close, 44, 44);
    lv_obj_set_style_min_height(close, 44, LV_PART_MAIN);
    lv_obj_align(close, LV_ALIGN_TOP_RIGHT, OPERATOR_DIALOG_PADDING - 12, 12 - OPERATOR_DIALOG_PADDING);
    lv_obj_set_width(title, lv_pct(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_pad_right(title, 52, LV_PART_MAIN);
    return true;
}

static lv_obj_t *create_settings_modal_button(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    const char *text,
    operator_tone_t tone,
    operator_action_t action,
    int value
)
{
    lv_obj_t *button = create_modal_button(explorer, parent, text, tone, action, value);
    if (button == NULL) {
        return NULL;
    }
    lv_obj_set_width(button, 0);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 48);
    return button;
}

static bool settings_show_message(
    furnace_hmi_operator_screens_t *explorer,
    const char *title_text,
    const char *detail_text
)
{
    return open_dialog(explorer, title_text, detail_text, OPERATOR_ACTION_CLOSE_MODAL,
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE), OPERATOR_TONE_PRIMARY);
}

static bool device_show_task(
    furnace_hmi_operator_screens_t *explorer,
    uint8_t component_index,
    uint8_t task_index
)
{
    if (explorer == NULL || component_index >= explorer->device_catalogue.component_count) {
        return false;
    }
    const furnace_hmi_operator_device_component_t *part =
        &explorer->device_catalogue.components[component_index];
    if (task_index >= part->task_count) {
        return false;
    }
    const furnace_hmi_operator_device_task_t *task = &part->tasks[task_index];
    char title[256];
    char detail[1024];
    char formatted[900];
    (void)snprintf(
        title, sizeof(title),
        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_TASK_TITLE_FORMAT),
        part->name, task->name);
    (void)snprintf(
        formatted, sizeof(formatted),
        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_TASK_DETAIL_FORMAT),
        device_task_state_text(task->task_state), task->basis, task->interval,
        task->remaining, task->last, task->procedure);
    (void)snprintf(
        detail, sizeof(detail), "%s%s",
        explorer->state != NULL &&
                explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE
            ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LAST_KNOWN_PREFIX) : "",
        formatted);
    lv_obj_t *dialog;
    lv_obj_t *actions;
    if (!settings_modal_shell(explorer, title, detail, &dialog, &actions) || !add_dialog_close(explorer, dialog)) {
        return false;
    }
    /* Maintenance done asks the controller to record it; not without current data. */
    lv_obj_t *done = create_modal_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_MAINTENANCE_DONE),
        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_DEVICE_MAINTENANCE_DONE,
        (int)(((unsigned)component_index << 8) | task_index));
    if (done == NULL) {
        clear_modal(explorer);
        return false;
    }
    size_dialog_button(done);
    centre_lone_dialog_button(actions);
    if (!state_is_current(explorer->state)) {
        lv_obj_add_state(done, LV_STATE_DISABLED);
    }
    return true;
}

/* Date formats (web DATE_FORMATS): the catalogue pattern of each, in preference order. */
static const furnace_hmi_ui_string_id_t date_format_patterns[] = {
    FURNACE_HMI_UI_STRING_UI_LAB_DATE_SHORT_PATTERN, FURNACE_HMI_UI_STRING_UI_LAB_DATE_DOTS_PATTERN,
    FURNACE_HMI_UI_STRING_UI_LAB_DATE_SLASH_PATTERN, FURNACE_HMI_UI_STRING_UI_LAB_DATE_US_PATTERN,
    FURNACE_HMI_UI_STRING_UI_LAB_DATE_ISO_PATTERN,
};
#define OPERATOR_DATE_FORMAT_COUNT (sizeof(date_format_patterns) / sizeof(date_format_patterns[0]))

/* Web dateText: a date in the given format. */
static void format_date_as(char *buffer, size_t capacity, const furnace_hmi_operator_clock_t *clock, uint8_t format)
{
    char day[8];
    char two_day[8];
    char two_month[8];
    char year[8];
    (void)snprintf(day, sizeof(day), "%u", (unsigned)clock->day);
    (void)snprintf(two_day, sizeof(two_day), "%02u", (unsigned)clock->day);
    (void)snprintf(two_month, sizeof(two_month), "%02u", (unsigned)clock->month);
    (void)snprintf(year, sizeof(year), "%u", (unsigned)clock->year);
    const char *const names[] = { "day", "month", "year", "dd", "mm" };
    const char *const values[] = { day, clock_month_text(clock->month), year, two_day, two_month };
    format_pattern(buffer, capacity,
                   ui_string(date_format_patterns[format < OPERATOR_DATE_FORMAT_COUNT ? format : 0U]),
                   names, values, sizeof(names) / sizeof(names[0]));
}

/* A date in the chosen (edited) date format. */
static void format_short_date(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity,
                              const furnace_hmi_operator_clock_t *clock)
{
    format_date_as(buffer, capacity, clock, explorer->settings_candidate_date_format);
}

/* The controller records the maintenance (web completeMaintenance): the task
 * starts a new interval (a condition-based task stays condition-based), its
 * last baseline is today, and the record leads Service history. */
static void device_complete_task(furnace_hmi_operator_screens_t *explorer, uint8_t component_index, uint8_t task_index)
{
    if (!state_is_current(explorer->state) || component_index >= explorer->device_catalogue.component_count) {
        return;
    }
    furnace_hmi_operator_device_component_t *part = &explorer->device_catalogue.components[component_index];
    if (task_index >= part->task_count) {
        return;
    }
    furnace_hmi_operator_device_task_t *task = &part->tasks[task_index];
    char date[48];
    format_short_date(explorer, date, sizeof(date), &explorer->clock);
    if (task->task_state != FURNACE_HMI_OPERATOR_DEVICE_TASK_CONDITION) {
        task->task_state = FURNACE_HMI_OPERATOR_DEVICE_TASK_UP_TO_DATE;
        copy_text_bounded(task->state, sizeof(task->state), "ok");
        (void)snprintf(task->remaining, sizeof(task->remaining),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_NEXT_IN_FORMAT), task->interval);
    }
    copy_text_bounded(task->last, sizeof(task->last), date);
    {
        furnace_hmi_operator_log_event_t done = log_event(log_now(explorer), FURNACE_HMI_OPERATOR_LOG_MAINTENANCE_DONE);
        done.component = component_index;
        done.task = task_index;
        log_add(explorer, &done);
    }
    const size_t kept = explorer->service_record_count < FURNACE_HMI_OPERATOR_SERVICE_RECORDS
        ? explorer->service_record_count : FURNACE_HMI_OPERATOR_SERVICE_RECORDS - 1U;
    memmove(&explorer->service_records[1], &explorer->service_records[0], kept * sizeof(explorer->service_records[0]));
    furnace_hmi_operator_service_record_t *record = &explorer->service_records[0];
    (void)snprintf(record->title, sizeof(record->title),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_TASK_TITLE_FORMAT), part->name, task->name);
    (void)snprintf(record->detail, sizeof(record->detail),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_DONE_DETAIL_FORMAT), date, part->usage);
    explorer->service_record_count = (uint8_t)(kept + 1U);
    char detail[2 * FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY + 48U];
    (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_MAINTENANCE_RECORDED_DETAIL_FORMAT),
                   part->name, task->name);
    clear_modal(explorer);
    (void)rebuild_page(explorer);
    (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_MAINTENANCE_RECORDED), detail);
}

static bool device_show_part_info(
    furnace_hmi_operator_screens_t *explorer,
    uint8_t component_index
)
{
    if (explorer == NULL || component_index >= explorer->device_catalogue.component_count) {
        return false;
    }
    const furnace_hmi_operator_device_component_t *part =
        &explorer->device_catalogue.components[component_index];
    char title[256];
    char detail[1024];
    (void)snprintf(
        title, sizeof(title),
        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_PART_INFO_TITLE_FORMAT),
        part->name);
    (void)snprintf(
        detail, sizeof(detail),
        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_PART_INFO_FORMAT),
        part->part, part->location, part->instance, part->usage, part->source,
        explorer->device_catalogue.revision);
    return settings_show_message(explorer, title, detail);
}

static bool device_show_history(
    furnace_hmi_operator_screens_t *explorer,
    uint8_t index
)
{
    if (index >= device_history_count(explorer)) {
        return false;
    }
    return settings_show_message(
        explorer, device_history_title(explorer, index),
        index < explorer->service_record_count
            ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HISTORY_DONE_TEXT)
            : ui_string(device_history_text_ids[index - explorer->service_record_count]));
}

/* Support (web supportDialog): the scan hint over the support QR code, drawn
 * in qr-ink on a qr-plate with its quiet zone; the corner X closes it. */
static bool device_show_support(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *dialog;
    lv_obj_t *actions;
    if (!settings_modal_shell(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SUPPORT),
                              ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_SUPPORT_DETAIL), &dialog, &actions) ||
        !add_dialog_close(explorer, dialog)) {
        return false;
    }
    lv_obj_t *row = create_transparent_container(dialog);
    lv_obj_t *plate = row != NULL ? lv_obj_create(row) : NULL;
    lv_obj_t *code = plate != NULL ? lv_image_create(plate) : NULL;
    if (code == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_move_to_index(row, (int32_t)lv_obj_get_index(actions));
    lv_obj_add_flag(actions, LV_OBJ_FLAG_HIDDEN);
    operator_theme_background(plate, FURNACE_HMI_COLOR_QR_PLATE, LV_PART_MAIN);
    lv_obj_set_style_border_width(plate, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(plate, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_all(plate, 12, LV_PART_MAIN);
    lv_obj_set_size(plate, (int32_t)furnace_hmi_support_qr.header.w + 24, (int32_t)furnace_hmi_support_qr.header.h + 24);
    remove_scroll(plate);
    lv_image_set_src(code, &furnace_hmi_support_qr);
    lv_obj_set_style_image_recolor(code, operator_color(FURNACE_HMI_COLOR_QR_INK), LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(code, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_center(code);
    return true;
}

static bool device_show_info(
    furnace_hmi_operator_screens_t *explorer,
    uint8_t index
)
{
    if (index >= sizeof(device_info_detail_ids) / sizeof(device_info_detail_ids[0])) {
        return false;
    }
    if (index == OPERATOR_DEVICE_INFO_SUPPORT) {
        return device_show_support(explorer);
    }
    return settings_show_message(
        explorer, ui_string(device_info_label_ids[index]),
        ui_string(device_info_detail_ids[index]));
}

static bool settings_open_unsaved_dialog(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *dialog;
    lv_obj_t *actions;
    if (!settings_modal_shell(
            explorer,
            ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNSAVED_TITLE),
            ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNSAVED_DETAIL),
            &dialog, &actions)) {
        return false;
    }
    (void)dialog;
    lv_obj_t *stay = create_settings_modal_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_STAY),
        OPERATOR_TONE_TILE, OPERATOR_ACTION_SETTINGS_UNSAVED_STAY, 0);
    lv_obj_t *discard = create_settings_modal_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DISCARD),
        OPERATOR_TONE_DANGER, OPERATOR_ACTION_SETTINGS_DISCARD_TO_TAB,
        explorer->settings_pending_tab);
    lv_obj_t *save = create_settings_modal_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SAVE),
        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_SETTINGS_SAVE_TO_TAB,
        explorer->settings_pending_tab);
    return stay != NULL && discard != NULL && save != NULL;
}

static bool settings_open_reset_dialog(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *dialog;
    lv_obj_t *actions;
    if (!settings_modal_shell(
            explorer,
            ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_TITLE),
            ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_DETAIL),
            &dialog, &actions)) {
        return false;
    }
    (void)dialog;
    lv_obj_t *cancel = create_settings_modal_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL),
        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_CLOSE_MODAL, 0);
    lv_obj_t *display = create_settings_modal_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DISPLAY_PREFERENCES),
        OPERATOR_TONE_TILE, OPERATOR_ACTION_SETTINGS_RESET_SCOPE, 0);
    lv_obj_t *program = create_settings_modal_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_FORMAT_PREFERENCES),
        OPERATOR_TONE_TILE, OPERATOR_ACTION_SETTINGS_RESET_SCOPE, 1);
    lv_obj_t *both = create_settings_modal_button(
        explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_BOTH_PREFERENCES),
        OPERATOR_TONE_DANGER, OPERATOR_ACTION_SETTINGS_RESET_SCOPE, 2);
    return cancel != NULL && display != NULL && program != NULL && both != NULL;
}

/*
 * WI-H09 (SD-20): the controller refuses a restart during a run and during the final cooling.
 * Known from its status, that is said at once, with nothing to confirm; the controller still
 * decides whatever the screens think.
 */
static furnace_hmi_ui_string_id_t restart_unavailable(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;

    if (state == NULL) {
        return FURNACE_HMI_UI_STRING_COUNT;
    }
    if (state->run_phase == FURNACE_HMI_RUN_PHASE_COOLING) {
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DURING_COOLING;
    }
    if (state->mode != FURNACE_HMI_MACHINE_MODE_IDLE &&
        (state->run_state == FURNACE_HMI_RUN_STATE_RUNNING || state->run_state == FURNACE_HMI_RUN_STATE_PAUSED)) {
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DURING_RUN;
    }
    return FURNACE_HMI_UI_STRING_COUNT;
}

static bool settings_open_restart_assessment(furnace_hmi_operator_screens_t *explorer)
{
    static const furnace_hmi_ui_string_id_t titles[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_OK_TITLE,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_BUSY_TITLE,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_TIMEOUT_TITLE,
    };
    static const furnace_hmi_ui_string_id_t details[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_OK_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_BUSY_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_TIMEOUT_DETAIL,
    };
    const furnace_hmi_ui_string_id_t unavailable = restart_unavailable(explorer);
    if (unavailable != FURNACE_HMI_UI_STRING_COUNT) {
        return settings_show_message(
            explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNAVAILABLE_TITLE), ui_string(unavailable));
    }
    if (!explorer->simulated_responses) {
        /* A controller (WI-H09): what the restart does; its answer comes after the confirmation. */
        return open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_OK_TITLE),
                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_FURNACE_DETAIL),
                           OPERATOR_ACTION_SETTINGS_RESTART_CONFIRM,
                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_FURNACE), OPERATOR_TONE_DANGER);
    }
    const uint8_t assessment = explorer->settings_restart_assessment < 3U
        ? explorer->settings_restart_assessment : 0U;
    const furnace_hmi_ui_string_id_t action = assessment == 0U
        ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REQUEST_RESTART
        : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_ATTEMPT_RESTART;
    return open_dialog(explorer, ui_string(titles[assessment]), ui_string(details[assessment]),
                       OPERATOR_ACTION_SETTINGS_RESTART_CONFIRM, ui_string(action), OPERATOR_TONE_DANGER);
}

static bool settings_show_restart_outcome(furnace_hmi_operator_screens_t *explorer)
{
    static const furnace_hmi_ui_string_id_t titles[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_ACCEPTED,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_REFUSED,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNKNOWN,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNSENT,
    };
    static const furnace_hmi_ui_string_id_t details[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_ACCEPTED_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_REFUSED_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNKNOWN_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNSENT_DETAIL,
    };
    const uint8_t result = explorer->settings_restart_result < 4U
        ? explorer->settings_restart_result : 2U;
    return settings_show_message(explorer, ui_string(titles[result]), ui_string(details[result]));
}

static bool settings_reset_scope(furnace_hmi_operator_screens_t *explorer, uint8_t scope)
{
    char title[64];
    char detail[320];
    /* The in-sentence form of the scope ("Reset display preferences?"). */
    const char *scope_text = scope == 0U
        ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_SCOPE_DISPLAY)
        : scope == 1U
            ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_SCOPE_FORMATS)
            : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_SCOPE_BOTH);
    (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_DIALOG_TITLE), scope_text);
    const furnace_hmi_ui_string_id_t defaults_id = scope == 0U
        ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_DEFAULTS_DISPLAY
        : scope == 1U
            ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_DEFAULTS_FORMATS
            : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_DEFAULTS_BOTH;
    (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_DETAIL_FORMAT),
                   ui_string(defaults_id), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_CONFIRM));
    explorer->settings_pending_scope = scope;
    return open_dialog(explorer, title, detail, OPERATOR_ACTION_SETTINGS_RESET_CONFIRM,
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_PREFERENCES), OPERATOR_TONE_DANGER);
}

/* Delete programs (web deletePrograms): every listed program goes, after one
 * confirmation that names them; a single program is deleted from its details. */
static bool settings_open_delete_dialog(furnace_hmi_operator_screens_t *explorer)
{
    uint16_t pending = 0U;
    for (size_t slot = 0U; slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS; ++slot) {
        if (program_listed(explorer, slot)) {
            pending |= (uint16_t)(1U << slot);
        }
    }
    if (pending == 0U) {
        return settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_TITLE),
                                     ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_NO_PROGRAMS));
    }
    /* Static (GUI context only): about 3 KB of names would crowd its stack. */
    static char names[FURNACE_HMI_OPERATOR_MAX_PROGRAMS * (FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY + 2U)];
    size_t used = 0U;
    unsigned count = 0U;
    names[0] = '\0';
    for (size_t slot = 0U; slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS; ++slot) {
        if ((pending & (1U << slot)) == 0U) {
            continue;
        }
        const int written = snprintf(names + used, sizeof(names) - used, "%s%s",
                                     count > 0U ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIST_SEPARATOR) : "",
                                     program_name_text(explorer, slot));
        used += written > 0 && (size_t)written < sizeof(names) - used ? (size_t)written : 0U;
        ++count;
    }
    char title[64];
    static char detail[sizeof(names) + 96U];
    (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_COUNT_TITLE_FORMAT), count);
    (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_NAMES_FORMAT), names);
    explorer->settings_delete_pending = pending;
    /* The controller's programs named here, by ID: Confirm deletes exactly these, also when the
     * library changes before it (M21-7b review). Sent in listing order. */
    explorer->settings_delete_count = 0U;
    for (size_t slot = FURNACE_HMI_OPERATOR_MAX_PROGRAMS; slot-- > 0U;) {
        if ((pending & (1U << slot)) != 0U) {
            explorer->settings_delete_ids[explorer->settings_delete_count++] = explorer->programs[slot].id;
        }
    }
    return open_dialog(explorer, title, detail, OPERATOR_ACTION_SETTINGS_DELETE_CONFIRM,
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_ALL), OPERATOR_TONE_DANGER);
}

/* Save bar under Display and Date & time (web `.actions`). */
static bool settings_build_footer(furnace_hmi_operator_screens_t *explorer, lv_obj_t *parent)
{
    lv_obj_t *actions = create_transparent_container(parent);
    mark_edge_row(actions, OPERATOR_EDGE_TOP);
    if (actions == NULL) {
        return false;
    }
    lv_obj_set_width(actions, lv_pct(100));
    lv_obj_set_height(actions, 56);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(actions, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_t *status = create_label(
        actions,
        ui_string(settings_dirty(explorer) ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_STATUS_UNSAVED
                                           : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_STATUS_DISPLAY),
        &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    lv_obj_t *discard = create_page_button(explorer, actions,
                                            ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DISCARD),
                                            OPERATOR_TONE_DANGER, OPERATOR_ACTION_SETTINGS_DISCARD, 0);
    lv_obj_t *save = create_page_button(explorer, actions,
                                        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SAVE),
                                        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_SETTINGS_SAVE, 0);
    if (status == NULL || discard == NULL || save == NULL) {
        return false;
    }
    lv_obj_set_width(status, 0);
    lv_obj_set_flex_grow(status, 1);
    lv_label_set_long_mode(status, LV_LABEL_LONG_DOT);
    lv_obj_set_width(discard, 82);
    lv_obj_set_width(save, 72);
    if (!settings_dirty(explorer)) {
        lv_obj_add_state(discard, LV_STATE_DISABLED);
        lv_obj_add_state(save, LV_STATE_DISABLED);
    }
    return true;
}

/* Brightness across the top of Display: -, ten tappable steps, +, with no
 * number shown. Lit steps brighten from left to right; the heading sits just
 * above the bars and the pair is centred in the card (web `.gauge`). */
static bool settings_add_brightness_card(furnace_hmi_operator_screens_t *explorer, lv_obj_t *grid)
{
    const int32_t brightness = explorer->settings_candidate_numeric[OPERATOR_SETTINGS_NUMBER_BRIGHTNESS];
    lv_obj_t *card = create_card_tile(grid, 0U, 0U, 3U, 1U);
    if (card == NULL) {
        return false;
    }
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(card, 10, LV_PART_MAIN);
    const operator_card_t head = {
        .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_BRIGHTNESS),
        .icon = FURNACE_HMI_ICON_SUN,
        .has_icon = true,
    };
    lv_obj_t *head_row = create_card_head(card, &head);
    lv_obj_t *gauge = create_transparent_container(card);
    if (head_row == NULL || gauge == NULL) {
        return false;
    }
    lv_obj_set_width(gauge, lv_pct(100));
    lv_obj_set_height(gauge, 44);
    lv_obj_set_flex_flow(gauge, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(gauge, 6, LV_PART_MAIN);
    lv_obj_t *minus = create_page_button(explorer, gauge, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECREASE),
                                         OPERATOR_TONE_TILE, OPERATOR_ACTION_SETTINGS_BRIGHTNESS_STEP, -1);
    lv_obj_t *steps = create_transparent_container(gauge);
    if (minus == NULL || steps == NULL) {
        return false;
    }
    lv_obj_set_size(minus, 56, lv_pct(100));
    lv_obj_set_style_min_height(minus, 0, LV_PART_MAIN);
    lv_obj_set_width(steps, 0);
    lv_obj_set_flex_grow(steps, 1);
    lv_obj_set_height(steps, lv_pct(100));
    lv_obj_set_flex_flow(steps, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(steps, 4, LV_PART_MAIN);
    for (int32_t level = OPERATOR_SETTINGS_BRIGHTNESS_MIN; level <= OPERATOR_SETTINGS_BRIGHTNESS_MAX;
         level += OPERATOR_SETTINGS_BRIGHTNESS_STEP) {
        lv_obj_t *step = lv_obj_create(steps);
        if (step == NULL) {
            return false;
        }
        lv_obj_set_width(step, 0);
        lv_obj_set_flex_grow(step, 1);
        lv_obj_set_height(step, lv_pct(100));
        lv_obj_set_style_radius(step, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(step, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(step, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(step, 1, LV_PART_MAIN);
        operator_theme_border(step, FURNACE_HMI_COLOR_HAIRLINE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(step, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(step, LV_GRAD_DIR_NONE, LV_PART_MAIN);
        if (level <= brightness) {
            /* 30 % opacity for the first step up to full amber for the last. */
            const int32_t opacity = 77 + (178 * (level - OPERATOR_SETTINGS_BRIGHTNESS_MIN)) /
                (OPERATOR_SETTINGS_BRIGHTNESS_MAX - OPERATOR_SETTINGS_BRIGHTNESS_MIN);
            lv_obj_set_style_bg_color(step, lv_color_mix(OPERATOR_THEME_AMBER, OPERATOR_THEME_TILE_LO,
                                                         (lv_opa_t)opacity), LV_PART_MAIN);
        }
        else {
            lv_obj_set_style_bg_color(step, OPERATOR_THEME_WELL, LV_PART_MAIN);
        }
        remove_scroll(step);
        if (!make_card_interactive(explorer, step, OPERATOR_TONE_FLAT,
                                   OPERATOR_ACTION_SETTINGS_BRIGHTNESS_SET, (int)level)) {
            return false;
        }
    }
    lv_obj_t *plus = create_page_button(explorer, gauge, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_INCREASE),
                                        OPERATOR_TONE_TILE, OPERATOR_ACTION_SETTINGS_BRIGHTNESS_STEP, 1);
    if (plus == NULL) {
        return false;
    }
    lv_obj_set_size(plus, 56, lv_pct(100));
    lv_obj_set_style_min_height(plus, 0, LV_PART_MAIN);
    if (brightness <= OPERATOR_SETTINGS_BRIGHTNESS_MIN) {
        lv_obj_add_state(minus, LV_STATE_DISABLED);
    }
    if (brightness >= OPERATOR_SETTINGS_BRIGHTNESS_MAX) {
        lv_obj_add_state(plus, LV_STATE_DISABLED);
    }
    return true;
}

static bool settings_add_cards(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *grid,
    const operator_card_t *cards,
    size_t count
)
{
    for (size_t index = 0U; index < count; ++index) {
        if (create_card(explorer, grid, &cards[index]) == NULL) {
            return false;
        }
    }
    return true;
}

static bool settings_build_display(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body)
{
    lv_obj_t *grid = create_card_grid(body, 3U, 3U);
    if (grid == NULL || !settings_add_brightness_card(explorer, grid)) {
        return false;
    }
    char dim[24];
    format_dim_minutes(dim, sizeof(dim), explorer->settings_candidate_numeric[OPERATOR_SETTINGS_NUMBER_DIM]);
    const operator_card_t cards[] = {
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DIM_WHEN_IDLE), .value = dim,
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DIM_CAPTION),
          .edge = OPERATOR_TONE_TILE, .action = OPERATOR_ACTION_SETTINGS_SHOW_CHOICE,
          .action_value = OPERATOR_SETTINGS_CHOICE_DIM, .column = 0U, .row = 1U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REDUCED_MOTION),
          .value = ui_string(explorer->settings_candidate_reduced_motion
                                 ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_ON
                                 : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_OFF),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_MOTION_CAPTION),
          .edge = OPERATOR_TONE_TILE, .action = OPERATOR_ACTION_SETTINGS_TOGGLE_MOTION,
          .column = 1U, .row = 1U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DEFAULT_RUNNING_VIEW),
          .value = settings_running_view_text(explorer->settings_candidate_running_view),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_VIEW_CAPTION),
          .edge = OPERATOR_TONE_TILE, .action = OPERATOR_ACTION_SETTINGS_SHOW_CHOICE,
          .action_value = OPERATOR_SETTINGS_CHOICE_VIEW, .column = 2U, .row = 1U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_LANGUAGE),
          .value = furnace_hmi_ui_language_name((furnace_hmi_ui_language_t)explorer->settings_candidate_language),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_LANGUAGE_CAPTION),
          .edge = settings_language_choice_available() ? OPERATOR_TONE_TILE : OPERATOR_TONE_FLAT,
          .action = OPERATOR_ACTION_SETTINGS_SHOW_CHOICE, .action_value = OPERATOR_SETTINGS_CHOICE_LANGUAGE,
          .column = 0U, .row = 2U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNITS),
          .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNITS_VALUE),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNITS_CAPTION),
          .edge = OPERATOR_TONE_FLAT, .column = 1U, .row = 2U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_THEME),
          .value = ui_string(furnace_hmi_theme((furnace_hmi_theme_id_t)explorer->settings_candidate_theme)->name),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_THEME_CAPTION),
          .edge = settings_theme_choice_available() ? OPERATOR_TONE_TILE : OPERATOR_TONE_FLAT,
          .action = OPERATOR_ACTION_SETTINGS_SHOW_CHOICE, .action_value = OPERATOR_SETTINGS_CHOICE_THEME,
          .column = 2U, .row = 2U },
    };
    return settings_add_cards(explorer, grid, cards, sizeof(cards) / sizeof(cards[0])) &&
           settings_build_footer(explorer, body);
}

static bool settings_build_time(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body)
{
    lv_obj_t *grid = create_card_grid(body, 3U, 2U);
    if (grid == NULL) {
        return false;
    }
    char time[24];
    char date[48];
    char short_date[48];
    if (explorer->clock_known) {
        char day[40];
        format_clock_time(time, sizeof(time), &explorer->clock, explorer->settings_candidate_24_hour);
        format_clock_date(explorer, day, sizeof(day), &explorer->clock);
        /* The controller's time is universal time, shown as UTC (M21-7e, owner 2026-11-20). */
        (void)snprintf(date, sizeof(date), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_CAPTION_FORMAT), day);
        format_short_date(explorer, short_date, sizeof(short_date), &explorer->clock);
    }
    else {
        /* Not known: no zero date (M21-2b review). Not set since the controller's start, or no
         * controller clock at all (M21-7e). */
        const furnace_hmi_ui_string_id_t none = explorer->clock_unset ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_NOT_SET
                                                                      : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNAVAILABLE;
        copy_text_bounded(time, sizeof(time), ui_string(none));
        copy_text_bounded(date, sizeof(date),
                          explorer->clock_unset ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_UTC) : "");
        /* The date format is shown with an example date, not "Not set" (found operating the
         * GUI, M21-7e): how dates are written does not depend on the controller's clock. */
        const furnace_hmi_operator_clock_t example = { 2025U, 12U, 31U, 0U, 0U };
        format_short_date(explorer, short_date, sizeof(short_date), &example);
    }
    const operator_card_t cards[] = {
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_AND_TIME), .value = time,
          .caption = date, .tag = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET),
          .tag_color = OPERATOR_MUTED, .icon = FURNACE_HMI_ICON_CLOCK, .has_icon = true,
          .tag_icon = FURNACE_HMI_ICON_PENCIL, .has_tag_icon = true,
          .edge = OPERATOR_TONE_TILE, .action = OPERATOR_ACTION_SETTINGS_SHOW_CLOCK,
          .column = 0U, .row = 0U, .column_span = 2U, .row_span = 2U,
          .value_font = &furnace_hmi_font_semibold_48,
          .caption_font = &furnace_hmi_font_regular_20, .centred = true },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_TIME_FORMAT),
          .value = ui_string(explorer->settings_candidate_24_hour
                                 ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_24_HOUR
                                 : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_12_HOUR),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_TIME_FORMAT_CAPTION),
          .edge = OPERATOR_TONE_TILE, .action = OPERATOR_ACTION_SETTINGS_TOGGLE_TIME_FORMAT,
          .column = 2U, .row = 0U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_FORMAT), .value = short_date,
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_FORMAT_CAPTION),
          .edge = OPERATOR_TONE_TILE, .action = OPERATOR_ACTION_SETTINGS_SHOW_CHOICE,
          .action_value = OPERATOR_SETTINGS_CHOICE_DATE_FORMAT, .column = 2U, .row = 1U },
    };
    return settings_add_cards(explorer, grid, cards, sizeof(cards) / sizeof(cards[0])) &&
           settings_build_footer(explorer, body);
}

/* ---- M21-7d: Settings > Programs, the planning reference (furnace PROG-12) -------------------- */

static void format_decicelsius(int32_t decicelsius, char *buffer, size_t capacity);

/* 0.1 degrees with the unit, "23.0 °C". */
static void reference_text(char *buffer, size_t capacity, int32_t decicelsius)
{
    char number[24];
    format_decicelsius(decicelsius, number, sizeof(number));
    (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_VALUE_FORMAT), number);
}

static furnace_hmi_ui_string_id_t setting_outcome_text(furnace_hmi_operator_setting_outcome_t outcome)
{
    switch (outcome) {
    case FURNACE_HMI_OPERATOR_SETTING_PENDING:
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_PENDING;
    case FURNACE_HMI_OPERATOR_SETTING_APPLIED:
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_APPLIED;
    case FURNACE_HMI_OPERATOR_SETTING_OUT_OF_RANGE:
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_OUT_OF_RANGE;
    case FURNACE_HMI_OPERATOR_SETTING_SESSION_ACTIVE:
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_SESSION_ACTIVE;
    case FURNACE_HMI_OPERATOR_SETTING_BUSY:
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_BUSY;
    case FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED:
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_NOT_APPLIED;
    case FURNACE_HMI_OPERATOR_SETTING_UNKNOWN:
        return FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_UNKNOWN_OUTCOME;
    default:
        return FURNACE_HMI_UI_STRING_COUNT;
    }
}

/* Offered with a known reference and range, and not while execution is active. */
static bool planning_reference_changeable(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_operator_planning_reference_t *r = &explorer->planning_reference;
    return r->known && r->change_permitted && r->min_decicelsius <= r->max_decicelsius &&
           r->max_decicelsius > 0 && explorer->setting_outcome != FURNACE_HMI_OPERATOR_SETTING_PENDING &&
           (explorer->simulated_responses ||
            (!explorer->command_awaiting && !stop_in_progress(explorer) &&
             explorer->request.kind == FURNACE_HMI_OPERATOR_REQUEST_NONE));
}

static void change_planning_reference(furnace_hmi_operator_screens_t *explorer, int32_t decicelsius)
{
    furnace_hmi_operator_planning_reference_t *r = &explorer->planning_reference;
    if (!planning_reference_changeable(explorer)) {
        /* It became unchangeable while the keypad was open: nothing is sent, and that is said. */
        explorer->setting_outcome = FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED;
        return;
    }
    if (explorer->simulated_responses) {
        /* The lab's controller: its rule (interface, Settings), no message. */
        const bool within = decicelsius >= r->min_decicelsius && decicelsius <= r->max_decicelsius;
        if (within) {
            r->decicelsius = decicelsius;
        }
        explorer->setting_outcome = within ? FURNACE_HMI_OPERATOR_SETTING_APPLIED
                                           : FURNACE_HMI_OPERATOR_SETTING_OUT_OF_RANGE;
        return;
    }
    post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_PLANNING_REFERENCE);
    if (explorer->request.kind == FURNACE_HMI_OPERATOR_REQUEST_PLANNING_REFERENCE) {
        explorer->request.planning_reference_decicelsius = decicelsius;
        explorer->setting_outcome = FURNACE_HMI_OPERATOR_SETTING_PENDING;
    }
    else {
        explorer->setting_outcome = FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED;
    }
}

static bool settings_build_programs(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body)
{
    lv_obj_t *grid = create_card_grid(body, 3U, 2U);
    if (grid == NULL) {
        return false;
    }
    const furnace_hmi_operator_planning_reference_t *r = &explorer->planning_reference;
    char value[24];
    char range[48];
    char low[16];
    char high[16];
    if (r->known) {
        reference_text(value, sizeof(value), r->decicelsius);
        format_decicelsius(r->min_decicelsius, low, sizeof(low));
        format_decicelsius(r->max_decicelsius, high, sizeof(high));
        (void)snprintf(range, sizeof(range), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_RANGE_FORMAT),
                       low, high);
    }
    else {
        copy_text_bounded(value, sizeof(value), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNAVAILABLE));
        copy_text_bounded(range, sizeof(range), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNAVAILABLE));
    }
    const bool changeable = planning_reference_changeable(explorer);
    furnace_hmi_ui_string_id_t outcome = setting_outcome_text(explorer->setting_outcome);
    if (explorer->setting_outcome == FURNACE_HMI_OPERATOR_SETTING_APPLIED && !r->storable) {
        outcome = FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_NOT_STORED;
    }
    const char *caption = !r->known ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_UNKNOWN)
        : !r->change_permitted ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_DURING_RUN)
        : outcome != FURNACE_HMI_UI_STRING_COUNT ? ui_string(outcome)
        : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_CAPTION);
    const operator_card_t cards[] = {
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE), .value = value,
          .caption = caption, .tag = changeable ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET) : NULL,
          .tag_color = OPERATOR_MUTED, .tag_icon = FURNACE_HMI_ICON_PENCIL, .has_tag_icon = changeable,
          .edge = changeable ? OPERATOR_TONE_TILE : OPERATOR_TONE_FLAT,
          .action = OPERATOR_ACTION_SETTINGS_EDIT_REFERENCE,
          .column = 0U, .row = 0U, .column_span = 2U, .row_span = 2U,
          .value_font = &furnace_hmi_font_semibold_48,
          .caption_font = &furnace_hmi_font_regular_13, .centred = true },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_RANGE), .value = range,
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_RANGE_CAPTION),
          .edge = OPERATOR_TONE_FLAT, .column = 2U, .row = 0U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_START),
          .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_START_VALUE),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_START_CAPTION),
          .edge = OPERATOR_TONE_FLAT, .column = 2U, .row = 1U },
    };
    return settings_add_cards(explorer, grid, cards, sizeof(cards) / sizeof(cards[0]));
}

/* ---- Settings > Recording (WI-H13; ADR-0020; controller interface "Recording configuration") -- */

/* RECORDING_RESULT refusals (controller interface). */
#define OPERATOR_RECORDING_RESULT_OUT_OF_RANGE 1U
#define OPERATOR_RECORDING_RESULT_SESSION_ACTIVE 2U
#define OPERATOR_RECORDING_RESULT_BUSY 3U
#define OPERATOR_RECORDING_RESULT_ENGINEERING_ONLY 4U

/*
 * The labs' controller: an operator-adjustable temperature trace and engineering-only health
 * snapshots, so both cases can be seen. Simulation values, not the controller's (SD-23 open).
 */
static void simulate_recording(furnace_hmi_operator_screens_t *explorer)
{
    furnace_hmi_controller_recording_t *r = &explorer->simulated_recording;
    (void)memset(r, 0, sizeof(*r));
    r->valid = true;
    r->count = 7U; /* furnace WI-J12-b: the DIAG-08 streams after the trace and health */
    r->streams[0] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_TRACE, .enabled = true, .operator_adjustable = true,
        .interval_ms = 30000U, .min_ms = 1000U, .max_ms = 600000U };
    r->streams[1] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_HEALTH, .enabled = true, .operator_adjustable = false,
        .interval_ms = 60000U, .min_ms = 10000U, .max_ms = 3600000U };
    r->streams[2] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_TEMPERATURES, .enabled = true, .operator_adjustable = true,
        .interval_ms = 10000U, .min_ms = 1000U, .max_ms = 600000U };
    r->streams[3] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_OUTPUTS, .enabled = true, .operator_adjustable = true,
        .interval_ms = 5000U, .min_ms = 1000U, .max_ms = 600000U };
    r->streams[4] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_PROGRESS, .enabled = true, .operator_adjustable = false,
        .interval_ms = 60000U, .min_ms = 10000U, .max_ms = 3600000U };
    r->streams[5] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_LINK_STATS, .enabled = false, .operator_adjustable = false,
        .interval_ms = 60000U, .min_ms = 10000U, .max_ms = 3600000U };
    r->streams[6] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_RUNTIME_STATS, .enabled = false, .operator_adjustable = false,
        .interval_ms = 60000U, .min_ms = 10000U, .max_ms = 3600000U };
    explorer->recording = r;
}

static const furnace_hmi_controller_recording_stream_t *recording_stream_at(
    const furnace_hmi_operator_screens_t *explorer, int index)
{
    const furnace_hmi_controller_recording_t *r = explorer->recording;
    if (r == NULL || !r->valid || index < 0 || index >= (int)r->count ||
        index >= (int)FURNACE_HMI_CONTROLLER_RECORDING_STREAMS) {
        return NULL;
    }
    return &r->streams[index];
}

static void recording_stream_name(uint8_t stream, char *buffer, size_t capacity)
{
    /* By the controller's stream number (furnace WI-J12-b added 3 to 7). */
    static const furnace_hmi_ui_string_id_t names[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TRACE, FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_HEALTH,
        FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TEMPERATURES, FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_OUTPUTS,
        FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_PROGRESS, FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_LINK,
        FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_RUNTIME,
    };

    if (stream >= FURNACE_HMI_RECORDING_STREAM_TRACE && stream <= sizeof(names) / sizeof(names[0])) {
        copy_text_bounded(buffer, capacity, ui_string(names[stream - 1U]));
    } else {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_STREAM_FORMAT),
                       (unsigned int)stream);
    }
}

/* "30 s", "2 min", "1 min 30 s"; a part of a second is shown in milliseconds. */
static void recording_duration_text(uint32_t ms, char *buffer, size_t capacity)
{
    const uint32_t seconds = ms / 1000U;
    if (ms % 1000U != 0U) {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_MILLISECONDS_FORMAT),
                       (unsigned int)ms);
    } else if (seconds < 60U) {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_SECONDS_FORMAT),
                       (unsigned int)seconds);
    } else if (seconds % 60U == 0U) {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_MINUTES_FORMAT),
                       (unsigned int)(seconds / 60U));
    } else {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_MINUTES_SECONDS_FORMAT),
                       (unsigned int)(seconds / 60U), (unsigned int)(seconds % 60U));
    }
}

/*
 * Offered for an operator-adjustable stream when no command is waiting. Execution holds the
 * Running or Manual page, so Settings is not open then; the controller refuses a change during
 * execution anyway (SESSION_ACTIVE, shown as its answer).
 */
static bool recording_changeable(const furnace_hmi_operator_screens_t *explorer,
                                 const furnace_hmi_controller_recording_stream_t *s)
{
    return s != NULL && s->operator_adjustable && s->min_ms <= s->max_ms &&
           explorer->recording_outcome != FURNACE_HMI_OPERATOR_SETTING_PENDING &&
           (explorer->simulated_responses ||
            (!explorer->command_awaiting && !stop_in_progress(explorer) &&
             explorer->request.kind == FURNACE_HMI_OPERATOR_REQUEST_NONE));
}

/* The enable and the interval change together (controller interface): the other as shown. */
static void change_recording(furnace_hmi_operator_screens_t *explorer, int index, bool enabled, uint32_t interval_ms)
{
    const furnace_hmi_controller_recording_stream_t *s = recording_stream_at(explorer, index);
    explorer->recording_outcome_stream = s != NULL ? s->stream : 0U;
    if (!recording_changeable(explorer, s)) {
        /* It became unchangeable while the keypad was open: nothing is sent, and that is said. */
        explorer->recording_outcome = FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED;
        return;
    }
    if (explorer->simulated_responses) {
        /* The lab's controller: its rule (interface, Recording configuration), no message. */
        const bool within = interval_ms >= s->min_ms && interval_ms <= s->max_ms;
        if (within) {
            furnace_hmi_controller_recording_stream_t *own = &explorer->simulated_recording.streams[index];
            own->enabled = enabled;
            own->interval_ms = interval_ms;
        }
        explorer->recording_outcome = within ? FURNACE_HMI_OPERATOR_SETTING_APPLIED
                                             : FURNACE_HMI_OPERATOR_SETTING_OUT_OF_RANGE;
        return;
    }
    post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_RECORDING_CHANGE);
    if (explorer->request.kind == FURNACE_HMI_OPERATOR_REQUEST_RECORDING_CHANGE) {
        explorer->request.recording_stream = s->stream;
        explorer->request.recording_enabled = enabled;
        explorer->request.recording_interval_ms = interval_ms;
        explorer->recording_outcome = FURNACE_HMI_OPERATOR_SETTING_PENDING;
    }
    else {
        explorer->recording_outcome = FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED;
    }
}

static void change_recording_interval(furnace_hmi_operator_screens_t *explorer, int32_t seconds)
{
    const int index = explorer->recording_edit_stream;
    const furnace_hmi_controller_recording_stream_t *s = recording_stream_at(explorer, index);
    if (seconds < 0 || s == NULL) {
        explorer->recording_outcome = FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED;
        return;
    }
    change_recording(explorer, index, s->enabled, (uint32_t)seconds * 1000U);
}

static furnace_hmi_ui_string_id_t recording_outcome_text(furnace_hmi_operator_setting_outcome_t outcome)
{
    switch (outcome) {
    case FURNACE_HMI_OPERATOR_SETTING_PENDING:
        return FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_PENDING;
    case FURNACE_HMI_OPERATOR_SETTING_APPLIED:
        return FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_APPLIED;
    case FURNACE_HMI_OPERATOR_SETTING_OUT_OF_RANGE:
        return FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_OUT_OF_RANGE;
    case FURNACE_HMI_OPERATOR_SETTING_SESSION_ACTIVE:
        return FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_SESSION_ACTIVE;
    case FURNACE_HMI_OPERATOR_SETTING_BUSY:
        return FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_BUSY;
    case FURNACE_HMI_OPERATOR_SETTING_ENGINEERING_ONLY:
        return FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_REFUSED_ENGINEERING;
    case FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED:
        return FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_NOT_APPLIED;
    case FURNACE_HMI_OPERATOR_SETTING_UNKNOWN:
        return FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_UNKNOWN;
    default:
        return FURNACE_HMI_UI_STRING_COUNT;
    }
}

/* One stream's row: its interval (keypad) over two columns, its on/off in the third. */
/* Furnace WI-J12-b: seven streams, two per page, the event log's row and the pager below them. */
#define OPERATOR_RECORDING_PAGE_SIZE 2U

static bool recording_add_stream(furnace_hmi_operator_screens_t *explorer, lv_obj_t *grid, int index)
{
    const furnace_hmi_controller_recording_stream_t *s = recording_stream_at(explorer, index);
    char name[48];
    char interval[32];
    char value[48];
    char low[32];
    char high[32];
    char range[96];
    recording_stream_name(s->stream, name, sizeof(name));
    recording_duration_text(s->interval_ms, interval, sizeof(interval));
    (void)snprintf(value, sizeof(value), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_EVERY_FORMAT), interval);
    recording_duration_text(s->min_ms, low, sizeof(low));
    recording_duration_text(s->max_ms, high, sizeof(high));
    (void)snprintf(range, sizeof(range), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_RANGE_FORMAT), low, high);
    const bool changeable = recording_changeable(explorer, s);
    const furnace_hmi_ui_string_id_t outcome = explorer->recording_outcome_stream == s->stream
        ? recording_outcome_text(explorer->recording_outcome) : FURNACE_HMI_UI_STRING_COUNT;
    const char *caption = !s->operator_adjustable ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_ENGINEERING_ONLY)
        : outcome != FURNACE_HMI_UI_STRING_COUNT ? ui_string(outcome)
        : range;
    const char *toggle_caption = !s->operator_adjustable
        ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_ENGINEERING_ONLY)
        : !changeable ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_WAITING)
        : ui_string(s->enabled ? FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_OFF
                               : FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_ON);
    const operator_card_t cards[] = {
        { .label = name, .value = value, .caption = caption,
          .tag = changeable ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET) : NULL,
          .tag_color = OPERATOR_MUTED, .tag_icon = FURNACE_HMI_ICON_PENCIL, .has_tag_icon = changeable,
          .edge = changeable ? OPERATOR_TONE_TILE : OPERATOR_TONE_FLAT,
          .action = OPERATOR_ACTION_SETTINGS_EDIT_RECORDING,
          .action_value = index, .column = 0U, .row = (uint8_t)((unsigned int)index % OPERATOR_RECORDING_PAGE_SIZE),
          .column_span = 2U,
          .value_font = &furnace_hmi_font_semibold_18 },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_STATE),
          .value = ui_string(s->enabled ? FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_ON
                                        : FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_OFF),
          .caption = toggle_caption, .edge = changeable ? OPERATOR_TONE_TILE : OPERATOR_TONE_FLAT,
          .action = OPERATOR_ACTION_SETTINGS_TOGGLE_RECORDING,
          .action_value = index, .column = 2U,
          .row = (uint8_t)((unsigned int)index % OPERATOR_RECORDING_PAGE_SIZE),
          .value_font = &furnace_hmi_font_semibold_18 },
    };
    return settings_add_cards(explorer, grid, cards, sizeof(cards) / sizeof(cards[0]));
}

static bool settings_build_recording(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body)
{
    /* Opening the tab reads the controller's settings once (the labs simulate them). */
    if (!explorer->recording_tab_shown) {
        explorer->recording_tab_shown = true;
        explorer->recording_read_wanted = !explorer->simulated_responses;
    }
    const furnace_hmi_controller_recording_t *r = explorer->recording;
    const bool known = r != NULL && r->valid;
    const uint8_t streams = known ? (r->count < FURNACE_HMI_CONTROLLER_RECORDING_STREAMS
                                         ? r->count : FURNACE_HMI_CONTROLLER_RECORDING_STREAMS) : 0U;
    const uint8_t pages = (uint8_t)((streams + OPERATOR_RECORDING_PAGE_SIZE - 1U) / OPERATOR_RECORDING_PAGE_SIZE);
    const uint8_t rows = (uint8_t)(OPERATOR_RECORDING_PAGE_SIZE + 1U);
    if (pages == 0U || explorer->recording_page >= pages) {
        explorer->recording_page = 0U;
    }
    lv_obj_t *grid = create_card_grid(body, 3U, rows);
    if (grid == NULL) {
        return false;
    }
    if (!known || streams == 0U) {
        const operator_card_t none = {
            .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RECORDING),
            .value = ui_string(!known && r != NULL && r->reading ? FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_READING
                               : !known ? FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_NOT_READ
                                        : FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_NONE),
            .caption = known ? NULL : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_NOT_READ_CAPTION),
            .edge = OPERATOR_TONE_FLAT, .column = 0U, .row = 0U, .column_span = 3U,
            .value_font = &furnace_hmi_font_semibold_18 };
        if (create_card(explorer, grid, &none) == NULL) {
            return false;
        }
    }
    const uint8_t first = (uint8_t)(explorer->recording_page * OPERATOR_RECORDING_PAGE_SIZE);
    for (uint8_t index = first; index < streams && index < first + OPERATOR_RECORDING_PAGE_SIZE; ++index) {
        if (!recording_add_stream(explorer, grid, index)) {
            return false;
        }
    }
    const operator_card_t events = {
        .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_EVENTS),
        .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_ALWAYS_ON),
        .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_EVENTS_CAPTION),
        .edge = OPERATOR_TONE_FLAT, .column = 0U, .row = (uint8_t)(rows - 1U),
        .column_span = pages > 1U ? 2U : 3U, .value_font = &furnace_hmi_font_semibold_18 };
    if (create_card(explorer, grid, &events) == NULL) {
        return false;
    }
    if (pages <= 1U) {
        return true;
    }
    lv_obj_t *pager = create_pager(explorer, grid, explorer->recording_page, pages,
                                   OPERATOR_ACTION_SETTINGS_RECORDING_PREVIOUS,
                                   OPERATOR_ACTION_SETTINGS_RECORDING_NEXT, OPERATOR_EDGE_TOP);
    if (pager == NULL) {
        return false;
    }
    lv_obj_set_grid_cell(pager, LV_GRID_ALIGN_END, 2, 1, LV_GRID_ALIGN_CENTER, (int32_t)(rows - 1U), 1);
    return true;
}

static bool settings_build_connections(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body)
{
    lv_obj_t *grid = create_card_grid(body, 2U, 2U);
    if (grid == NULL) {
        return false;
    }
    const furnace_hmi_state_availability_t availability = explorer->state != NULL
        ? explorer->state->availability : FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE;
    const operator_card_t cards[] = {
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FURNACE_CONTROLLER),
          .value = ui_string(availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT
                                 ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CONNECTED
                                 : availability == FURNACE_HMI_STATE_AVAILABILITY_STALE
                                     ? FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_LOST_TITLE
                                     : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNAVAILABLE),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CONTROL_LINK_CAPTION),
          .icon = FURNACE_HMI_ICON_FURNACE, .has_icon = true, .edge = OPERATOR_TONE_FLAT,
          .column = 0U, .row = 0U, .column_span = 2U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SERVER),
          .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SETUP),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_NOT_CONNECTED),
          .icon = FURNACE_HMI_ICON_SIGNAL, .has_icon = true, .edge = OPERATOR_TONE_TILE,
          .action = OPERATOR_ACTION_SETTINGS_SHOW_CONNECTION_SETUP, .action_value = 0,
          .value_font = &furnace_hmi_font_semibold_18, .column = 0U, .row = 1U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_BLUETOOTH),
          .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SETUP),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_NOT_CONNECTED),
          .icon = FURNACE_HMI_ICON_SIGNAL, .has_icon = true, .edge = OPERATOR_TONE_TILE,
          .action = OPERATOR_ACTION_SETTINGS_SHOW_CONNECTION_SETUP, .action_value = 1,
          .value_font = &furnace_hmi_font_semibold_18, .column = 1U, .row = 1U },
    };
    return settings_add_cards(explorer, grid, cards, sizeof(cards) / sizeof(cards[0]));
}

static bool settings_build_system(furnace_hmi_operator_screens_t *explorer, lv_obj_t *body)
{
    lv_obj_t *grid = create_card_grid(body, 2U, 2U);
    if (grid == NULL) {
        return false;
    }
    const operator_card_t cards[] = {
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SCOPE_LOCAL),
          .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_SETTINGS),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_ROW_DETAIL),
          .edge = OPERATOR_TONE_TILE, .action = OPERATOR_ACTION_SETTINGS_SHOW_RESET,
          .value_font = &furnace_hmi_font_semibold_18, .column = 0U, .row = 0U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SCOPE_LIBRARY),
          .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_PROGRAMS),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_ROW_DETAIL),
          .edge = OPERATOR_TONE_DANGER, .action = OPERATOR_ACTION_SETTINGS_SHOW_DELETE_PROGRAMS,
          .value_font = &furnace_hmi_font_semibold_18, .column = 1U, .row = 0U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SCOPE_DISPLAY),
          .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DISPLAY),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DISPLAY_ROW_DETAIL),
          .edge = OPERATOR_TONE_TILE, .action = OPERATOR_ACTION_SETTINGS_SHOW_RESTART_DISPLAY,
          .value_font = &furnace_hmi_font_semibold_18, .column = 0U, .row = 1U },
        { .label = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FURNACE_CONTROLLER),
          .value = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_ATTEMPT_FURNACE_RESTART),
          .caption = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_ATTEMPT_RESTART_ROW_DETAIL),
          .edge = OPERATOR_TONE_DANGER, .action = OPERATOR_ACTION_SETTINGS_ASSESS_RESTART,
          .value_font = &furnace_hmi_font_semibold_18, .column = 1U, .row = 1U },
    };
    return settings_add_cards(explorer, grid, cards, sizeof(cards) / sizeof(cards[0]));
}

/* Insert a dialog block above the dialog's action row. */
static lv_obj_t *settings_dialog_block(lv_obj_t *dialog, lv_obj_t *actions)
{
    lv_obj_t *block = create_transparent_container(dialog);
    if (block == NULL) {
        return NULL;
    }
    lv_obj_move_to_index(block, lv_obj_get_index(actions));
    lv_obj_set_width(block, lv_pct(100));
    lv_obj_set_height(block, LV_SIZE_CONTENT);
    return block;
}

/* ---- WI-H13-c: the Device log's Filters dialog -------------------------------------------------
 * One row per filter: its name, then a tile per choice, the chosen one selected. A tap changes the
 * draft and draws the dialog again (as Set date & time does); Apply puts the draft in use and asks
 * the controller for the history it filters by. Tile values: row * 16 + choice. */

enum {
    OPERATOR_LOG_ROW_SEVERITY = 0,
    OPERATOR_LOG_ROW_START,
    OPERATOR_LOG_ROW_RUN,
    OPERATOR_LOG_ROW_PERIOD,
};

static bool log_filters_add_row(furnace_hmi_operator_screens_t *explorer, lv_obj_t *dialog, lv_obj_t *actions,
                                 furnace_hmi_ui_string_id_t name, uint8_t row, const char *const *texts,
                                 uint8_t count, uint8_t chosen, bool enabled)
{
    lv_obj_t *line = settings_dialog_block(dialog, actions);
    lv_obj_t *label = line != NULL ? create_label(line, ui_string(name), &furnace_hmi_font_semibold_14, OPERATOR_TEXT)
                                   : NULL;
    if (label == NULL) {
        return false;
    }
    lv_obj_set_height(line, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(line, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(line, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(line, 6, LV_PART_MAIN);
    lv_obj_set_width(label, 112);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    for (uint8_t index = 0U; index < count; ++index) {
        lv_obj_t *tile = create_modal_button(explorer, line, texts[index],
                                             index == chosen ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_TILE,
                                             OPERATOR_ACTION_LOG_FILTER_CHOOSE, (int)(row * 16U + index));
        if (tile == NULL) {
            return false;
        }
        lv_obj_set_size(tile, 0, OPERATOR_DIALOG_BUTTON_HEIGHT);
        lv_obj_set_flex_grow(tile, 1);
        log_compact_button(tile);
        lv_obj_set_style_pad_hor(tile, 2, LV_PART_MAIN);
        if (!enabled) {
            lv_obj_add_state(tile, LV_STATE_DISABLED);
        }
    }
    return true;
}

static bool log_open_filters(furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_operator_log_filters_t *draft = &explorer->log_filters_draft;
    lv_obj_t *dialog = NULL;
    lv_obj_t *actions = NULL;
    if (!settings_modal_shell(explorer, ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTERS_TITLE), "", &dialog,
                              &actions)) {
        return false;
    }
    lv_obj_add_flag(lv_obj_get_child(dialog, 1), LV_OBJ_FLAG_HIDDEN); /* no detail text */
    /* A name and up to four tiles per row: wider than an ordinary dialog. */
    lv_obj_set_width(dialog, lv_obj_get_width(explorer->root) - 48);
    lv_obj_center(dialog);
    const char *texts[1U + FURNACE_HMI_OPERATOR_LOG_CHOICES];
    char names[FURNACE_HMI_OPERATOR_LOG_CHOICES][32];

    for (uint8_t i = 0U; i < 4U; ++i) {
        texts[i] = ui_string(log_severity_ids[i]);
    }
    bool ok = log_filters_add_row(explorer, dialog, actions, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_SEVERITY,
                                  OPERATOR_LOG_ROW_SEVERITY, texts, 4U, draft->min_severity, true);

    /* Starts: this one first, then the earlier ones read. */
    uint32_t starts[FURNACE_HMI_OPERATOR_LOG_CHOICES];
    uint8_t start_count = 0U;
    const uint32_t this_start = log_this_start(explorer);
    /* A start or run in use that is no longer offered selects no tile, never "All" (review 4). */
    uint8_t chosen = draft->run_id == 0U && draft->boot_id == 0U ? 0U : UINT8_MAX;
    if (this_start != 0U) {
        starts[start_count++] = this_start;
    }
    for (uint8_t i = 0U; i < explorer->log_start_count && start_count < FURNACE_HMI_OPERATOR_LOG_CHOICES; ++i) {
        if (explorer->log_starts[i] != this_start) {
            starts[start_count++] = explorer->log_starts[i];
        }
    }
    texts[0] = ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_START_ALL);
    for (uint8_t i = 0U; i < start_count; ++i) {
        log_start_text(explorer, starts[i], names[i], sizeof(names[i]));
        texts[1U + i] = names[i];
        chosen = draft->run_id == 0U && draft->boot_id == starts[i] ? (uint8_t)(1U + i) : chosen;
    }
    ok = ok && log_filters_add_row(explorer, dialog, actions, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_START,
                                   OPERATOR_LOG_ROW_START, texts, (uint8_t)(1U + start_count), chosen, true);

    texts[0] = ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_RUN_ALL);
    chosen = draft->run_id == 0U ? 0U : UINT8_MAX;
    for (uint8_t i = 0U; i < explorer->log_run_count; ++i) {
        const furnace_hmi_operator_log_run_t *run = &explorer->log_runs[i];
        (void)snprintf(names[i], sizeof(names[i]), ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_RUN_FORMAT),
                       (unsigned int)run->run_id);
        texts[1U + i] = names[i];
        chosen = draft->run_id == run->run_id && draft->run_boot == run->boot_id ? (uint8_t)(1U + i) : chosen;
    }
    ok = ok && log_filters_add_row(explorer, dialog, actions, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_RUN,
                                   OPERATOR_LOG_ROW_RUN, texts, (uint8_t)(1U + explorer->log_run_count), chosen, true);

    for (uint8_t i = 0U; i < 4U; ++i) {
        texts[i] = ui_string(log_period_ids[i]);
    }
    ok = ok && log_filters_add_row(explorer, dialog, actions, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_PERIOD,
                                   OPERATOR_LOG_ROW_PERIOD, texts, 4U, draft->period, explorer->clock_known);
    lv_obj_t *note = ok ? settings_dialog_block(dialog, actions) : NULL;
    lv_obj_t *note_label = note != NULL
        ? create_label(note, ui_string(explorer->clock_known ? FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_NOTE
                                                             : FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_NO_CLOCK),
                       &furnace_hmi_font_regular_13, OPERATOR_MUTED)
        : NULL;
    lv_obj_t *cancel = note_label != NULL
        ? create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL), OPERATOR_TONE_QUIET,
                              OPERATOR_ACTION_CLOSE_MODAL, 0)
        : NULL;
    lv_obj_t *apply = cancel != NULL
        ? create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_APPLY),
                              OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_LOG_FILTERS_APPLY, 0)
        : NULL;
    if (apply == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_width(note_label, lv_pct(100));
    lv_label_set_long_mode(note_label, LV_LABEL_LONG_WRAP);
    size_dialog_button(cancel);
    size_dialog_button(apply);
    /* Capped flex-grow leaves the free space at the end: fixed widths keep the pair centred. */
    lv_obj_set_flex_grow(cancel, 0);
    lv_obj_set_flex_grow(apply, 0);
    lv_obj_set_width(cancel, 220);
    lv_obj_set_width(apply, 220);
    return true;
}

/* A tile of the Filters dialog changes the draft; a start and a run exclude each other. */
static void log_filters_choose(furnace_hmi_operator_screens_t *explorer, int value)
{
    furnace_hmi_operator_log_filters_t *draft = &explorer->log_filters_draft;
    const uint8_t row = (uint8_t)((unsigned int)value / 16U);
    const uint8_t choice = (uint8_t)((unsigned int)value % 16U);
    switch (row) {
    case OPERATOR_LOG_ROW_SEVERITY:
        draft->min_severity = choice < 4U ? choice : 0U;
        break;
    case OPERATOR_LOG_ROW_START: {
        uint32_t boot = 0U;
        uint8_t index = 0U;
        const uint32_t this_start = log_this_start(explorer);
        if (choice >= 1U) {
            if (this_start != 0U) {
                boot = ++index == choice ? this_start : 0U;
            }
            for (uint8_t i = 0U; boot == 0U && i < explorer->log_start_count; ++i) {
                if (explorer->log_starts[i] != this_start && ++index == choice) {
                    boot = explorer->log_starts[i];
                }
            }
        }
        draft->boot_id = boot;
        draft->run_id = 0U;
        break;
    }
    case OPERATOR_LOG_ROW_RUN:
        if (choice >= 1U && choice <= explorer->log_run_count) {
            log_choose_run(explorer, draft, (uint8_t)(choice - 1U));
        }
        else {
            draft->run_id = 0U;
        }
        break;
    case OPERATOR_LOG_ROW_PERIOD:
        draft->period = choice < 4U && explorer->clock_known ? choice : 0U;
        break;
    default:
        return;
    }
    (void)log_open_filters(explorer);
}

/* The filters in use changed: the first page, and the controller asked for what they search. */
static void log_filters_changed(furnace_hmi_operator_screens_t *explorer)
{
    explorer->device_page = 0U;
    if (explorer->history != NULL) {
        explorer->history_read_wanted = true;
    }
    (void)rebuild_page(explorer);
}

/* Choice dialog (web chooseOption): one tile per value in rows of three,
 * the current value selected; tapping a tile applies it to the unsaved form. */
static bool settings_open_choice(furnace_hmi_operator_screens_t *explorer, uint8_t kind)
{
    static const furnace_hmi_ui_string_id_t titles[OPERATOR_SETTINGS_CHOICE_COUNT] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DIM_WHEN_IDLE,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DEFAULT_RUNNING_VIEW,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_THEME,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_LANGUAGE,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_FORMAT,
    };
    static const furnace_hmi_ui_string_id_t details[OPERATOR_SETTINGS_CHOICE_COUNT] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DIM_CHOICE_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_VIEW_CHOICE_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_THEME_CHOICE_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_LANGUAGE_CHOICE_DETAIL,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_FORMAT_CHOICE_DETAIL,
    };
    if (kind >= OPERATOR_SETTINGS_CHOICE_COUNT) {
        return false;
    }
    lv_obj_t *dialog = NULL;
    lv_obj_t *actions = NULL;
    if (!settings_modal_shell(explorer, ui_string(titles[kind]), ui_string(details[kind]), &dialog, &actions)) {
        return false;
    }
    explorer->settings_choice_kind = kind;
    lv_obj_t *choices = settings_dialog_block(dialog, actions);
    if (choices == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_flex_flow(choices, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(choices, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(choices, 8, LV_PART_MAIN);
    lv_obj_update_layout(dialog);
    const int32_t width = (lv_obj_get_content_width(choices) - 16) / 3;
    for (uint8_t index = 0U; index < settings_choice_count(kind); ++index) {
        char text[48];
        bool selected;
        switch (kind) {
        case OPERATOR_SETTINGS_CHOICE_DIM:
            format_dim_minutes(text, sizeof(text), settings_dim_choices[index]);
            selected = explorer->settings_candidate_numeric[OPERATOR_SETTINGS_NUMBER_DIM] ==
                       (int32_t)settings_dim_choices[index];
            break;
        case OPERATOR_SETTINGS_CHOICE_THEME:
            copy_text_bounded(text, sizeof(text),
                              ui_string(furnace_hmi_theme((furnace_hmi_theme_id_t)index)->name));
            selected = explorer->settings_candidate_theme == index;
            break;
        case OPERATOR_SETTINGS_CHOICE_LANGUAGE:
            /* Each language is named in its own language. */
            copy_text_bounded(text, sizeof(text), furnace_hmi_ui_language_name((furnace_hmi_ui_language_t)index));
            selected = explorer->settings_candidate_language == index;
            break;
        case OPERATOR_SETTINGS_CHOICE_DATE_FORMAT:
            /* Each format shows today's date written that way; without a known clock an
             * example date (M21-7e review: not a zero date). */
            format_date_as(text, sizeof(text),
                           explorer->clock_known ? &explorer->clock
                                                 : &(const furnace_hmi_operator_clock_t){ 2025U, 12U, 31U, 0U, 0U },
                           index);
            selected = explorer->settings_candidate_date_format == index;
            break;
        default:
            copy_text_bounded(text, sizeof(text), settings_running_view_text(index));
            selected = explorer->settings_candidate_running_view == index;
            break;
        }
        lv_obj_t *choice = create_modal_button(explorer, choices, text,
                                               selected ? OPERATOR_TONE_SELECTED : OPERATOR_TONE_TILE,
                                               OPERATOR_ACTION_SETTINGS_CHOOSE, index);
        if (choice == NULL) {
            clear_modal(explorer);
            return false;
        }
        lv_obj_set_size(choice, width, 56);
    }
    lv_obj_t *cancel = create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL),
                                           OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_CLOSE_MODAL, 0);
    if (cancel == NULL) {
        clear_modal(explorer);
        return false;
    }
    size_dialog_button(cancel);
    centre_lone_dialog_button(actions);
    return true;
}

/* Set date & time (web openClockDialog): a column per field with + above and
 * - below its value, a weekday preview, Cancel and Set date & time. The
 * request is separate from the preference Save; the controller answers it.
 * Every step rebuilds the dialog from explorer->clock_draft. */
static bool settings_open_clock(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *dialog = NULL;
    lv_obj_t *actions = NULL;
    if (!settings_modal_shell(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME),
                              "", &dialog, &actions)) {
        return false;
    }
    lv_obj_t *detail = lv_obj_get_child(dialog, 1);
    if (detail != NULL) {
        lv_obj_add_flag(detail, LV_OBJ_FLAG_HIDDEN);
    }
    const bool twenty_four_hour = explorer->settings_candidate_24_hour;
    const furnace_hmi_operator_clock_t *draft = &explorer->clock_draft;
    const uint8_t field_count = twenty_four_hour ? OPERATOR_CLOCK_AM_PM : OPERATOR_CLOCK_FIELD_COUNT;
    lv_obj_t *picker = settings_dialog_block(dialog, actions);
    if (picker == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_flex_flow(picker, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(picker, 6, LV_PART_MAIN);
    static const furnace_hmi_ui_string_id_t names[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DAY, FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_MONTH,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_YEAR, FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_HOUR,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_MINUTE, FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_AM_PM,
    };
    for (uint8_t field = 0U; field < field_count; ++field) {
        char value[16];
        switch (field) {
        case OPERATOR_CLOCK_DAY:
            (void)snprintf(value, sizeof(value), "%u", (unsigned)draft->day);
            break;
        case OPERATOR_CLOCK_MONTH:
            (void)snprintf(value, sizeof(value), "%s", clock_month_text(draft->month));
            break;
        case OPERATOR_CLOCK_YEAR:
            (void)snprintf(value, sizeof(value), "%u", (unsigned)draft->year);
            break;
        case OPERATOR_CLOCK_HOUR:
            format_clock_hour(value, sizeof(value), draft->hour, twenty_four_hour);
            break;
        case OPERATOR_CLOCK_MINUTE:
            (void)snprintf(value, sizeof(value), "%02u", (unsigned)draft->minute);
            break;
        default:
            (void)snprintf(value, sizeof(value), "%s",
                           ui_string(draft->hour < 12U ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_AM
                                                       : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_PM));
            break;
        }
        lv_obj_t *column = create_transparent_container(picker);
        if (column == NULL) {
            clear_modal(explorer);
            return false;
        }
        lv_obj_set_size(column, 0, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(column, 1);
        lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(column, 4, LV_PART_MAIN);
        lv_obj_t *name = create_label(column, ui_string(names[field]), &furnace_hmi_font_regular_13, OPERATOR_MUTED);
        lv_obj_t *up = create_modal_button(explorer, column, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_INCREASE),
                                           OPERATOR_TONE_TILE, OPERATOR_ACTION_SETTINGS_CLOCK_STEP,
                                           (int)((field << 1U) | 1U));
        lv_obj_t *well = lv_obj_create(column);
        lv_obj_t *down = create_modal_button(explorer, column, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECREASE),
                                             OPERATOR_TONE_TILE, OPERATOR_ACTION_SETTINGS_CLOCK_STEP,
                                             (int)(field << 1U));
        if (name == NULL || up == NULL || well == NULL || down == NULL) {
            clear_modal(explorer);
            return false;
        }
        lv_obj_set_width(name, lv_pct(100));
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_size(up, lv_pct(100), 44);
        lv_obj_set_size(down, lv_pct(100), 44);
        lv_obj_set_style_min_height(up, 0, LV_PART_MAIN);
        lv_obj_set_style_min_height(down, 0, LV_PART_MAIN);
        /* Value well: recessed face, soft amber bottom edge (web `.clock-column strong`). */
        lv_obj_set_size(well, lv_pct(100), 44);
        lv_obj_set_style_radius(well, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(well, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(well, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(well, OPERATOR_THEME_WELL, LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(well, LV_GRAD_DIR_NONE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(well, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(well, 2, LV_PART_MAIN);
        lv_obj_set_style_border_side(well, LV_BORDER_SIDE_BOTTOM, LV_PART_MAIN);
        operator_theme_border(well, FURNACE_HMI_COLOR_AMBER_SOFT, LV_PART_MAIN);
        remove_scroll(well);
        lv_obj_t *text = create_label(well, value, &furnace_hmi_font_semibold_20, OPERATOR_TEXT);
        if (text == NULL) {
            clear_modal(explorer);
            return false;
        }
        lv_obj_center(text);
    }
    char time[24];
    char date[48];
    char preview[96];
    format_clock_time(time, sizeof(time), draft, twenty_four_hour);
    format_clock_date(explorer, date, sizeof(date), draft);
    (void)snprintf(preview, sizeof(preview), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DATE_TIME_PREVIEW_FORMAT),
                   date, time);
    lv_obj_t *preview_block = settings_dialog_block(dialog, actions);
    lv_obj_t *preview_label = preview_block == NULL ? NULL
        : create_label(preview_block, preview, &furnace_hmi_font_regular_15, OPERATOR_TEXT);
    lv_obj_t *cancel = create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL),
                                           OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_CLOSE_MODAL, 0);
    lv_obj_t *set = create_modal_button(explorer, actions,
                                        ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME),
                                        OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_SETTINGS_CLOCK_SET, 0);
    if (preview_label == NULL || cancel == NULL || set == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_width(preview_label, lv_pct(100));
    lv_obj_set_style_text_align(preview_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    /* An unknown clock's picker starts at a placeholder: Set waits for the operator's own date
     * (M21-7e review: an unchanged placeholder would set the furnace to 1 January 2025). */
    if (!explorer->clock_known && !explorer->clock_draft_touched) {
        lv_obj_add_state(set, LV_STATE_DISABLED);
    }
    size_dialog_button(cancel);
    size_dialog_button(set);
    return true;
}

static bool build_settings(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_set_flex_flow(explorer->content, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(explorer->content, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_row(explorer->content, 0, LV_PART_MAIN);

    lv_obj_t *rail = create_transparent_container(explorer->content);
    lv_obj_t *body = create_transparent_container(explorer->content);
    if (rail == NULL || body == NULL) {
        return false;
    }
    lv_obj_set_width(rail, nav_column_width(explorer));
    lv_obj_set_height(rail, lv_pct(100));
    lv_obj_set_flex_flow(rail, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(rail, 6, LV_PART_MAIN);
    lv_obj_set_width(body, 0);
    lv_obj_set_height(body, lv_pct(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 8, LV_PART_MAIN);

    if (!settings_tab_available(explorer, explorer->settings_tab)) {
        explorer->settings_tab = OPERATOR_SETTINGS_TAB_DISPLAY;
    }
    for (uint8_t tab = 0U; tab < OPERATOR_SETTINGS_TAB_COUNT; ++tab) {
        if (!settings_tab_available(explorer, tab)) {
            continue;
        }
        if (create_settings_category_button(explorer, rail, tab) == NULL) {
            return false;
        }
    }
    if (create_label(body, ui_string(settings_tab_ids[explorer->settings_tab]),
                     &furnace_hmi_font_semibold_20, OPERATOR_TEXT) == NULL ||
        create_label(body, settings_tab_subtitle(explorer->settings_tab),
                     &furnace_hmi_font_regular_13, OPERATOR_MUTED) == NULL) {
        return false;
    }
    switch (explorer->settings_tab) {
    case OPERATOR_SETTINGS_TAB_DISPLAY:
        return settings_build_display(explorer, body);
    case OPERATOR_SETTINGS_TAB_TIME:
        return settings_build_time(explorer, body);
    case OPERATOR_SETTINGS_TAB_CONNECTIONS:
        return settings_build_connections(explorer, body);
    case OPERATOR_SETTINGS_TAB_SYSTEM:
        return settings_build_system(explorer, body);
    case OPERATOR_SETTINGS_TAB_PROGRAMS:
        return settings_build_programs(explorer, body);
    case OPERATOR_SETTINGS_TAB_RECORDING:
        return settings_build_recording(explorer, body);
    default:
        return false;
    }
}

static bool build_page_body(furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_page_t page);

static bool rebuild_page(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->root == NULL) {
        return false;
    }
    if (explorer->page != FURNACE_HMI_OPERATOR_PAGE_SETTINGS || explorer->settings_tab != OPERATOR_SETTINGS_TAB_RECORDING) {
        explorer->recording_tab_shown = false; /* WI-H13: the next opening reads the settings again */
        explorer->recording_page = 0U;         /* and starts at the first page (WI-J12-b) */
    }
    if (explorer->page != FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY) {
        explorer->run_history_shown = false; /* WI-H13: likewise the run records */
    }
    clear_modal(explorer);
    if (explorer->stage_dialog != NULL && lv_obj_is_valid(explorer->stage_dialog)) {
        lv_obj_delete(explorer->stage_dialog);
    }
    explorer->stage_dialog = NULL;
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR && explorer->stage_session_open) {
        stage_session_sync(explorer);
    }
    program_check_refresh(explorer); /* WI-A06: the draft drawn is the one checked */
    if (explorer->content != NULL && lv_obj_is_valid(explorer->content)) {
        lv_obj_delete(explorer->content);
    }
    explorer->content = create_transparent_container(explorer->root);
    explorer->page_action_count = 0U;
    explorer->trajectory = NULL;
    explorer->planned_line = NULL;
    explorer->cooling_overlay = NULL;
    explorer->trajectory_minimum_label = NULL;
    explorer->trajectory_maximum_label = NULL;
    explorer->trajectory_time_axis_label = NULL;
    explorer->trajectory_end_time_label = NULL;
    explorer->trajectory_middle_temperature_label = NULL;
    explorer->trajectory_middle_time_label = NULL;
    explorer->manual_prediction_label = NULL;
    explorer->manual_target_value = NULL;
    explorer->manual_rate_value = NULL;
    explorer->manual_status_label = NULL;
    explorer->manual_context_label = NULL;
    explorer->manual_start_button = NULL;
    explorer->manual_pause_button = NULL;
    explorer->manual_stop_button = NULL;
    explorer->manual_faults_button = NULL;
    explorer->manual_readings = NULL;
    explorer->manual_marker = NULL;
    explorer->manual_marker_index = -1;
    explorer->trajectory_legend_label = NULL;
    explorer->cooling_toggle = NULL;
    explorer->pause_notice = NULL;
    explorer->covered_notice = NULL;
    explorer->measured_cooling_point_count = 0U;
    explorer->trajectory_time_limit_seconds = 0;
    memset(explorer->grid_lines, 0, sizeof(explorer->grid_lines));
    memset(explorer->trajectory_stage_nodes, 0, sizeof(explorer->trajectory_stage_nodes));
    memset(explorer->measured_segments, 0, sizeof(explorer->measured_segments));
    explorer->trajectory_uses_program_preview = false;
    memset(explorer->device_values, 0, sizeof(explorer->device_values));
    explorer->cooling_point_count = 0U;
    explorer->ramp_title = NULL;
    explorer->program_overrun = NULL;
    memset(explorer->program_clocks, 0, sizeof(explorer->program_clocks));
    memset(explorer->running_reading_names, 0, sizeof(explorer->running_reading_names));
    memset(explorer->running_reading_values, 0, sizeof(explorer->running_reading_values));
    explorer->live_door = NULL;
    explorer->live_fan = NULL;
    explorer->home_temperature = NULL;
    explorer->home_target = NULL;
    explorer->home_stage = NULL;
    explorer->home_remaining = NULL;
    explorer->home_state_detail = NULL;
    if (explorer->content == NULL) {
        return false;
    }
    lv_obj_set_width(explorer->content, lv_pct(100));
    lv_obj_set_flex_grow(explorer->content, 1);
    lv_obj_set_flex_flow(explorer->content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(explorer->content, 6, LV_PART_MAIN);
    /* The stage editor shows the page it was opened from beneath its dialog. */
    const furnace_hmi_operator_page_t shown = explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR
        ? explorer->stage_editor_origin : explorer->page;
    if (explorer->nav != NULL) {
        update_nav_selection(explorer);
        if (shown == FURNACE_HMI_OPERATOR_PAGE_RUNNING ||
            (shown == FURNACE_HMI_OPERATOR_PAGE_MANUAL && (explorer->manual_running || explorer->manual_cooling)) ||
            shown == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR ||
            shown == FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR) {
            lv_obj_add_flag(explorer->nav, LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_remove_flag(explorer->nav, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_to_index(explorer->nav, -1);
        }
    }

    lv_obj_update_layout(explorer->root);
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR) {
        if (shown == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR || !build_page_body(explorer, shown)) {
            return false;
        }
        lv_obj_update_layout(explorer->root);
        return build_stage_dialog(explorer);
    }
    return build_page_body(explorer, explorer->page);
}

static bool build_page_body(furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_page_t page)
{
   switch (page) {
   case FURNACE_HMI_OPERATOR_PAGE_HOME:
       return build_home(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_MANUAL:
        return build_manual(explorer);
   case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_LOADING:
        return build_program_loading(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_RUNNING:
        return build_running(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAMS:
        return build_programs(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL:
        return build_program_detail(explorer);
     case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES:
         return build_program_stages(explorer);
     case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR:
         return build_program_editor(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR:
        return false;
    case FURNACE_HMI_OPERATOR_PAGE_DEVICE:
        return build_device(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_SETTINGS:
        return build_settings(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY:
        return build_run_history(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD:
        return build_run_record(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_COUNT:
        break;
    }
    return false;
}

static bool update_header(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->state_strip_line == NULL) {
        return false;
    }
    /* STATUS reports the mode, measurement warning and inhibition independently.
     * A channel fault alone implies neither degraded mode nor permission to heat. */
    const furnace_hmi_dashboard_state_t *s = explorer->state;
    const bool flags[] = {s->degraded, s->restrictions_unknown, s->measurement_warning, s->heating_inhibited};
    static const furnace_hmi_ui_string_id_t labels[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_DEGRADED, FURNACE_HMI_UI_STRING_UI_LAB_RESTRICTIONS_UNKNOWN,
        FURNACE_HMI_UI_STRING_UI_LAB_MEASUREMENT_WARNING, FURNACE_HMI_UI_STRING_UI_LAB_HEATING_INHIBITED
    };
    char text[256] = "";
    if (state_is_current(s) && (s->degraded || s->restrictions_unknown || s->measurement_warning)) {
        for (size_t i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i) {
            if (!flags[i]) { continue; }
            const size_t used = strlen(text);
            (void)snprintf(text + used, sizeof(text) - used, "%s%s",
                           used ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIST_SEPARATOR) : "", ui_string(labels[i]));
        }
    }
    if (strcmp(lv_label_get_text(explorer->sensor_status), text) != 0) {
        lv_label_set_text(explorer->sensor_status, text);
    }
    if (text[0]) { lv_obj_remove_flag(explorer->sensor_status, LV_OBJ_FLAG_HIDDEN); }
    else { lv_obj_add_flag(explorer->sensor_status, LV_OBJ_FLAG_HIDDEN); }
    operator_theme_light_strip(explorer->state_strip_line, explorer->state_strip_glow,
                             explorer->manual_light_on);
    return true;
}

/* The shown run is one the operator stopped (web demoRun.stopped). */
static bool run_was_stopped(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    if (state != NULL && state->run_stopped && state->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM) {
        return true; /* reported by the controller */
    }
    return explorer->run_stopped && state != NULL && state->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM &&
        state->program_id == explorer->stopped_program_id;
}

static bool is_start_request(furnace_hmi_operator_request_kind_t kind);

/*
 * A request whose answer comes back as the ordinary command's feedback: every request on a
 * controller; in the labs program Start, Confirm and Cancel, which the simulated controller
 * answers as the controller does, so the labs show the controller's Start dialogs (M21-7d-2).
 */
static bool answered_by_controller(const furnace_hmi_operator_screens_t *explorer,
                                   furnace_hmi_operator_request_kind_t kind)
{
    return !explorer->simulated_responses || is_start_request(kind);
}

/*
 * Hand an operator request to the host for the controller (web
 * controllerRequest). Stop has its own slot. A request answered_by_controller
 * then awaits the controller's outcome (M21-5b).
 */
static void post_request(furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_request_kind_t kind)
{
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_STOP) {
        explorer->stop_requested = true;
        explorer->stop_run_id = explorer->state->run_id;
        explorer->stop_awaiting = !explorer->simulated_responses;
        explorer->stop_submission = 0U;
        /* Nothing pressed before Stop goes out after it (review F2). */
        explorer->manual_retarget_wanted = false;
        return;
    }
    if (!explorer->simulated_responses && stop_in_progress(explorer) &&
        kind != FURNACE_HMI_OPERATOR_REQUEST_START_PREPARE) {
        return;
    }
    memset(&explorer->request, 0, sizeof(explorer->request));
    explorer->request.kind = kind;
    explorer->request.run_id = explorer->state->run_id;
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM) {
        copy_text_bounded(explorer->request.program_name, sizeof(explorer->request.program_name),
                          program_name_text(explorer, explorer->selected_program));
        explorer->request.program = *selected_program_entry(explorer);
        /* Its run is the running program only once the controller has started it. */
        explorer->start_program_slot = explorer->selected_program;
    }
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_MANUAL_START || kind == FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET) {
        explorer->request.target_c = explorer->manual_target_c;
        explorer->request.rate_tenths_c_per_minute = explorer->manual_rate_tenths_c_per_minute;
    }
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_FAULT_ACKNOWLEDGE || kind == FURNACE_HMI_OPERATOR_REQUEST_FAULT_RECOVERY) {
        explorer->request.fault_id = explorer->fault_target_id;
        explorer->request.source = explorer->fault_target_source;
    }
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_MANUAL_START) {
        explorer->request.session_minutes = explorer->state->manual_max_minutes.value;
        explorer->manual_retarget_wanted = false;
    }
    if (answered_by_controller(explorer, kind)) {
        explorer->command_awaiting = true;
        explorer->command_kind = kind;
        explorer->command_submission = 0U;
    }
}

/* A controller Manual session that executes (running, paused, awaiting a decision or faulted). */
static bool controller_manual_executing(const furnace_hmi_dashboard_state_t *state)
{
    return state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL &&
           (state->run_state == FURNACE_HMI_RUN_STATE_RUNNING || state->run_state == FURNACE_HMI_RUN_STATE_PAUSED ||
            state->run_state == FURNACE_HMI_RUN_STATE_FAULT);
}

/* Send the operator's newest Manual target and rate once nothing else is pending (owner 2026-11-11). */
static void flush_manual_retarget(furnace_hmi_operator_screens_t *explorer)
{
    if (!explorer->manual_retarget_wanted || explorer->command_awaiting || stop_in_progress(explorer) ||
        explorer->request.kind != FURNACE_HMI_OPERATOR_REQUEST_NONE ||
        !controller_manual_executing(explorer->state)) {
        return;
    }
    explorer->manual_retarget_wanted = false;
    post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET);
}

/* A Manual stepper changed target or rate: during a controller session it is a retarget. */
static void manual_value_changed(furnace_hmi_operator_screens_t *explorer)
{
    if (!explorer->simulated_responses && explorer->manual_running && !stop_in_progress(explorer)) {
        explorer->manual_retarget_wanted = true;
        flush_manual_retarget(explorer);
    }
}

/* The controller's Manual session is what Manual shows (no simulated answers). */
static void follow_manual_session(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer->simulated_responses) {
        return;
    }
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    const bool executing = controller_manual_executing(state);
    if (!executing) {
        /* A tap not sent when the session ended is dropped, never sent to a later one (review F3). */
        explorer->manual_retarget_wanted = false;
    }
    if (state->mode != FURNACE_HMI_MACHINE_MODE_MANUAL) {
        explorer->manual_left = false; /* run IDs may repeat after a controller restart (review L1) */
    }
    const bool left = explorer->manual_left && state->run_id == explorer->manual_left_run_id;
    explorer->manual_running = executing;
    explorer->manual_paused = executing && state->run_state == FURNACE_HMI_RUN_STATE_PAUSED;
    explorer->manual_cooling = !executing && !left && state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL &&
                               state->run_state == FURNACE_HMI_RUN_STATE_COMPLETE;
    explorer->manual_cooling_seconds = state->cooling_elapsed_seconds.validity == FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE
                                           ? 0U : (uint32_t)state->cooling_elapsed_seconds.value;
    const bool retargeting = explorer->manual_retarget_wanted ||
        (explorer->command_awaiting && explorer->command_kind == FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET);
    if (executing && !retargeting) {
        if (state->manual_target_c.validity != FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE) {
            explorer->manual_target_c = state->manual_target_c.value;
        }
        if (state->manual_rate_tenths_c_per_minute.validity != FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE) {
            explorer->manual_rate_tenths_c_per_minute = state->manual_rate_tenths_c_per_minute.value;
        }
    }
}

/* The operator leaves an ended Manual session (Exit or Start new); it may still cool. */
static void leave_manual_session(furnace_hmi_operator_screens_t *explorer)
{
    explorer->manual_cooling = false;
    if (!explorer->simulated_responses && explorer->state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL) {
        explorer->manual_left = true;
        explorer->manual_left_run_id = explorer->state->run_id;
    }
}

/* Ask for start readiness when a way to start opens (interface: Start readiness, rule 1). */
static void prepare_start(furnace_hmi_operator_screens_t *explorer)
{
    if (!explorer->simulated_responses && !explorer->command_awaiting && !explorer->manual_running &&
        explorer->request.kind == FURNACE_HMI_OPERATOR_REQUEST_NONE) {
        post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_START_PREPARE);
    }
}

static const char *run_reason_text(uint8_t reason, char *buffer, size_t capacity)
{
    static const struct { uint8_t code; furnace_hmi_ui_string_id_t text; } known[] = {
        { 3U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_BUSY },
        { 9U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_START_CONDITIONS },
        { 10U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_RUN_MISMATCH },
        { 11U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_NOT_ACTIVE },
        { 12U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_NOT_PAUSED },
        { 13U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_RESUME_BLOCKED },
        { 14U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_FAULT_LATCHED },
        { 15U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_NOT_AWAITING_DECISION },
        { 16U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_CONTINUE_BLOCKED },
        { 17U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_RUNTIME_POLICY },
        { 19U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_MANUAL_REQUEST },
    };
    for (size_t index = 0U; index < sizeof(known) / sizeof(known[0]); ++index) {
        if (known[index].code == reason) {
            return ui_string(known[index].text);
        }
    }
    (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_REASON_RUN_CODE_FORMAT),
                   (unsigned int)reason);
    return buffer;
}

static const char *service_reason_text(uint8_t reason, char *buffer, size_t capacity)
{
    static const struct { uint8_t code; furnace_hmi_ui_string_id_t text; } known[] = {
        { 8U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_NOT_CONFIGURED },
        { 9U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_SESSION_NOT_FRESH },
        { 10U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_STORE_NOT_READY },
        { 11U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_STORE_FAILED },
        { 12U, FURNACE_HMI_UI_STRING_UI_LAB_REASON_CANCELLED_BY_STOP },
    };
    for (size_t index = 0U; index < sizeof(known) / sizeof(known[0]); ++index) {
        if (known[index].code == reason) {
            return ui_string(known[index].text);
        }
    }
    (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_REASON_SERVICE_CODE_FORMAT),
                   (unsigned int)reason);
    return buffer;
}

/* The controller's answer to a fault command (interface: FAULT_*_RESULT). */
static const char *fault_reply_text(furnace_hmi_operator_request_kind_t kind, uint8_t reply, char *buffer,
                                    size_t capacity)
{
    static const furnace_hmi_ui_string_id_t replies[] = {
        [0] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_0,
        [1] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_1,
        [2] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_2,
        [4] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_4,
        [5] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_5,
        [6] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_6,
        [8] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_8,
        /* Wire 0.17 amendment, WI-F08: the fault's recovery rule. */
        [9] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_9,
        [10] = FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_10,
    };
    /* An acknowledgement fails only as NOT_FOUND; a recovery names its reply (0: not found). */
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_FAULT_ACKNOWLEDGE || reply == 0U) {
        return ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_0);
    }
    if (reply < sizeof(replies) / sizeof(replies[0]) && replies[reply] != 0) {
        return ui_string(replies[reply]);
    }
    (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_CODE_FORMAT),
                   (unsigned int)reply);
    return buffer;
}

static bool open_faults(furnace_hmi_operator_screens_t *explorer);
static bool open_decision(furnace_hmi_operator_screens_t *explorer);

/* Show an outcome other than accepted; the controller's state stays what its status says. */
static void show_command_problem(furnace_hmi_operator_screens_t *explorer, bool stop,
                                 furnace_hmi_operator_request_kind_t kind,
                                 const furnace_hmi_command_feedback_t *feedback)
{
    char buffer[96];
    const char *detail;
    furnace_hmi_ui_string_id_t title = FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_REJECTED_TITLE;
    switch (feedback->state) {
    case FURNACE_HMI_FEEDBACK_REJECTED:
        detail = (kind == FURNACE_HMI_OPERATOR_REQUEST_FAULT_ACKNOWLEDGE ||
                  kind == FURNACE_HMI_OPERATOR_REQUEST_FAULT_RECOVERY)
                     ? fault_reply_text(kind, feedback->reason, buffer, sizeof(buffer))
                     : run_reason_text(feedback->reason, buffer, sizeof(buffer));
        break;
    case FURNACE_HMI_FEEDBACK_REFUSED:
        detail = service_reason_text(feedback->reason, buffer, sizeof(buffer));
        break;
    case FURNACE_HMI_FEEDBACK_UNRESOLVED:
        title = FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_UNRESOLVED_TITLE;
        detail = ui_string(stop ? FURNACE_HMI_UI_STRING_UI_LAB_STOP_UNRESOLVED_DETAIL
                                : FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_UNRESOLVED_DETAIL);
        break;
    default:
        title = FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_NOT_SENT_TITLE;
        detail = ui_string(feedback->reason == FURNACE_HMI_NOT_SENT_BUSY ? FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_BUSY_DETAIL
                           : feedback->reason == FURNACE_HMI_NOT_SENT_SUPERSEDED_BY_STOP
                               ? FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_SUPERSEDED_DETAIL
                               : FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_NOT_SENT_DETAIL);
        break;
    }
    /* An open Faults dialog or decision panel keeps the operator's place and shows the answer in it. */
    if (explorer->faults_open || explorer->decision_open) {
        (void)snprintf(explorer->modal_note, sizeof(explorer->modal_note),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_NOTE_FORMAT), ui_string(title), detail);
        if (explorer->decision_open) {
            (void)open_decision(explorer);
        } else {
            (void)open_faults(explorer);
        }
        return;
    }
    (void)open_dialog(explorer, ui_string(title), detail, OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
}

/* --- The controller's library: saves and deletes (no simulated answers, M21-7b) --- */

static size_t library_slot_of(const furnace_hmi_operator_program_t *programs, uint32_t id);

/* PROGRAM_SAVE_RESULT and PROGRAM_DELETE_RESULT results. */
#define LIBRARY_RESULT_INVALID 1U
#define LIBRARY_RESULT_ACKNOWLEDGMENT_REQUIRED 9U

/* A text from a table by code, or the code in `format`. */
static const char *coded_text(const furnace_hmi_ui_string_id_t *table, size_t count, uint8_t code,
                              furnace_hmi_ui_string_id_t format, char *buffer, size_t capacity)
{
    if (code < count && table[code] != 0) {
        return ui_string(table[code]);
    }
    (void)snprintf(buffer, capacity, ui_string(format), (unsigned int)code);
    return buffer;
}

/* Why the controller refused a library change; for an invalid program, its first error. */
static const char *library_reason_text(const furnace_hmi_command_feedback_t *feedback, char *buffer,
                                       size_t capacity)
{
    static const furnace_hmi_ui_string_id_t results[] = {
        [2] = FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_2, [3] = FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_3,
        [4] = FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_4, [5] = FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_5,
        [6] = FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_6, [7] = FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_7,
        [8] = FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_8,
    };
    /* core/program's validation codes (field and reason). */
    static const furnace_hmi_ui_string_id_t fields[] = {
        [3] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_FIELD_3, [4] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_FIELD_4,
        [5] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_FIELD_5, [6] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_FIELD_6,
        [7] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_FIELD_7, [8] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_FIELD_8,
        [9] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_FIELD_9,
    };
    static const furnace_hmi_ui_string_id_t reasons[] = {
        [3] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_3, [4] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_4,
        [6] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_6, [7] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_7,
        [8] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_8, [9] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_9,
        [10] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_10, [11] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_11,
        [12] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_12, [13] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_13,
        [14] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_14, [15] = FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_15,
    };
    if (feedback->reason != LIBRARY_RESULT_INVALID) {
        return coded_text(results, sizeof(results) / sizeof(results[0]), feedback->reason,
                          FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_CODE_FORMAT, buffer, capacity);
    }
    char field_buffer[32];
    char reason_buffer[40];
    const char *field = coded_text(fields, sizeof(fields) / sizeof(fields[0]), feedback->error_field,
                                   FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_FIELD_CODE_FORMAT, field_buffer,
                                   sizeof(field_buffer));
    const char *reason = coded_text(reasons, sizeof(reasons) / sizeof(reasons[0]), feedback->error_reason,
                                    FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_REASON_CODE_FORMAT, reason_buffer,
                                    sizeof(reason_buffer));
    if (feedback->error_stage < FURNACE_HMI_OPERATOR_MAX_STAGES) {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_INVALID_STAGE_FORMAT),
                       (unsigned int)feedback->error_stage + 1U, field, reason);
    } else {
        (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_INVALID_FORMAT), field,
                       reason);
    }
    return buffer;
}

/* A program Start, Confirm or Cancel (M21-7b). */
static bool is_start_request(furnace_hmi_operator_request_kind_t kind)
{
    return kind == FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM || kind == FURNACE_HMI_OPERATOR_REQUEST_START_CONFIRM ||
           kind == FURNACE_HMI_OPERATOR_REQUEST_START_CANCEL;
}

/* Send a library change or a program Start step; its answer arrives as the ordinary command's
 * feedback. */
static void send_controller_change(furnace_hmi_operator_screens_t *explorer,
                                   const furnace_hmi_operator_request_t *change)
{
    const furnace_hmi_operator_request_t sent = *change;

    if (explorer->command_awaiting) {
        const furnace_hmi_command_feedback_t busy = {.state = FURNACE_HMI_FEEDBACK_NOT_SENT,
                                                     .reason = FURNACE_HMI_NOT_SENT_BUSY};
        explorer->settings_deleting = false;
        show_command_problem(explorer, false, sent.kind, &busy);
        return;
    }
    post_request(explorer, sent.kind);
    if (explorer->request.kind != sent.kind) {
        /* A Stop is being sent: nothing else goes out until it is answered, and that is said. */
        explorer->settings_deleting = false;
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_NOT_SENT_TITLE),
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_STOPPED_DETAIL), OPERATOR_ACTION_CLOSE_MODAL,
                          NULL, OPERATOR_TONE_PRIMARY);
        return;
    }
    explorer->library_request = sent;
    explorer->library_request.run_id = explorer->request.run_id;
    explorer->request = explorer->library_request;
    const bool start = is_start_request(sent.kind);
    (void)open_dialog(explorer,
                      ui_string(start ? FURNACE_HMI_UI_STRING_UI_LAB_START_SENDING_TITLE
                                      : FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_SENDING_TITLE),
                      ui_string(start ? FURNACE_HMI_UI_STRING_UI_LAB_START_SENDING_DETAIL
                                      : FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_SENDING_DETAIL),
                      OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
}

/* A delete of the program in `slot`, as the controller listed it. */
static void library_delete_request(const furnace_hmi_operator_screens_t *explorer, size_t slot,
                                   furnace_hmi_operator_request_t *change)
{
    (void)memset(change, 0, sizeof(*change));
    change->kind = FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE;
    change->program_id = explorer->programs[slot].id;
    change->program_revision = explorer->programs[slot].revision;
    copy_text_bounded(change->program_name, sizeof(change->program_name), program_name_text(explorer, slot));
}

/* Settings > Delete programs: the next one, or the result once none is left. */
static void settings_delete_next(furnace_hmi_operator_screens_t *explorer)
{
    while (explorer->settings_delete_count > 0U) {
        const uint32_t id = explorer->settings_delete_ids[--explorer->settings_delete_count];
        const size_t slot = library_slot_of(explorer->programs, id);
        furnace_hmi_operator_request_t change;

        if (slot >= FURNACE_HMI_OPERATOR_MAX_PROGRAMS) {
            continue; /* no longer in the library */
        }
        library_delete_request(explorer, slot, &change);
        send_controller_change(explorer, &change);
        return;
    }
    explorer->settings_deleting = false;
    char detail[96];
    (void)snprintf(detail, sizeof(detail),
                   ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_PROGRAMS_DELETED_DETAIL_FORMAT),
                   (unsigned int)explorer->settings_deleted);
    clear_modal(explorer);
    (void)rebuild_page(explorer);
    (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_PROGRAMS_DELETED), detail);
}

/* The controller asks the operator to acknowledge this curing estimate before it saves (PROG-11);
 * the labs' simulated controller asks the same (M21-7d-2). Acknowledge saves again. */
static void open_save_acknowledgement(furnace_hmi_operator_screens_t *explorer, uint32_t estimate_s)
{
    char duration[32];
    char detail[192];
    (void)snprintf(duration, sizeof(duration), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES),
                   (long)((estimate_s / 60U) + (estimate_s % 60U != 0U ? 1U : 0U)));
    (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_ACKNOWLEDGE_FORMAT), duration);
    (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_ACKNOWLEDGE_TITLE), detail,
                      OPERATOR_ACTION_SAVE_ACKNOWLEDGED, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_ACKNOWLEDGE_CONFIRM),
                      OPERATOR_TONE_PRIMARY);
}

/* The controller answered a save or a delete. Only SAVED and DELETED change what is shown, and
 * only through the library it lists again; every other answer keeps the editor's draft. */
static void library_change_done(furnace_hmi_operator_screens_t *explorer,
                                furnace_hmi_operator_request_kind_t kind,
                                const furnace_hmi_command_feedback_t *feedback)
{
    const char *name = explorer->library_request.program_name;
    char detail[192];

    if (feedback->state == FURNACE_HMI_FEEDBACK_ACCEPTED) {
        if (kind == FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE && explorer->settings_deleting) {
            explorer->settings_deleted++;
            settings_delete_next(explorer);
            return;
        }
        clear_modal(explorer);
        if (kind == FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE) {
            if (explorer->program_editor_active && explorer->editor_session == explorer->save_editor_session) {
                /* A new program is in the library once it is listed again: Programs shows it. */
                explorer->page = explorer->program_editor_new ? FURNACE_HMI_OPERATOR_PAGE_PROGRAMS
                                                              : explorer->program_editor_return_page;
                clear_staged_session(explorer);
                explorer->program_stage_page = 0U;
            }
            log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_PROGRAM_SAVED, name);
            (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_SAVED_DETAIL_FORMAT),
                           name);
            (void)rebuild_page(explorer);
            (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_SAVED), detail,
                              OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
            return;
        }
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_PROGRAM_DELETED, name);
        (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_DELETED_DETAIL_FORMAT),
                       name);
        if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL ||
            explorer->page == FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES ||
            explorer->page == FURNACE_HMI_OPERATOR_PAGE_PROGRAM_LOADING) {
            explorer->page = FURNACE_HMI_OPERATOR_PAGE_PROGRAMS;
        }
        (void)rebuild_page(explorer);
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_DELETED), detail,
                          OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        return;
    }
    explorer->settings_deleting = false;
    if (feedback->state == FURNACE_HMI_FEEDBACK_REJECTED && kind == FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE &&
        feedback->reason == LIBRARY_RESULT_ACKNOWLEDGMENT_REQUIRED && feedback->curing_estimate_s > 0U) {
        /* Saved only with the operator's acknowledgement of exactly this estimate (PROG-11). */
        explorer->library_request.acknowledged_duration_s = feedback->curing_estimate_s;
        open_save_acknowledgement(explorer, feedback->curing_estimate_s);
        return;
    }
    if (feedback->state == FURNACE_HMI_FEEDBACK_REJECTED) {
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_NOT_ACCEPTED),
                          library_reason_text(feedback, detail, sizeof(detail)), OPERATOR_ACTION_CLOSE_MODAL, NULL,
                          OPERATOR_TONE_PRIMARY);
        return;
    }
    if (feedback->state == FURNACE_HMI_FEEDBACK_UNRESOLVED) {
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_UNRESOLVED_TITLE),
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_UNRESOLVED_DETAIL),
                          OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        return;
    }
    show_command_problem(explorer, false, kind, feedback);
}

static void start_change_done(furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_request_kind_t kind,
                              const furnace_hmi_command_feedback_t *feedback);

#define OPERATOR_CLOCK_RESULT_OUT_OF_RANGE 1U
#define OPERATOR_CLOCK_RESULT_SESSION_ACTIVE 2U

/* The controller answered CLOCK_SET (M21-7e): what it decided; the clock it keeps comes with the
 * observation (furnace_hmi_operator_screens_set_clock). */
static void clock_change_done(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_command_feedback_t *feedback)
{
    furnace_hmi_ui_string_id_t detail = FURNACE_HMI_UI_STRING_COUNT;

    if (feedback->state == FURNACE_HMI_FEEDBACK_ACCEPTED) {
        (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_TIME_SET_TITLE),
                                    ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_TIME_SET_DETAIL));
        return;
    }
    if (feedback->state == FURNACE_HMI_FEEDBACK_UNRESOLVED) {
        /* It may have been applied: not "not set" (M21-7e review). STATUS shows the clock. */
        (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_UNCONFIRMED_TITLE),
                                    ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_UNKNOWN));
        return;
    }
    if (feedback->state == FURNACE_HMI_FEEDBACK_REJECTED &&
               feedback->reason == OPERATOR_CLOCK_RESULT_OUT_OF_RANGE) {
        detail = FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_OUT_OF_RANGE;
    } else if (feedback->state == FURNACE_HMI_FEEDBACK_REJECTED &&
               feedback->reason == OPERATOR_CLOCK_RESULT_SESSION_ACTIVE) {
        detail = FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_SESSION_ACTIVE;
    }
    if (detail == FURNACE_HMI_UI_STRING_COUNT) {
        show_command_problem(explorer, false, FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET, feedback);
        return;
    }
    (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_REFUSED_TITLE),
                                ui_string(detail));
}

/* CONTROLLER_RESTART_RESULT results (controller interface, Restart; WI-H09). */
#define OPERATOR_RESTART_RESULT_SESSION_ACTIVE 1U
#define OPERATOR_RESTART_RESULT_UNSUPPORTED 6U

/* The controller answered "Restart furnace" (WI-H09): accepted, refused with its reason, or unknown. */
static void restart_change_done(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_command_feedback_t *feedback)
{
    /* By result, SESSION_ACTIVE 1 to UNSUPPORTED 6. */
    static const furnace_hmi_ui_string_id_t reasons[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DURING_RUN,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DURING_COOLING,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_IN_PROGRESS,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_HEATER_NOT_OFF,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_RECORDS_PENDING,
        FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNSUPPORTED,
    };

    if (feedback->state == FURNACE_HMI_FEEDBACK_ACCEPTED) {
        (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_ACCEPTED),
                                    ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_ACCEPTED_DETAIL));
        return;
    }
    if (feedback->state == FURNACE_HMI_FEEDBACK_UNRESOLVED) {
        /* It may have been done: never "refused". The session the display finds tells. */
        (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNKNOWN),
                                    ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNKNOWN_DETAIL));
        return;
    }
    if (feedback->state == FURNACE_HMI_FEEDBACK_REJECTED && feedback->reason >= OPERATOR_RESTART_RESULT_SESSION_ACTIVE &&
        feedback->reason <= OPERATOR_RESTART_RESULT_UNSUPPORTED) {
        (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_REFUSED),
                                    ui_string(reasons[feedback->reason - OPERATOR_RESTART_RESULT_SESSION_ACTIVE]));
        return;
    }
    show_command_problem(explorer, false, FURNACE_HMI_OPERATOR_REQUEST_CONTROLLER_RESTART, feedback);
}

/* "Restart furnace" on a controller (WI-H09): CONTROLLER_RESTART, confirmed. */
static void send_restart(furnace_hmi_operator_screens_t *explorer)
{
    clear_modal(explorer);
    if (explorer->command_awaiting || stop_in_progress(explorer)) {
        const furnace_hmi_command_feedback_t busy = {.state = FURNACE_HMI_FEEDBACK_NOT_SENT,
                                                     .reason = FURNACE_HMI_NOT_SENT_BUSY};
        show_command_problem(explorer, false, FURNACE_HMI_OPERATOR_REQUEST_CONTROLLER_RESTART, &busy);
        return;
    }
    post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_CONTROLLER_RESTART);
}

/* Set date & time on a controller (M21-7e): CLOCK_SET with the picked minute, UTC. */
static void send_clock(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer->command_awaiting || stop_in_progress(explorer)) {
        const furnace_hmi_command_feedback_t busy = {.state = FURNACE_HMI_FEEDBACK_NOT_SENT,
                                                     .reason = FURNACE_HMI_NOT_SENT_BUSY};
        clear_modal(explorer);
        show_command_problem(explorer, false, FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET, &busy);
        return;
    }
    post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET);
    explorer->request.clock_wall_ms =
        (int64_t)furnace_hmi_operator_clock_minute(&explorer->clock_draft) * 60000;
    clear_modal(explorer);
}

/* The ordinary command's outcome arrived (or it could not be handed over). */
static void ordinary_command_done(furnace_hmi_operator_screens_t *explorer,
                                  const furnace_hmi_command_feedback_t *feedback)
{
    const furnace_hmi_operator_request_kind_t kind = explorer->command_kind;
    explorer->command_awaiting = false;
    explorer->command_kind = FURNACE_HMI_OPERATOR_REQUEST_NONE;
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE || kind == FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE) {
        library_change_done(explorer, kind, feedback);
        flush_manual_retarget(explorer);
        return;
    }
    if (is_start_request(kind)) {
        start_change_done(explorer, kind, feedback);
        return;
    }
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET) {
        clock_change_done(explorer, feedback);
        flush_manual_retarget(explorer);
        return;
    }
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_CONTROLLER_RESTART) {
        restart_change_done(explorer, feedback);
        return;
    }
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_RECORDING_CHANGE) {
        /* WI-H13: Settings > Recording shows the answer; the settings in effect come with the client's. */
        explorer->recording_outcome =
            feedback->state == FURNACE_HMI_FEEDBACK_ACCEPTED ? FURNACE_HMI_OPERATOR_SETTING_APPLIED
            : feedback->state == FURNACE_HMI_FEEDBACK_UNRESOLVED ? FURNACE_HMI_OPERATOR_SETTING_UNKNOWN
            : feedback->state != FURNACE_HMI_FEEDBACK_REJECTED ? FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED
            : feedback->reason == OPERATOR_RECORDING_RESULT_OUT_OF_RANGE ? FURNACE_HMI_OPERATOR_SETTING_OUT_OF_RANGE
            : feedback->reason == OPERATOR_RECORDING_RESULT_SESSION_ACTIVE ? FURNACE_HMI_OPERATOR_SETTING_SESSION_ACTIVE
            : feedback->reason == OPERATOR_RECORDING_RESULT_BUSY ? FURNACE_HMI_OPERATOR_SETTING_BUSY
            : feedback->reason == OPERATOR_RECORDING_RESULT_ENGINEERING_ONLY ? FURNACE_HMI_OPERATOR_SETTING_ENGINEERING_ONLY
                                                                               : FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED;
        if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_SETTINGS) {
            (void)rebuild_page_keeping_modal(explorer);
        }
        flush_manual_retarget(explorer);
        return;
    }
    if (kind == FURNACE_HMI_OPERATOR_REQUEST_PLANNING_REFERENCE) {
        /* Settings shows the controller's answer; the value in effect comes with the observation. */
        explorer->setting_outcome =
            feedback->state == FURNACE_HMI_FEEDBACK_ACCEPTED ? FURNACE_HMI_OPERATOR_SETTING_APPLIED
            : feedback->state == FURNACE_HMI_FEEDBACK_UNRESOLVED ? FURNACE_HMI_OPERATOR_SETTING_UNKNOWN
            : feedback->state != FURNACE_HMI_FEEDBACK_REJECTED ? FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED
            : feedback->reason == OPERATOR_SETTING_RESULT_OUT_OF_RANGE ? FURNACE_HMI_OPERATOR_SETTING_OUT_OF_RANGE
            : feedback->reason == OPERATOR_SETTING_RESULT_SESSION_ACTIVE ? FURNACE_HMI_OPERATOR_SETTING_SESSION_ACTIVE
            : feedback->reason == OPERATOR_SETTING_RESULT_BUSY ? FURNACE_HMI_OPERATOR_SETTING_BUSY
                                                               : FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED;
        if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_SETTINGS) {
            (void)rebuild_page_keeping_modal(explorer);
        }
        flush_manual_retarget(explorer);
        return;
    }
    if (feedback->state != FURNACE_HMI_FEEDBACK_ACCEPTED) {
        if (kind == FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET) {
            /* Not applied: the controller's target and rate are shown again; nothing is resent. */
            explorer->manual_retarget_wanted = false;
        }
        /* Readiness is asked for in the background; its outcome is not the operator's. */
        if (kind != FURNACE_HMI_OPERATOR_REQUEST_START_PREPARE) {
            show_command_problem(explorer, false, kind, feedback);
        }
    }
    flush_manual_retarget(explorer);
}

static bool feedback_final(const furnace_hmi_command_feedback_t *feedback, uint32_t submission)
{
    return submission != 0U && feedback->submission == submission &&
           feedback->state != FURNACE_HMI_FEEDBACK_NONE && feedback->state != FURNACE_HMI_FEEDBACK_PENDING;
}

/* Each slot's outcome, from the observation. In the labs only a program Start awaits one
 * (answered_by_controller); their Stop is answered at once. */
static void follow_commands(furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    if (explorer->command_awaiting && feedback_final(&state->command_feedback, explorer->command_submission)) {
        ordinary_command_done(explorer, &state->command_feedback);
    }
    if (explorer->stop_awaiting && feedback_final(&state->stop_feedback, explorer->stop_submission)) {
        explorer->stop_awaiting = false;
        if (state->stop_feedback.state != FURNACE_HMI_FEEDBACK_ACCEPTED) {
            show_command_problem(explorer, true, FURNACE_HMI_OPERATOR_REQUEST_STOP, &state->stop_feedback);
        }
    }
}

static bool text_is_blank(const char *text)
{
    for (; text != NULL && *text != '\0'; ++text) {
        if (!isspace((unsigned char)*text)) {
            return false;
        }
    }
    return true;
}

/* Web programEditorErrors: the first problem with the open program draft, from the controller's
 * check (WI-A06); otherwise buffer says where the check stands, or the curing estimate. */
static bool program_editor_error(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity)
{
    return program_check_note(explorer, true, buffer, capacity);
}

/* The program editor's draft as a program (stages only; no name or identity). */
static void editor_program(const furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_program_t *program)
{
    (void)memset(program, 0, sizeof(*program));
    program->present = true;
    const size_t count = editor_stage_count(explorer);
    program->stage_count = (uint8_t)(count > FURNACE_HMI_OPERATOR_MAX_STAGES ? FURNACE_HMI_OPERATOR_MAX_STAGES : count);
    for (size_t index = 0U; index < program->stage_count; ++index) {
        const operator_stage_fixture_t stage = program_stage(explorer, index);
        const bool hold = fixture_stage_kind(&stage) == OPERATOR_DRAFT_STAGE_HOLD;
        program->stages[index] = (furnace_hmi_operator_program_stage_t) {
            hold ? FURNACE_HMI_OPERATOR_STAGE_HOLD : FURNACE_HMI_OPERATOR_STAGE_HEATING,
            stage.target_c, hold ? 0 : stage.delta_c_per_minute, stage.duration_minutes
        };
    }
}

/* Save the program editor's draft into the library (web saveProgramEditor):
 * a new program takes a free slot, an edited one keeps its place. Opens the
 * saved program's details. */
static void commit_program_editor(furnace_hmi_operator_screens_t *explorer)
{
    char error[112];
    if (program_editor_error(explorer, error, sizeof(error))) {
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_NOT_ACCEPTED), error,
                          OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        return;
    }
    if (!explorer->simulated_responses) {
        /* The controller's library: it validates and stores the program; the editor stays open
         * with its draft until the controller has answered (M21-7b). */
        furnace_hmi_operator_request_t change;
        (void)memset(&change, 0, sizeof(change));
        change.kind = FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE;
        editor_program(explorer, &change.program);
        copy_text_bounded(change.program_name, sizeof(change.program_name), explorer->program_editor_name);
        if (!explorer->program_editor_new) {
            change.program_id = selected_program_entry(explorer)->id;
            change.program_revision = selected_program_entry(explorer)->revision;
        }
        explorer->save_editor_session = explorer->editor_session;
        send_controller_change(explorer, &change);
        return;
    }
    size_t slot = explorer->selected_program;
    if (explorer->program_editor_new) {
        slot = FURNACE_HMI_OPERATOR_MAX_PROGRAMS;
        for (size_t index = 0U; index < FURNACE_HMI_OPERATOR_MAX_PROGRAMS; ++index) {
            if (!explorer->programs[index].present) {
                slot = index;
                break;
            }
        }
        if (slot >= FURNACE_HMI_OPERATOR_MAX_PROGRAMS) {
            (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_NOT_ACCEPTED),
                              ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_LIBRARY_FULL),
                              OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
            return;
        }
    }
    /* The simulated controller, as the controller (PROG-11): an estimate above the advisory
     * duration is saved only once the operator has acknowledged exactly that estimate. The estimate
     * and the comparison are its check's (WI-A06), which the labs answer at once. */
    const furnace_hmi_program_check_answer_t *checked = current_answer(explorer);
    const int64_t estimate = checked != NULL ? (int64_t)checked->curing_estimate_s : 0;
    const bool acknowledged = explorer->library_request.kind == FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE &&
                              (int64_t)explorer->library_request.acknowledged_duration_s == estimate;
    (void)memset(&explorer->library_request, 0, sizeof(explorer->library_request));
    if (checked != NULL && checked->exceeds_recommended && !acknowledged) {
        /* Acknowledge marks it (OPERATOR_ACTION_SAVE_ACKNOWLEDGED); closing the dialog does not. */
        explorer->library_request.acknowledged_duration_s = (uint32_t)estimate;
        open_save_acknowledgement(explorer, (uint32_t)estimate);
        return;
    }
    furnace_hmi_operator_program_t saved;
    editor_program(explorer, &saved);
    if (!explorer->program_editor_new) {
        saved.id = explorer->programs[slot].id;
        saved.revision = explorer->programs[slot].revision + 1U;
    }
    saved.library = !explorer->program_editor_new && explorer->programs[slot].library;
    saved.name_string = saved.library ? explorer->programs[slot].name_string : 0U;
    char name[FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY];
    copy_text_bounded(name, sizeof(name), explorer->program_editor_name);
    explorer->programs[slot] = saved;
    /* A library program keeps its catalogue name unless the operator renamed it. */
    if (saved.library && strcmp(name, ui_string((furnace_hmi_ui_string_id_t)saved.name_string)) == 0) {
        explorer->program_name_overrides[slot][0] = '\0';
    }
    else {
        copy_text_bounded(explorer->program_name_overrides[slot], FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY, name);
    }
    log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_PROGRAM_SAVED, program_name_text(explorer, slot));
    clear_staged_session(explorer);
    clear_modal(explorer);
    explorer->selected_program = (uint8_t)slot;
    explorer->program_stage_page = 0U;
    explorer->page = FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL;
    (void)rebuild_page(explorer);
}

/* Remove a program from the library, its favourite and its recent entry (the
 * controller's answer to a delete request; the simulated one accepts it). */
static bool remove_program(furnace_hmi_operator_screens_t *explorer, uint8_t program)
{
    if (!program_listed(explorer, program)) {
        return false;
    }
    log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_PROGRAM_DELETED, program_name_text(explorer, program));
    if (program_is_favourite(explorer, program)) {
        (void)toggle_program_favourite(explorer, program);
    }
    size_t kept = 0U;
    for (size_t index = 0U; index < explorer->recent_count; ++index) {
        if (explorer->quick_launch_recent[index] != program) {
            explorer->quick_launch_recent[kept++] = explorer->quick_launch_recent[index];
        }
    }
    explorer->recent_count = (uint8_t)kept;
    memset(&explorer->programs[program], 0, sizeof(explorer->programs[program]));
    explorer->program_name_overrides[program][0] = '\0';
    if (explorer->selected_program == program) {
        explorer->selected_program = (uint8_t)listed_program_at(explorer, 0U) % FURNACE_HMI_OPERATOR_MAX_PROGRAMS;
    }
    explorer->program_page = 0U;
    return true;
}

/* Delete on Program details: remove it and show the library. */
static void delete_selected_program(furnace_hmi_operator_screens_t *explorer)
{
    const uint8_t program = explorer->selected_program;
    if (!program_listed(explorer, program)) {
        return;
    }
    if (!explorer->simulated_responses) {
        /* The controller deletes it; the library it lists again no longer has it (M21-7b). */
        furnace_hmi_operator_request_t change;
        library_delete_request(explorer, program, &change);
        send_controller_change(explorer, &change);
        return;
    }
    char detail[96];
    (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_DELETED_DETAIL_FORMAT),
                   program_name_text(explorer, program));
    (void)remove_program(explorer, program);
    clear_modal(explorer);
    explorer->page = FURNACE_HMI_OPERATOR_PAGE_PROGRAMS;
    (void)rebuild_page(explorer);
    (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_DELETED), detail);
}

static void begin_program_editor(
    furnace_hmi_operator_screens_t *explorer,
    bool new_program
)
{
    clear_staged_session(explorer);
    /* The draft is made from the program as it is now, frozen (M21-7b review). Its estimate is
     * the controller's for that revision, not for the draft: the editor shows the stages' sum. */
    if (new_program) {
        (void)memset(&explorer->editor_base, 0, sizeof(explorer->editor_base));
        explorer->editor_base.present = true;
    } else {
        explorer->editor_base = explorer->programs[explorer->selected_program % FURNACE_HMI_OPERATOR_MAX_PROGRAMS];
    }
    explorer->editor_base.curing_estimate_s = 0U;
    explorer->editor_base_valid = true;
    explorer->editor_session++;
    explorer->program_editor_active = true;
    explorer->program_editor_new = new_program;
    explorer->program_editor_return_page = new_program
        ? FURNACE_HMI_OPERATOR_PAGE_PROGRAMS
        : FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL;
    explorer->staged_session_active = true;
    explorer->staged_program = explorer->selected_program;
    explorer->staged_stage_count = new_program
        ? 0U
        : (uint8_t)program_authored_stage_count(selected_program_entry(explorer));
    copy_text_bounded(
        explorer->program_editor_name,
        sizeof(explorer->program_editor_name),
        new_program ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NEW_PROGRAM_NAME)
                    : program_name_text(explorer, explorer->selected_program));
    explorer->program_stage_page = 0U;
}

/* Actions that would change controller state: answered only by a simulation (see the content). */
static bool action_needs_controller(operator_action_t action)
{
    switch (action) {
    case OPERATOR_ACTION_RUNNING:
    case OPERATOR_ACTION_START_AGAIN:
    case OPERATOR_ACTION_PAUSE_PREVIEW:
    case OPERATOR_ACTION_RESUME_PREVIEW:
    case OPERATOR_ACTION_STOP_PREVIEW:
    case OPERATOR_ACTION_ACKNOWLEDGE_PREVIEW:
    case OPERATOR_ACTION_DELETE_REQUESTED:
    case OPERATOR_ACTION_CONFIRM_SAVE_ALL:
    case OPERATOR_ACTION_SHOW_SAVE:
    case OPERATOR_ACTION_SETTINGS_CLOCK_SET:
    case OPERATOR_ACTION_SETTINGS_RESET_CONFIRM:
    case OPERATOR_ACTION_SETTINGS_DELETE_CONFIRM:
    case OPERATOR_ACTION_SETTINGS_RESTART_DISPLAY_CONFIRM:
    case OPERATOR_ACTION_SETTINGS_ASSESS_RESTART:
    case OPERATOR_ACTION_SETTINGS_RESTART_CONFIRM:
    case OPERATOR_ACTION_DEVICE_MAINTENANCE_DONE:
    case OPERATOR_ACTION_MANUAL_START:
    case OPERATOR_ACTION_MANUAL_STOP:
    case OPERATOR_ACTION_MANUAL_PAUSE:
    case OPERATOR_ACTION_MANUAL_NEW:
    case OPERATOR_ACTION_TOGGLE_LIGHT:
        return true;
    default:
        return false;
    }
}

/* The overlay and an empty dialog column, as open_dialog builds them. */
static lv_obj_t *open_panel(furnace_hmi_operator_screens_t *explorer, bool danger)
{
    clear_modal(explorer);
    lv_obj_t *overlay = lv_obj_create(explorer->root);
    if (overlay == NULL) {
        return NULL;
    }
    explorer->modal = overlay;
    lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
    operator_theme_background(overlay, FURNACE_HMI_COLOR_SCRIM, LV_PART_MAIN);
    lv_obj_set_style_border_width(overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(overlay, 0, LV_PART_MAIN);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_FLOATING);
    remove_scroll(overlay);
    lv_obj_t *dialog = create_panel(overlay, true);
    if (dialog == NULL) {
        clear_modal(explorer);
        return NULL;
    }
    operator_theme_dialog(dialog, danger);
    lv_obj_set_size(dialog, dialog_width(explorer), LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(dialog, lv_obj_get_height(explorer->root) - 2 * OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_all(dialog, OPERATOR_DIALOG_PADDING, LV_PART_MAIN);
    lv_obj_set_style_pad_row(dialog, OPERATOR_DIALOG_GAP, LV_PART_MAIN);
    lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);
    lv_obj_center(dialog);
    return dialog;
}

static lv_obj_t *panel_text(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *label = create_label(parent, text, font, color);
    if (label != NULL) {
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(label, lv_pct(100));
    }
    return label;
}

static lv_obj_t *panel_actions(lv_obj_t *dialog)
{
    lv_obj_t *actions = create_transparent_container(dialog);
    if (actions != NULL) {
        mark_edge_row(actions, OPERATOR_EDGE_TOP);
        lv_obj_set_width(actions, lv_pct(100));
        lv_obj_set_height(actions, OPERATOR_DIALOG_BUTTON_HEIGHT);
        lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(actions, 8, LV_PART_MAIN);
    }
    return actions;
}

/* What the Faults dialog shows; it is rebuilt only when this changes, so a tap is never lost. */
static uint32_t faults_signature(const furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    uint32_t sum = 2166136261U;
    const uint32_t parts[] = { state->faults_known, state->fault_count, state->fault_total,
                               explorer->command_awaiting, state_is_current(state), stop_in_progress(explorer),
                               state->faults_outdated, state->heating_inhibited };
    for (size_t index = 0U; index < sizeof(parts) / sizeof(parts[0]); ++index) {
        sum = (sum ^ parts[index]) * 16777619U;
    }
    for (uint8_t index = 0U; index < state->fault_count; ++index) {
        const furnace_hmi_fault_entry_t *f = &state->faults[index];
        const uint32_t entry = (uint32_t)f->fault_id | ((uint32_t)f->source << 8) | ((uint32_t)f->recovery << 16) |
                               ((uint32_t)f->active << 24) | ((uint32_t)f->latched << 25) |
                               ((uint32_t)f->acknowledged << 26) | ((uint32_t)f->continuable << 27) |
                               ((uint32_t)f->covered << 28);
        sum = (sum ^ entry) * 16777619U;
        sum = (sum ^ f->fault_class) * 16777619U;
        sum = (sum ^ f->covered_repeats) * 16777619U;
        sum = (sum ^ f->cover_exhaustions) * 16777619U;
    }
    for (const char *c = explorer->modal_note; *c != '\0'; ++c) {
        sum = (sum ^ (uint8_t)*c) * 16777619U;
    }
    return sum;
}

/* Acknowledge for an entry not yet seen; Recover for an acknowledged latch the operator may clear. */
static bool fault_offers(const furnace_hmi_fault_entry_t *f, int action)
{
    return action == OPERATOR_ACTION_FAULT_ACKNOWLEDGE
               ? !f->acknowledged
               : f->acknowledged && f->latched && f->recovery == FURNACE_HMI_FAULT_RECOVERY_OPERATOR;
}

/* Only SENSOR_CHANNEL (3) uses source as a channel. Process faults 1 and 2
 * name the measurement without pretending to identify a physical sensor. */
static bool sensor_detail(lv_obj_t *texts, const furnace_hmi_fault_entry_t *f)
{
    char fallback[32], detail[128];
    const char *classification = operator_fault_class(f->fault_class, fallback, sizeof(fallback));
    if (f->fault_id == 3U) {
        (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SENSOR_CHANNEL_FORMAT),
                       (unsigned)f->source, classification);
        classification = detail;
    }
    if (!panel_text(texts, classification, &furnace_hmi_font_regular_14, OPERATOR_TEXT)) { return false; }
    if (f->fault_class == 3U && f->latched) {
        if (!panel_text(texts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SENSOR_CRITICAL),
                        &furnace_hmi_font_regular_13, OPERATOR_THEME_AMBER_TEXT)) { return false; }
    } else if (f->fault_class == 1U && f->active) {
        if (!panel_text(texts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SENSOR_WARNING),
                        &furnace_hmi_font_regular_13, OPERATOR_MUTED)) { return false; }
    }
    furnace_hmi_ui_string_id_t guidance;
    switch (f->recovery) {
    case FURNACE_HMI_FAULT_RECOVERY_AWAIT_CLEAR:
        guidance = FURNACE_HMI_UI_STRING_UI_LAB_SENSOR_CLEAR;
        break;
    case FURNACE_HMI_FAULT_RECOVERY_RESUME:
        guidance = FURNACE_HMI_UI_STRING_UI_LAB_SENSOR_RESUME;
        break;
    case FURNACE_HMI_FAULT_RECOVERY_OPERATOR:
        if (!f->latched) { return true; }
        guidance = f->acknowledged ? FURNACE_HMI_UI_STRING_UI_LAB_SENSOR_RECOVERY
                                   : FURNACE_HMI_UI_STRING_UI_LAB_SENSOR_ACK;
        break;
    default: return true;
    }
    return panel_text(texts, ui_string(guidance), &furnace_hmi_font_regular_13, OPERATOR_MUTED) != NULL;
}

static bool fault_command_available(const furnace_hmi_operator_screens_t *explorer)
{
    return state_is_current(explorer->state) && explorer->state->faults_known &&
           !explorer->state->faults_outdated && !explorer->command_awaiting && !stop_in_progress(explorer);
}

/* One entry: its name, its state, and the actions the controller allows (ADR-0018). */
static bool add_fault_row(furnace_hmi_operator_screens_t *explorer, lv_obj_t *list, uint8_t index)
{
    const furnace_hmi_fault_entry_t *f = &explorer->state->faults[index];
    char name[48];
    char status[96];
    lv_obj_t *row = create_transparent_container(list);
    if (row == NULL) {
        return false;
    }
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 8, LV_PART_MAIN);
    lv_obj_t *texts = create_transparent_container(row);
    if (texts == NULL) {
        return false;
    }
    lv_obj_set_size(texts, 0, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(texts, 1);
    lv_obj_set_flex_flow(texts, LV_FLEX_FLOW_COLUMN);
    const char *separator = ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIST_SEPARATOR);
    (void)snprintf(status, sizeof(status), "%s%s%s%s%s",
                   ui_string(f->active ? FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACTIVE : FURNACE_HMI_UI_STRING_UI_LAB_FAULT_CLEARED),
                   f->latched ? separator : "", f->latched ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_LATCHED) : "",
                   f->acknowledged ? separator : "",
                   f->acknowledged ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGED) : "");
    if (panel_text(texts, operator_fault_title(f->fault_id, name, sizeof(name)), &furnace_hmi_font_semibold_15,
                   f->active ? OPERATOR_THEME_AMBER_TEXT : OPERATOR_TEXT) == NULL ||
        panel_text(texts, status, &furnace_hmi_font_regular_13, OPERATOR_MUTED) == NULL) {
        return false;
    }
    if (f->fault_id >= 1U && f->fault_id <= 3U && state_is_current(explorer->state) &&
        !explorer->state->faults_outdated && !sensor_detail(texts, f)) {
        return false;
    }
    /* WI-F03: what a Continue covered, for this run or earlier, and whether its cover ran out. */
    if (f->covered || f->covered_repeats > 0U) {
        char cover[96];
        (void)snprintf(cover, sizeof(cover),
                       ui_string(f->covered ? FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVERED_THIS_RUN
                                            : FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVERED_EARLIER),
                       (unsigned int)f->covered_repeats);
        if (f->cover_exhaustions > 0U) {
            const size_t used = strlen(cover);
            (void)snprintf(cover + used, sizeof(cover) - used, "%s%s", separator,
                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVER_USED_UP));
        }
        if (panel_text(texts, cover, &furnace_hmi_font_regular_13, OPERATOR_MUTED) == NULL) {
            return false;
        }
    }
    if (f->recovery == FURNACE_HMI_FAULT_RECOVERY_PROTECTIVE_EXTERNAL &&
        panel_text(texts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RESET_EXTERNAL), &furnace_hmi_font_regular_13,
                   OPERATOR_MUTED) == NULL) {
        return false;
    }
    /* WI-F08: only a service action recovers it, so no Recover is offered. */
    if (f->recovery == FURNACE_HMI_FAULT_RECOVERY_SERVICE &&
        panel_text(texts, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_SERVICE_NEEDED), &furnace_hmi_font_regular_13,
                   OPERATOR_MUTED) == NULL) {
        return false;
    }
    const bool can_send = fault_command_available(explorer);
    /* The action names the entry, never its place in a list that may change (review L1). */
    const int entry = (int)f->fault_id | ((int)f->source << 8);
    lv_obj_t *action = NULL;
    if (fault_offers(f, OPERATOR_ACTION_FAULT_ACKNOWLEDGE)) {
        action = create_modal_button(explorer, row, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE),
                                     OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_FAULT_ACKNOWLEDGE, entry);
    }
    else if (fault_offers(f, OPERATOR_ACTION_FAULT_RECOVER)) {
        action = create_modal_button(explorer, row, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER),
                                     OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_FAULT_RECOVER, entry);
    }
    if (action != NULL) {
        lv_obj_set_size(action, 150, 44);
        if (!can_send) { lv_obj_add_state(action, LV_STATE_DISABLED); }
    }
    return true;
}

/* The controller's fault entries with Acknowledge and Recover (owner 2026-11-11). */
static bool open_faults(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *dialog = open_panel(explorer, true);
    if (dialog == NULL) {
        return false;
    }
    explorer->faults_open = true;
    explorer->faults_signature = faults_signature(explorer);
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    if (panel_text(dialog, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_TITLE), &furnace_hmi_font_semibold_20,
                   OPERATOR_TEXT) == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_t *list = create_transparent_container(dialog);
    if (list == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_set_width(list, lv_pct(100));
    lv_obj_set_height(list, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(list, lv_obj_get_height(explorer->root) - 200, LV_PART_MAIN);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 10, LV_PART_MAIN);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    if (!state_is_current(state) || state->faults_outdated) {
        (void)panel_text(list, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_REFRESHING),
                         &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT);
    } else if (state->heating_inhibited) {
        (void)panel_text(list, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_HEATING_INHIBITED),
                         &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT);
    }
    if (state_is_current(state) && !state->faults_outdated &&
        (!state->faults_known || state->fault_count == 0U)) {
        (void)panel_text(list, ui_string(state->faults_known ? FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_NONE
                                                             : FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_UNAVAILABLE),
                         &furnace_hmi_font_regular_14, OPERATOR_TEXT);
    }
    for (uint8_t index = 0U; index < state->fault_count; ++index) {
        if (!add_fault_row(explorer, list, index)) {
            clear_modal(explorer);
            return false;
        }
    }
    if (state->fault_total > state->fault_count) {
        char more[48];
        (void)snprintf(more, sizeof(more), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_MORE_FORMAT),
                       (unsigned int)(state->fault_total - state->fault_count));
        (void)panel_text(list, more, &furnace_hmi_font_regular_13, OPERATOR_MUTED);
    }
    if (explorer->modal_note[0] != '\0') {
        (void)panel_text(dialog, explorer->modal_note, &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT);
    }
    lv_obj_t *actions = panel_actions(dialog);
    lv_obj_t *close = actions == NULL ? NULL :
        create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE), OPERATOR_TONE_PRIMARY,
                            OPERATOR_ACTION_CLOSE_MODAL, 0);
    if (close == NULL) {
        clear_modal(explorer);
        return false;
    }
    size_dialog_button(close);
    centre_lone_dialog_button(actions);
    return true;
}

static void format_decision_time(const furnace_hmi_operator_screens_t *explorer, char *buffer, size_t capacity)
{
    char clock[16];
    format_countdown_clock(clock, sizeof(clock), &explorer->state->decision_remaining_seconds, true);
    (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_TIME_FORMAT), clock);
}

/* Continue and Stop follow the link and the commands on every observation (review H1). */
static void follow_decision_buttons(furnace_hmi_operator_screens_t *explorer)
{
    const bool current = state_is_current(explorer->state);
    set_button_enabled(explorer->decision_continue_button,
                       current && !explorer->command_awaiting && !stop_in_progress(explorer));
    set_button_enabled(explorer->decision_stop_button, current && !explorer->stop_awaiting);
}

/* The quality decision (ADR-0019, owner 2026-11-11): not closable; Continue and Stop. */
static bool open_decision(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *dialog = open_panel(explorer, true);
    if (dialog == NULL) {
        return false;
    }
    explorer->decision_open = true;
    char name[48];
    char title[96];
    char left[48];
    explorer->decision_shown_fault = explorer->state->decision_fault_id;
    if (explorer->decision_shown_fault == 0U) {
        copy_text_bounded(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_TITLE));
    }
    else {
        (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_TITLE_FORMAT),
                       operator_fault_title(explorer->decision_shown_fault, name, sizeof(name)));
    }
    format_decision_time(explorer, left, sizeof(left));
    lv_obj_t *time_label = NULL;
    if (panel_text(dialog, title, &furnace_hmi_font_semibold_20, OPERATOR_TEXT) == NULL ||
        panel_text(dialog, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_DETAIL), &furnace_hmi_font_regular_14,
                   OPERATOR_TEXT) == NULL ||
        (time_label = panel_text(dialog, left, &furnace_hmi_font_semibold_15, OPERATOR_THEME_AMBER_TEXT)) == NULL) {
        clear_modal(explorer);
        return false;
    }
    explorer->decision_time_label = time_label;
    if (explorer->modal_note[0] != '\0') {
        (void)panel_text(dialog, explorer->modal_note, &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT);
    }
    lv_obj_t *actions = panel_actions(dialog);
    lv_obj_t *proceed = actions == NULL ? NULL :
        create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE),
                            OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_DECISION_CONTINUE, 0);
    lv_obj_t *stop = actions == NULL ? NULL :
        create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW),
                            OPERATOR_TONE_DANGER, OPERATOR_ACTION_DECISION_STOP, 0);
    if (proceed == NULL || stop == NULL) {
        clear_modal(explorer);
        return false;
    }
    size_dialog_button(proceed);
    size_dialog_button(stop);
    explorer->decision_continue_button = proceed;
    explorer->decision_stop_button = stop;
    follow_decision_buttons(explorer);
    return true;
}

/* --- Program Start on a controller (no simulated answers, M21-7b) --- */

#define START_REASON_BUSY 6U

/* The controller's start rejection or invalidation reason (furnace_start_reason). */
static const char *start_reason_text(uint8_t reason, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t reasons[] = {
        [6] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_6,   [7] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_7,
        [8] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_8,   [10] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_10,
        [12] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_12, [17] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_17,
        [18] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_18, [19] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_19,
        [20] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_20, [22] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_22,
        [23] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_23, [24] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_24,
        [26] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_26, [27] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_27,
        [28] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_28, [30] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_30,
        [33] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_33, [34] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_34,
        [35] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_35, [36] = FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_36,
    };
    return coded_text(reasons, sizeof(reasons) / sizeof(reasons[0]), reason,
                      FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_CODE_FORMAT, buffer, capacity);
}

/* 0.1 degrees as "82.4". */
static void format_decicelsius(int32_t decicelsius, char *buffer, size_t capacity)
{
    const int64_t magnitude = decicelsius < 0 ? -(int64_t)decicelsius : decicelsius;
    char number[24];
    (void)snprintf(number, sizeof(number), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECIMAL_FORMAT),
                   (long)(magnitude / 10), (long)(magnitude % 10));
    (void)snprintf(buffer, capacity, "%s%s", decicelsius < 0 ? "-" : "", number);
}

/* Seconds as whole minutes, rounded up. */
static void format_seconds_as_minutes(uint32_t seconds, char *buffer, size_t capacity)
{
    (void)snprintf(buffer, capacity, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES),
                   (long)((seconds / 60U) + (seconds % 60U != 0U ? 1U : 0U)));
}

/* The listed program the controller names, or the name the Start was sent with. */
static const char *start_program_name(const furnace_hmi_operator_screens_t *explorer, uint32_t program_id)
{
    const size_t slot = library_slot_of(explorer->programs, program_id);
    return slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS ? program_name_text(explorer, slot) : explorer->start_name;
}

/* The transaction is one this display has a proposal for (open or ended): not "waiting". */
static bool start_is_this_displays(const furnace_hmi_dashboard_state_t *state, uint32_t transaction_id)
{
    return state->start_proposal.state != FURNACE_HMI_START_PROPOSAL_NONE &&
           state->start_proposal.transaction_id == transaction_id;
}

/*
 * The proposal panel (ADR-0013, PROGRAM_AND_STARTUP_MODEL): the measured temperature, the
 * stage the run starts at, every skipped stage, the controller's estimate, a duration to
 * acknowledge and its warnings; Confirm and Cancel only, no closing. Confirm is off while
 * the temperature is not valid. Shown also for a proposal that came after its Start became
 * unresolved; the HMI never cancels one by itself.
 */
static bool proposal_superseded(const furnace_hmi_dashboard_state_t *state)
{
    return state->start_pending_transaction_id == state->start_proposal.transaction_id &&
           state->start_pending_revision > state->start_proposal.proposal_revision;
}

static bool open_proposal(furnace_hmi_operator_screens_t *explorer)
{
    /* Eighteen skipped stages, in any language, fit (M21-7b review). */
    static char items[FURNACE_HMI_DASHBOARD_MAX_SKIPPED_STAGES * 96U];
    static char line[sizeof(items) + 128U];
    const furnace_hmi_start_proposal_view_t *p = &explorer->state->start_proposal;
    char title[192];
    char value[32];
    char recommended[32];
    char maximum[32];
    lv_obj_t *dialog = open_panel(explorer, false);

    if (dialog == NULL) {
        return false;
    }
    explorer->proposal_open = true;
    explorer->proposal_shown_transaction = p->transaction_id;
    explorer->proposal_shown_revision = p->proposal_revision;
    explorer->proposal_shown_live = explorer->state->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    explorer->proposal_shown_valid = p->measured_valid;
    explorer->proposal_shown_superseded = proposal_superseded(explorer->state);
    explorer->proposal_shown_remaining_s = p->remaining_curing_s;
    (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROPOSAL_TITLE_FORMAT),
                   start_program_name(explorer, p->program_id));
    bool built = panel_text(dialog, title, &furnace_hmi_font_semibold_20, OPERATOR_TEXT) != NULL;
    if (!explorer->proposal_shown_live) {
        copy_text_bounded(line, sizeof(line), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_LOST_DETAIL));
    } else if (explorer->proposal_shown_superseded) {
        copy_text_bounded(line, sizeof(line), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_10));
    } else if (p->measured_valid) {
        format_decicelsius(p->measured_decicelsius, value, sizeof(value));
        (void)snprintf(line, sizeof(line), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROPOSAL_MEASURED_FORMAT),
                       value, (unsigned int)p->proposed_stage + 1U);
    } else {
        copy_text_bounded(line, sizeof(line), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROPOSAL_MEASURED_INVALID));
    }
    built = built && panel_text(dialog, line, &furnace_hmi_font_regular_14,
                                p->measured_valid && !explorer->proposal_shown_superseded ? OPERATOR_TEXT : OPERATOR_THEME_AMBER_TEXT) != NULL;
    if (p->skipped_count > 0U) {
        size_t used = 0U;
        items[0] = '\0';
        for (uint8_t i = 0U; i < p->skipped_count && i < FURNACE_HMI_DASHBOARD_MAX_SKIPPED_STAGES; ++i) {
            char item[96];
            if (p->skipped[i].hold) {
                (void)snprintf(item, sizeof(item), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_SKIPPED_HOLD_FORMAT),
                               (unsigned int)p->skipped[i].index + 1U, (unsigned long)p->skipped[i].hold_minutes);
            } else {
                format_decicelsius(p->skipped[i].target_decicelsius, value, sizeof(value));
                (void)snprintf(item, sizeof(item),
                               ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_SKIPPED_HEATING_FORMAT),
                               (unsigned int)p->skipped[i].index + 1U, value);
            }
            const int written = snprintf(items + used, sizeof(items) - used, "%s%s",
                                         i > 0U ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIST_SEPARATOR) : "", item);
            used += (written > 0 && (size_t)written < sizeof(items) - used) ? (size_t)written : 0U;
        }
        (void)snprintf(line, sizeof(line), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROPOSAL_SKIPPED_FORMAT),
                       items);
        built = built && panel_text(dialog, line, &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT) != NULL;
    }
    format_seconds_as_minutes(p->remaining_curing_s, value, sizeof(value));
    (void)snprintf(line, sizeof(line), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROPOSAL_CURING_FORMAT), value);
    built = built && panel_text(dialog, line, &furnace_hmi_font_regular_14, OPERATOR_TEXT) != NULL;
    if (p->duration_ack_required) {
        format_seconds_as_minutes(p->recommended_s, recommended, sizeof(recommended));
        format_seconds_as_minutes(p->maximum_s, maximum, sizeof(maximum));
        (void)snprintf(line, sizeof(line), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROPOSAL_DURATION_FORMAT),
                       recommended, maximum, value);
        built = built && panel_text(dialog, line, &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT) != NULL;
    }
    static const furnace_hmi_ui_string_id_t warnings[] = {
        [1] = FURNACE_HMI_UI_STRING_UI_LAB_START_WARNING_1,
        [2] = FURNACE_HMI_UI_STRING_UI_LAB_START_WARNING_2,
    };
    for (uint8_t i = 0U; built && i < p->warnings_count && i < FURNACE_HMI_DASHBOARD_MAX_START_WARNINGS; ++i) {
        built = panel_text(dialog,
                           coded_text(warnings, sizeof(warnings) / sizeof(warnings[0]), p->warnings[i],
                                      FURNACE_HMI_UI_STRING_UI_LAB_START_WARNING_CODE_FORMAT, value, sizeof(value)),
                           &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT) != NULL;
    }
    if (built && explorer->modal_note[0] != '\0') {
        built = panel_text(dialog, explorer->modal_note, &furnace_hmi_font_regular_14, OPERATOR_THEME_AMBER_TEXT) != NULL;
    }
    lv_obj_t *actions = built ? panel_actions(dialog) : NULL;
    lv_obj_t *cancel = actions == NULL ? NULL :
        create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_CANCEL),
                            OPERATOR_TONE_DANGER, OPERATOR_ACTION_PROPOSAL_CANCEL, 0);
    lv_obj_t *confirm = actions == NULL ? NULL :
        create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM),
                            OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_PROPOSAL_CONFIRM, 0);
    if (cancel == NULL || confirm == NULL) {
        clear_modal(explorer);
        return false;
    }
    size_dialog_button(cancel);
    size_dialog_button(confirm);
    if (!p->measured_valid || explorer->proposal_shown_superseded) {
        lv_obj_add_state(confirm, LV_STATE_DISABLED);
    }
    return true;
}

/*
 * The controller holds a start transaction this display has no proposal for (its
 * proposal never arrived): it blocks every other Start. Cancel ends it; Keep leaves it.
 * Shown once per transaction, and again when a Start is refused because of it.
 */
static bool open_start_waiting(furnace_hmi_operator_screens_t *explorer)
{
    lv_obj_t *dialog = open_panel(explorer, true);

    if (dialog == NULL) {
        return false;
    }
    explorer->start_waiting_open = true;
    explorer->start_waiting_shown = explorer->state->start_pending_transaction_id;
    lv_obj_t *actions = NULL;
    if (panel_text(dialog, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_WAITING_TITLE), &furnace_hmi_font_semibold_20,
                   OPERATOR_TEXT) == NULL ||
        panel_text(dialog, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_WAITING_DETAIL), &furnace_hmi_font_regular_14,
                   OPERATOR_TEXT) == NULL ||
        (actions = panel_actions(dialog)) == NULL) {
        clear_modal(explorer);
        return false;
    }
    lv_obj_t *keep = create_modal_button(explorer, actions, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_WAITING_KEEP),
                                         OPERATOR_TONE_PRIMARY, OPERATOR_ACTION_CLOSE_MODAL, 0);
    lv_obj_t *cancel = create_modal_button(explorer, actions,
                                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_WAITING_CANCEL),
                                           OPERATOR_TONE_DANGER, OPERATOR_ACTION_START_WAITING_CANCEL, 0);
    if (keep == NULL || cancel == NULL) {
        clear_modal(explorer);
        return false;
    }
    size_dialog_button(keep);
    size_dialog_button(cancel);
    return true;
}

/* After each observation: the proposal panel follows the controller's proposal, and a
 * transaction this display has no proposal for is pointed out. */
static void follow_start(furnace_hmi_operator_screens_t *explorer)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    const furnace_hmi_start_proposal_view_t *p = &state->start_proposal;
    const bool open = p->state == FURNACE_HMI_START_PROPOSAL_OPEN;
    /* A Confirm or Cancel is on its way: its answer decides what is shown. */
    const bool answering = explorer->command_awaiting && is_start_request(explorer->command_kind);
    char reason[96];
    char detail[192];

    if (explorer->proposal_open) {
        if (!open) {
            clear_modal(explorer);
            if (p->state == FURNACE_HMI_START_PROPOSAL_INVALIDATED) {
                (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_INVALIDATED_FORMAT),
                               start_reason_text(p->invalidation_reason, reason, sizeof(reason)));
                (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_INVALIDATED_TITLE), detail,
                                  OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
            } else if (p->state == FURNACE_HMI_START_PROPOSAL_ENDED) {
                (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_INVALIDATED_TITLE),
                                  ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_ENDED_DETAIL),
                                  OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
            }
        } else if (p->transaction_id != explorer->proposal_shown_transaction ||
                   p->proposal_revision != explorer->proposal_shown_revision ||
                   (state->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT) != explorer->proposal_shown_live ||
                   p->measured_valid != explorer->proposal_shown_valid ||
                   proposal_superseded(state) != explorer->proposal_shown_superseded) {
            /* A changed proposal is shown as it now is (a new revision must be confirmed). */
            explorer->modal_note[0] = '\0';
            (void)open_proposal(explorer);
        }
        return;
    }
    if (open && !answering && !explorer->faults_open && !explorer->decision_open && explorer->keyboard_mode == 0U) {
        (void)open_proposal(explorer);
        return;
    }
    const uint32_t pending = state->start_pending_transaction_id;
    if (pending == 0U) {
        /* IDs may repeat after a controller restart: a later one is pointed out again. */
        explorer->start_waiting_shown = 0U;
    }
    if (explorer->start_waiting_open) {
        if (pending == 0U || pending != explorer->start_waiting_shown || start_is_this_displays(state, pending)) {
            clear_modal(explorer);
        }
        return;
    }
    if (pending != 0U && !answering && !start_is_this_displays(state, pending) &&
        pending != explorer->start_waiting_shown && explorer->modal == NULL &&
        !(explorer->command_awaiting && explorer->command_kind == FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM)) {
        (void)open_start_waiting(explorer);
    }
}

/* The controller answered a Start, a Confirm or a Cancel. Only the controller's run makes a
 * program run; a proposal is never "started". */
static void start_change_done(furnace_hmi_operator_screens_t *explorer, furnace_hmi_operator_request_kind_t kind,
                              const furnace_hmi_command_feedback_t *feedback)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    char reason[128];

    explorer->modal_note[0] = '\0';
    switch (feedback->state) {
    case FURNACE_HMI_FEEDBACK_ACCEPTED: {
        clear_modal(explorer);
        if (kind != FURNACE_HMI_OPERATOR_REQUEST_START_CANCEL) {
            /* The run started: it is the running and the most recent program. The controller's
             * by its ID; the labs' programs have none: the one the Start named. */
            size_t slot = explorer->simulated_responses
                ? FURNACE_HMI_OPERATOR_MAX_PROGRAMS
                : library_slot_of(explorer->programs, explorer->library_request.program_id);
            if (slot >= FURNACE_HMI_OPERATOR_MAX_PROGRAMS) {
                slot = explorer->start_program_slot;
            }
            explorer->run_stopped = false;
            if (slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS) {
                explorer->running_program = (uint8_t)slot;
                record_recent_program(explorer, (uint8_t)slot);
            }
        }
        return;
    }
    case FURNACE_HMI_FEEDBACK_PROPOSED:
        /* The proposal panel opens from the controller's proposal (follow_start, this same pass). */
        clear_modal(explorer);
        return;
    case FURNACE_HMI_FEEDBACK_REJECTED: {
        const char *text = start_reason_text(feedback->reason, reason, sizeof(reason));
        if (kind == FURNACE_HMI_OPERATOR_REQUEST_START_CONFIRM &&
            state->start_proposal.state == FURNACE_HMI_START_PROPOSAL_OPEN) {
            /* The proposal still stands (for example in a newer revision): shown again, with why. */
            copy_text_bounded(explorer->modal_note, sizeof(explorer->modal_note), text);
            (void)open_proposal(explorer);
            return;
        }
        if (kind == FURNACE_HMI_OPERATOR_REQUEST_START_CONFIRM &&
            state->start_proposal.state == FURNACE_HMI_START_PROPOSAL_INVALIDATED) {
            /* Withdrawn at the confirmation: the controller's reason for it, not only "withdrawn". */
            char detail[192];
            (void)snprintf(detail, sizeof(detail), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_INVALIDATED_FORMAT),
                           start_reason_text(state->start_proposal.invalidation_reason, reason, sizeof(reason)));
            (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_INVALIDATED_TITLE), detail,
                              OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
            return;
        }
        if (kind == FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM && feedback->reason == START_REASON_BUSY &&
            state->start_pending_transaction_id != 0U &&
            !start_is_this_displays(state, state->start_pending_transaction_id)) {
            (void)open_start_waiting(explorer);
            return;
        }
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_REJECTED_TITLE), text,
                          OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        return;
    }
    default:
        clear_modal(explorer);
        show_command_problem(explorer, false, kind, feedback);
        return;
    }
}

/* A Start of the program in `slot` (the controller's ID and revision). */
static void request_program_start(furnace_hmi_operator_screens_t *explorer, size_t slot)
{
    furnace_hmi_operator_request_t change;

    if (!program_listed(explorer, slot) || explorer->programs[slot].damaged) {
        return;
    }
    (void)memset(&change, 0, sizeof(change));
    change.kind = FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM;
    change.program_id = explorer->programs[slot].id;
    change.program_revision = explorer->programs[slot].revision;
    /* The stages too: the labs' simulated controller has no library of its own. */
    change.program = explorer->programs[slot];
    copy_text_bounded(change.program_name, sizeof(change.program_name), program_name_text(explorer, slot));
    copy_text_bounded(explorer->start_name, sizeof(explorer->start_name), change.program_name);
    explorer->selected_program = (uint8_t)slot;
    send_controller_change(explorer, &change);
}

/* Confirm exactly the proposal on screen; Cancel it; or cancel a waiting transaction. */
static void answer_proposal(furnace_hmi_operator_screens_t *explorer, operator_action_t action)
{
    const furnace_hmi_dashboard_state_t *state = explorer->state;
    const furnace_hmi_start_proposal_view_t *p = &state->start_proposal;
    furnace_hmi_operator_request_t change;

    (void)memset(&change, 0, sizeof(change));
    if (action == OPERATOR_ACTION_START_WAITING_CANCEL) {
        /* Only the transaction the notice names. */
        if (!explorer->start_waiting_open || state->start_pending_transaction_id == 0U ||
            state->start_pending_transaction_id != explorer->start_waiting_shown) {
            clear_modal(explorer);
            return;
        }
        change.kind = FURNACE_HMI_OPERATOR_REQUEST_START_CANCEL;
        change.transaction_id = state->start_pending_transaction_id;
        send_controller_change(explorer, &change);
        return;
    }
    if (p->state != FURNACE_HMI_START_PROPOSAL_OPEN) {
        /* A late tap: the proposal ended meanwhile, and what is shown now says why (review R1). */
        if (explorer->proposal_open) {
            clear_modal(explorer);
        }
        return;
    }
    if (!explorer->proposal_open || p->transaction_id != explorer->proposal_shown_transaction ||
        p->proposal_revision != explorer->proposal_shown_revision) {
        /* Not the proposal drawn: nothing is sent, and the panel shows the current one. */
        (void)open_proposal(explorer);
        return;
    }
    change.transaction_id = p->transaction_id;
    change.program_id = p->program_id;
    change.program_revision = p->program_revision;
    copy_text_bounded(change.program_name, sizeof(change.program_name), start_program_name(explorer, p->program_id));
    if (action == OPERATOR_ACTION_PROPOSAL_CANCEL) {
        change.kind = FURNACE_HMI_OPERATOR_REQUEST_START_CANCEL;
    } else {
        if (!p->measured_valid || proposal_superseded(state)) {
            return;
        }
        change.kind = FURNACE_HMI_OPERATOR_REQUEST_START_CONFIRM;
        change.proposal_revision = p->proposal_revision;
        change.proposed_stage = p->proposed_stage;
        /* The operator accepts the estimate the panel shows (START-16: at least the controller's
         * current estimate, at most the maximum; a longer one now is refused and shown again). */
        change.accepted_duration_s = p->duration_ack_required ? explorer->proposal_shown_remaining_s : 0U;
    }
    send_controller_change(explorer, &change);
}

/*
 * After each observation (also the labs' simulated ones): the decision panel opens
 * while the controller awaits a decision and closes when it no longer does; its
 * countdown follows; an open Faults dialog follows the controller's list; the
 * Start proposal follows (follow_start).
 */
static void follow_modals(furnace_hmi_operator_screens_t *explorer)
{
    const bool deciding = explorer->state->awaiting_decision;
    if (deciding && !explorer->decision_open) {
        explorer->modal_note[0] = '\0';
        (void)open_decision(explorer);
        return;
    }
    if (!deciding && explorer->decision_open) {
        clear_modal(explorer);
        /* An alert that came during the decision is shown now (review M1). */
        if (explorer->pending_alert != 0U) {
            const uint8_t alert = explorer->pending_alert;
            explorer->pending_alert = 0U;
            (void)open_alert(explorer, alert);
        }
        return;
    }
    if (explorer->decision_open) {
        if (explorer->state->decision_fault_id != explorer->decision_shown_fault) {
            (void)open_decision(explorer);
            return;
        }
        char left[48];
        format_decision_time(explorer, left, sizeof(left));
        if (explorer->decision_time_label != NULL) {
            lv_label_set_text(explorer->decision_time_label, left);
        }
        follow_decision_buttons(explorer);
        return;
    }
    if (explorer->faults_open && faults_signature(explorer) != explorer->faults_signature) {
        (void)open_faults(explorer);
    }
    follow_start(explorer);
}

/* Controller actions that are commands now (M21-5b): Manual, Pause, Resume and Stop. */
static bool action_connected(operator_action_t action)
{
    switch (action) {
    case OPERATOR_ACTION_MANUAL_START:
    case OPERATOR_ACTION_MANUAL_STOP:
    case OPERATOR_ACTION_MANUAL_PAUSE:
    case OPERATOR_ACTION_MANUAL_NEW:
    case OPERATOR_ACTION_PAUSE_PREVIEW:
    case OPERATOR_ACTION_RESUME_PREVIEW:
    case OPERATOR_ACTION_STOP_PREVIEW:
    /* M21-7b: the controller's library. The stage editor's Save changes only the draft. */
    case OPERATOR_ACTION_SHOW_SAVE:
    case OPERATOR_ACTION_CONFIRM_SAVE_ALL:
    case OPERATOR_ACTION_DELETE_REQUESTED:
    case OPERATOR_ACTION_SETTINGS_DELETE_CONFIRM:
    /* M21-7b: a program Start, answered by the controller's proposal or its run. */
    case OPERATOR_ACTION_RUNNING:
    case OPERATOR_ACTION_START_AGAIN:
    /* M21-7e: the controller's clock. */
    case OPERATOR_ACTION_SETTINGS_CLOCK_SET:
    /* WI-H09: "Restart furnace". */
    case OPERATOR_ACTION_SETTINGS_ASSESS_RESTART:
    case OPERATOR_ACTION_SETTINGS_RESTART_CONFIRM:
        return true;
    default:
        return false;
    }
}

/* On the Device log with the controller's history: the host reads it (M21-7c). */
static void ask_history_on_log(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer->history != NULL && explorer->device_tab == OPERATOR_DEVICE_TAB_COMPONENTS) {
        explorer->history_read_wanted = true;
    }
}

static void apply_action(
    furnace_hmi_operator_screens_t *explorer,
    operator_action_t action,
    int value
)
{
    if (explorer == NULL) {
        return;
    }
    /* Renaming outside the editor changes the library; inside, only the draft. */
    const bool library_rename = action == OPERATOR_ACTION_SHOW_RENAME && !explorer->program_editor_active;
    if (!explorer->simulated_responses && ((action_needs_controller(action) && !action_connected(action)) ||
                                           library_rename)) {
        /* Requirement 7 of M21-2b: no controller command yet, and no simulated outcome either. */
        clear_modal(explorer);
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ACTION_NOT_CONNECTED_TITLE),
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ACTION_NOT_CONNECTED_DETAIL),
                          OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        return;
    }
    switch (action) {
    case OPERATOR_ACTION_HOME:
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_HOME);
        break;
    case OPERATOR_ACTION_MANUAL:
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_MANUAL);
        break;
    case OPERATOR_ACTION_PROGRAM_EDITOR:
        /* From any page: a program the editors would round, or cannot read, is not edited. */
        if (!explorer->simulated_responses &&
            (selected_program_entry(explorer)->inexact || selected_program_entry(explorer)->damaged)) {
            break;
        }
        if (!editing_offered(explorer)) {
            show_limits_unknown(explorer);
            break;
        }
        begin_program_editor(explorer, false);
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR);
        break;
    case OPERATOR_ACTION_PROGRAMS:
    case OPERATOR_ACTION_BACK_PROGRAMS:
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_PROGRAMS);
        break;
    case OPERATOR_ACTION_RUN_HISTORY:
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY);
        break;
    case OPERATOR_ACTION_RUN_HISTORY_REFRESH:
        explorer->run_records_read_wanted = !explorer->simulated_responses;
        break;
    case OPERATOR_ACTION_OPEN_RUN_RECORD:
        open_run_record(explorer, value);
        break;
    case OPERATOR_ACTION_RUN_REUSE: {
        const furnace_hmi_operator_program_t *source = run_source(explorer);
        if (source == NULL || explorer->page != FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD) {
            (void)rebuild_page(explorer);
            break;
        }
        begin_program_editor(explorer, true);
        /* Keep the blank editor's identity, name and estimate. Only stages come from the source. */
        memcpy(explorer->editor_base.stages, source->stages, sizeof(source->stages));
        explorer->editor_base.stage_count = source->stage_count;
        explorer->staged_stage_count = source->stage_count;
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR);
        break;
    }
    case OPERATOR_ACTION_RUN_RECORD_VIEW:
        explorer->run_record_stages_view = value == 1;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_RUN_STAGE_ROW:
        break; /* a stage's record is shown in full on its row */
    case OPERATOR_ACTION_PROGRAM_LOADING:
        if (value >= 0 && program_listed(explorer, (size_t)value)) {
            explorer->selected_program = (uint8_t)value;
        }
        (void)furnace_hmi_operator_screens_navigate(explorer,
                                                    FURNACE_HMI_OPERATOR_PAGE_PROGRAM_LOADING);
        break;
    case OPERATOR_ACTION_CONFIRM_START: {
        /* Program details ask before requesting a start (web confirmStart). */
        const furnace_hmi_operator_program_t *program = selected_program_entry(explorer);
        char title[96];
        char detail[96];
        (void)snprintf(title, sizeof(title),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM_TITLE_FORMAT),
                       program_name_text(explorer, explorer->selected_program));
        (void)snprintf(detail, sizeof(detail),
                       ui_string(program_authored_stage_count(program) == 1U
                                     ? FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM_DETAIL_ONE_FORMAT
                                     : FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM_DETAIL_FORMAT),
                       (unsigned int)program_authored_stage_count(program),
                       program_duration(program), program_maximum(program));
        (void)open_dialog(explorer, title, detail, OPERATOR_ACTION_RUNNING,
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM), OPERATOR_TONE_PRIMARY);
        break;
    }
    case OPERATOR_ACTION_RUNNING:
        /* Start request; Running opens when the controller reports the run. */
        clear_modal(explorer);
        /* The controller's program by ID and revision; it answers with a proposal or its run
         * (in the labs, the simulated controller, by the same rules). */
        request_program_start(explorer, explorer->selected_program);
        break;
    case OPERATOR_ACTION_PROGRAM_DETAIL:
        if (value >= 0 && program_listed(explorer, (size_t)value)) {
            explorer->selected_program = (uint8_t)value;
        }
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL);
        break;
    case OPERATOR_ACTION_PROGRAM_STAGES:
        (void)furnace_hmi_operator_screens_navigate(explorer,
                                                    FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES);
        break;
    case OPERATOR_ACTION_STAGE_EDITOR:
        if (value >= 0 && value < (int)editor_stage_count(explorer)) {
            if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR) {
                store_selected_stage_draft(explorer);
            } else if (!explorer->staged_session_active) {
                clear_staged_session(explorer);
                explorer->staged_session_active = true;
            }
            load_stage_draft(explorer, (uint8_t)value);
        }
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR);
        break;
    case OPERATOR_ACTION_MANUAL_START:
        if (!explorer->simulated_responses) {
            /* The session is the controller's once it reports it; nothing is assumed. */
            if (manual_start_possible(explorer)) {
                post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_MANUAL_START);
                (void)update_manual_run_state(explorer);
            }
            break;
        }
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_MANUAL_STARTED, "");
        explorer->manual_running = true;
        explorer->manual_paused = false;
        (void)update_manual_run_state(explorer);
        break;
    case OPERATOR_ACTION_MANUAL_STOP:
        if (!explorer->simulated_responses) {
            if (explorer->manual_running && !explorer->stop_awaiting) {
                post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_STOP);
                (void)update_manual_run_state(explorer);
            }
            break;
        }
        /* The controller stops heating and cools automatically; the session stays on screen. */
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_MANUAL_STOPPED, "");
        explorer->manual_running = false;
        explorer->manual_paused = false;
        explorer->manual_cooling = true;
        explorer->manual_cooling_seconds = 0U;
        (void)update_manual_run_state(explorer);
        break;
    case OPERATOR_ACTION_MANUAL_EXIT:
        leave_manual_session(explorer);
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_HOME);
        break;
    case OPERATOR_ACTION_MANUAL_NEW:
        /* A new session on the Manual page with the same target and rate. */
        leave_manual_session(explorer);
        prepare_start(explorer);
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_MANUAL_PAUSE:
        if (!explorer->simulated_responses) {
            /* value: what the button said when tapped (1 Resume); a changed state drops the tap. */
            if (explorer->manual_running && !explorer->command_awaiting && (value != 0) == explorer->manual_paused &&
                explorer->state->run_state != FURNACE_HMI_RUN_STATE_FAULT && !explorer->state->awaiting_decision) {
                post_request(explorer, explorer->manual_paused ? FURNACE_HMI_OPERATOR_REQUEST_RESUME
                                                               : FURNACE_HMI_OPERATOR_REQUEST_PAUSE);
                (void)update_manual_run_state(explorer);
            }
            break;
        }
        if (explorer->manual_running) {
            explorer->manual_paused = !explorer->manual_paused;
            (void)update_manual_run_state(explorer);
        }
        break;
    case OPERATOR_ACTION_MANUAL_EDIT_TARGET:
        (void)keyboard_open_number(
            explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_TARGET),
            explorer->manual_target_c, OPERATOR_KEYBOARD_TARGET_MANUAL_TARGET, 0U,
            OPERATOR_TARGET_MIN_C(explorer), OPERATOR_TARGET_MAX_C(explorer), 1, false);
        break;
    case OPERATOR_ACTION_MANUAL_EDIT_RATE:
        (void)keyboard_open_number(
            explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_RATE),
            explorer->manual_rate_tenths_c_per_minute,
            OPERATOR_KEYBOARD_TARGET_MANUAL_RATE, 0U,
            OPERATOR_RATE_MIN(explorer), OPERATOR_RATE_MAX(explorer), 1, true);
        break;
    case OPERATOR_ACTION_MANUAL_DECREMENT_TARGET:
        if (explorer->manual_target_c > OPERATOR_TARGET_MIN_C(explorer)) {
            --explorer->manual_target_c;
            manual_value_changed(explorer);
            (void)update_manual_prediction(explorer);
        }
        break;
    case OPERATOR_ACTION_MANUAL_INCREMENT_TARGET:
        if (explorer->manual_target_c < OPERATOR_TARGET_MAX_C(explorer)) {
            ++explorer->manual_target_c;
            manual_value_changed(explorer);
            (void)update_manual_prediction(explorer);
        }
        break;
    case OPERATOR_ACTION_MANUAL_DECREMENT_RATE:
        if (explorer->manual_rate_tenths_c_per_minute > OPERATOR_RATE_MIN(explorer)) {
            --explorer->manual_rate_tenths_c_per_minute;
            manual_value_changed(explorer);
            (void)update_manual_prediction(explorer);
        }
        break;
    case OPERATOR_ACTION_MANUAL_INCREMENT_RATE:
        if (explorer->manual_rate_tenths_c_per_minute < OPERATOR_RATE_MAX(explorer)) {
            ++explorer->manual_rate_tenths_c_per_minute;
            manual_value_changed(explorer);
            (void)update_manual_prediction(explorer);
        }
        break;
    case OPERATOR_ACTION_TOGGLE_COOLING:
        /* Show all measured cooling, or return to the start-of-cooling window. */
        explorer->running_cooling_full = !explorer->running_cooling_full;
        explorer->trajectory_domain_initialized = false;
        (void)rebuild_page(explorer);
        if (explorer->trajectory != NULL) {
            (void)update_trajectory(explorer);
        }
        break;
    case OPERATOR_ACTION_TOGGLE_LIGHT:
        explorer->manual_light_on = !explorer->manual_light_on;
        (void)update_header(explorer);
        break;
    case OPERATOR_ACTION_DEVICE:
        if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_SETTINGS &&
            settings_dirty(explorer)) {
            explorer->settings_pending_tab = UINT8_MAX;
            (void)settings_open_unsaved_dialog(explorer);
        }
        else {
            ask_history_on_log(explorer);
            (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_DEVICE);
        }
        break;
    case OPERATOR_ACTION_DEVICE_TAB:
        if (value >= 0 && value < OPERATOR_DEVICE_TAB_COUNT) {
            explorer->device_tab = (uint8_t)value;
            explorer->device_filter = OPERATOR_DEVICE_FILTER_ALL;
            explorer->device_page = 0U;
            explorer->device_component_selected = false;
            explorer->health_section = 0U;
            ask_history_on_log(explorer);
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_DEVICE_FILTER:
        if (value >= 0x100) {
            const uint8_t tab = (uint8_t)((unsigned)value >> 8);
            if (tab < OPERATOR_DEVICE_TAB_COUNT) {
                explorer->device_tab = tab;
                explorer->device_component_selected = false;
            }
            explorer->device_filter = (uint8_t)((unsigned)value & 0xFFU);
        }
        else if (value >= 0 && value <= OPERATOR_DEVICE_FILTER_ERRORS) {
            explorer->device_filter = (uint8_t)value;
        }
        explorer->device_page = 0U;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_DEVICE_PREVIOUS:
        if (explorer->device_page > 0U) {
            --explorer->device_page;
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_DEVICE_NEXT:
        if (explorer->device_page < UINT8_MAX) {
            ++explorer->device_page;
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_DEVICE_COMPONENT:
        if (value >= 0 && value < explorer->device_catalogue.component_count) {
            explorer->device_selected_component = (uint8_t)value;
            explorer->device_selected_task = 0U;
            explorer->device_component_selected = true;
            explorer->device_page = 0U;
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_DEVICE_BACK:
        explorer->device_component_selected = false;
        explorer->device_page = 0U;
        explorer->health_section = 0U;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_HEALTH_SECTION:
        if (value >= 0 && value < OPERATOR_HEALTH_SECTIONS) {
            explorer->health_section = (uint8_t)(value + 1);
            /* Storage and recording shows the recording settings: read them if not read yet. */
            if (value == OPERATOR_HEALTH_STORAGE && !explorer->simulated_responses &&
                (explorer->recording == NULL || !explorer->recording->valid)) {
                explorer->recording_read_wanted = true;
            }
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_DEVICE_PART_INFO:
        (void)device_show_part_info(explorer, explorer->device_selected_component);
        break;
    case OPERATOR_ACTION_DEVICE_TASK:
        if (value >= 0) {
            const uint8_t component = (uint8_t)((unsigned)value >> 8);
            const uint8_t task = (uint8_t)((unsigned)value & 0xFFU);
            explorer->device_selected_component = component;
            explorer->device_selected_task = task;
            (void)device_show_task(explorer, component, task);
        }
        break;
    case OPERATOR_ACTION_DEVICE_NOTICE:
        if (value == OPERATOR_DEVICE_FAULT_NOTICE) {
            (void)settings_show_message(
                explorer,
                ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FAULT_TITLE),
                ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_FAULT_DETAIL));
        }
        else if (value >= 0) {
            const uint8_t component = (uint8_t)((unsigned)value >> 8);
            const uint8_t task = (uint8_t)((unsigned)value & 0xFFU);
            (void)device_show_task(explorer, component, task);
        }
        break;
    case OPERATOR_ACTION_DEVICE_INFO:
        (void)device_show_info(explorer, (uint8_t)value);
        break;
    case OPERATOR_ACTION_DEVICE_MAINTENANCE_DONE:
        if (value >= 0) {
            device_complete_task(explorer, (uint8_t)((unsigned)value >> 8), (uint8_t)((unsigned)value & 0xFFU));
        }
        break;
    case OPERATOR_ACTION_DEVICE_HISTORY:
        (void)device_show_history(explorer, (uint8_t)value);
        break;
    case OPERATOR_ACTION_LOG_FILTER:
        if (value >= 0 && value < OPERATOR_LOG_FILTER_COUNT) {
            explorer->log_filter = (uint8_t)value;
            explorer->device_page = 0U;
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_DEVICE_LOG_ALARMS:
        explorer->device_tab = OPERATOR_DEVICE_TAB_COMPONENTS;
        explorer->log_filter = OPERATOR_LOG_ALARMS;
        explorer->device_page = 0U;
        explorer->device_component_selected = false;
        ask_history_on_log(explorer);
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_CONTROLLER_LOG_ENTRY:
        if (value >= 0 && value <= UINT16_MAX) {
            (void)controller_log_show_entry(explorer, (uint16_t)value);
        }
        break;
    case OPERATOR_ACTION_HISTORY_REFRESH:
        ask_history_on_log(explorer);
        break;
    case OPERATOR_ACTION_LOG_FILTERS_OPEN:
        explorer->log_filters_draft = explorer->log_filters;
        (void)log_open_filters(explorer);
        break;
    case OPERATOR_ACTION_LOG_FILTER_CHOOSE:
        if (value >= 0) {
            log_filters_choose(explorer, value);
        }
        break;
    case OPERATOR_ACTION_LOG_FILTERS_APPLY:
        clear_modal(explorer);
        explorer->log_filters = explorer->log_filters_draft;
        log_filters_changed(explorer);
        break;
    case OPERATOR_ACTION_LOG_FILTERS_CLEAR:
        (void)memset(&explorer->log_filters, 0, sizeof(explorer->log_filters));
        explorer->log_kind_set = false;
        log_filters_changed(explorer);
        break;
    case OPERATOR_ACTION_LOG_SUMMARY:
        explorer->log_summary = !explorer->log_summary;
        explorer->device_page = 0U;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_LOG_SUMMARY_ENTRY:
        if (value >= 0 && value <= UINT16_MAX) {
            (void)log_show_kind(explorer, (uint16_t)value);
        }
        break;
    case OPERATOR_ACTION_LOG_SUMMARY_SHOW:
        /* The event's entries in the List; only the screens judge it, so no read is asked. */
        clear_modal(explorer);
        explorer->log_kind = explorer->log_kind_pending;
        explorer->log_kind_set = true;
        explorer->log_summary = false;
        explorer->device_page = 0U;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS:
        (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_SETTINGS);
        break;
    case OPERATOR_ACTION_SETTINGS_TAB:
        if (value < 0 || !settings_tab_available(explorer, (uint8_t)value) ||
            (uint8_t)value == explorer->settings_tab) {
            break;
        }
        explorer->settings_pending_tab = (uint8_t)value;
        if (settings_dirty(explorer)) {
            (void)settings_open_unsaved_dialog(explorer);
        }
        else {
            explorer->settings_tab = (uint8_t)value;
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_SETTINGS_BRIGHTNESS_SET:
    case OPERATOR_ACTION_SETTINGS_BRIGHTNESS_STEP: {
        int32_t *brightness = &explorer->settings_candidate_numeric[OPERATOR_SETTINGS_NUMBER_BRIGHTNESS];
        const int32_t next = action == OPERATOR_ACTION_SETTINGS_BRIGHTNESS_SET
            ? value : *brightness + value * OPERATOR_SETTINGS_BRIGHTNESS_STEP;
        *brightness = next < OPERATOR_SETTINGS_BRIGHTNESS_MIN ? OPERATOR_SETTINGS_BRIGHTNESS_MIN
            : next > OPERATOR_SETTINGS_BRIGHTNESS_MAX ? OPERATOR_SETTINGS_BRIGHTNESS_MAX : next;
        (void)rebuild_page(explorer);
        break;
    }
    case OPERATOR_ACTION_SETTINGS_TOGGLE_MOTION:
        explorer->settings_candidate_reduced_motion = !explorer->settings_candidate_reduced_motion;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_SHOW_CHOICE:
        if (value >= 0 && value < OPERATOR_SETTINGS_CHOICE_COUNT) {
            (void)settings_open_choice(explorer, (uint8_t)value);
        }
        break;
    case OPERATOR_ACTION_SETTINGS_CHOOSE:
        if (value >= 0) {
            settings_apply_choice(explorer, explorer->settings_choice_kind, (uint8_t)value);
        }
        clear_modal(explorer);
        (void)settings_apply_presentation(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_TOGGLE_TIME_FORMAT:
        explorer->settings_candidate_24_hour = !explorer->settings_candidate_24_hour;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_EDIT_REFERENCE:
        if (planning_reference_changeable(explorer)) {
            (void)keyboard_open_number(
                explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE),
                explorer->planning_reference.decicelsius, OPERATOR_KEYBOARD_TARGET_PLANNING_REFERENCE, 0U,
                explorer->planning_reference.min_decicelsius, explorer->planning_reference.max_decicelsius,
                1, true);
        }
        break;
    case OPERATOR_ACTION_SETTINGS_EDIT_RECORDING: {
        const furnace_hmi_controller_recording_stream_t *s = recording_stream_at(explorer, value);
        if (recording_changeable(explorer, s)) {
            char name[48];
            char title[64];
            recording_stream_name(s->stream, name, sizeof(name));
            (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_KEYPAD_FORMAT), name);
            explorer->recording_edit_stream = (uint8_t)value;
            const uint32_t low = (s->min_ms + 999U) / 1000U;
            (void)keyboard_open_number(explorer, title, (int32_t)(s->interval_ms / 1000U),
                                       OPERATOR_KEYBOARD_TARGET_RECORDING_INTERVAL, 0U,
                                       (int32_t)(low > 0U ? low : 1U), (int32_t)(s->max_ms / 1000U), 1, false);
        }
        break;
    }
    case OPERATOR_ACTION_SETTINGS_RECORDING_PREVIOUS:
        if (explorer->recording_page > 0U) {
            --explorer->recording_page;
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_RECORDING_NEXT:
        if (explorer->recording_page < UINT8_MAX) {
            ++explorer->recording_page; /* bounded by the page count when built */
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_TOGGLE_RECORDING: {
        const furnace_hmi_controller_recording_stream_t *s = recording_stream_at(explorer, value);
        if (recording_changeable(explorer, s)) {
            change_recording(explorer, value, !s->enabled, s->interval_ms);
            (void)rebuild_page(explorer);
        }
        break;
    }
    case OPERATOR_ACTION_SETTINGS_SHOW_CLOCK:
        /* An unknown clock starts the picker at the first date the controller accepts. */
        explorer->clock_draft = explorer->clock_known
            ? explorer->clock
            : (furnace_hmi_operator_clock_t){ OPERATOR_CLOCK_YEAR_MIN, 1U, 1U, 0U, 0U };
        explorer->clock_draft_touched = false;
        (void)settings_open_clock(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_CLOCK_STEP:
        if (value >= 0) {
            const furnace_hmi_operator_clock_t before = explorer->clock_draft;
            clock_step(&explorer->clock_draft, (uint8_t)((unsigned)value >> 1),
                       ((unsigned)value & 1U) != 0U ? 1 : -1);
            /* A step at a limit changes nothing: still the placeholder. */
            explorer->clock_draft_touched = explorer->clock_draft_touched ||
                                            memcmp(&before, &explorer->clock_draft, sizeof(before)) != 0;
            (void)settings_open_clock(explorer);
        }
        break;
    case OPERATOR_ACTION_SETTINGS_CLOCK_SET:
        if (!explorer->simulated_responses) {
            /* The controller sets its clock and answers (M21-7e); the clock shown is its own. */
            send_clock(explorer);
            break;
        }
        /* The simulated controller accepts every request. */
        explorer->clock = explorer->clock_draft;
        clear_modal(explorer);
        (void)rebuild_page(explorer);
        (void)settings_show_message(
            explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_TIME_SET_TITLE),
            ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_TIME_SET_DETAIL));
        break;
    case OPERATOR_ACTION_SETTINGS_SHOW_CONNECTION_SETUP: {
        char title[64];
        (void)snprintf(title, sizeof(title), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SETUP_TITLE_FORMAT),
                       ui_string(value == 0 ? FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SERVER
                                            : FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_BLUETOOTH));
        (void)settings_show_message(
            explorer,
            title,
            value == 0 ? ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SETUP_SERVER)
                       : ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SETUP_BLUETOOTH));
        break;
    }
    case OPERATOR_ACTION_SETTINGS_SAVE:
        settings_copy_candidate_to_saved(explorer);
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_SETTINGS_SAVED, "");
        (void)rebuild_page(explorer);
        (void)settings_show_message(explorer,
                                     ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SAVED_TITLE),
                                     ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SAVED_DETAIL));
        break;
    case OPERATOR_ACTION_SETTINGS_DISCARD:
        settings_restore_saved(explorer);
        (void)settings_apply_presentation(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_UNSAVED_STAY:
        clear_modal(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_DISCARD_TO_TAB:
        settings_restore_saved(explorer);
        clear_modal(explorer);
        (void)settings_apply_presentation(explorer);
        if ((uint8_t)value == UINT8_MAX) {
            (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_DEVICE);
        }
        else {
            explorer->settings_tab = (uint8_t)value;
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_SETTINGS_SAVE_TO_TAB:
        settings_copy_candidate_to_saved(explorer);
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_SETTINGS_SAVED, "");
        clear_modal(explorer);
        if ((uint8_t)value == UINT8_MAX) {
            (void)furnace_hmi_operator_screens_navigate(explorer, FURNACE_HMI_OPERATOR_PAGE_DEVICE);
        }
        else {
            explorer->settings_tab = (uint8_t)value;
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_SETTINGS_SHOW_RESET:
        (void)settings_open_reset_dialog(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_RESET_SCOPE:
        if (value >= 0 && value <= 2) {
            (void)settings_reset_scope(explorer, (uint8_t)value);
        }
        break;
    case OPERATOR_ACTION_SETTINGS_RESET_CONFIRM: {
        const uint8_t scope = explorer->settings_pending_scope;
        if (scope == 0U || scope == 2U) {
            explorer->settings_candidate_numeric[OPERATOR_SETTINGS_NUMBER_BRIGHTNESS] = 80;
            explorer->settings_candidate_numeric[OPERATOR_SETTINGS_NUMBER_DIM] = 0;
            explorer->settings_candidate_reduced_motion = false;
            explorer->settings_candidate_running_view = 1U;
            explorer->settings_candidate_theme = 0U;
            explorer->settings_candidate_language = 0U;
        }
        if (scope == 1U || scope == 2U) {
            explorer->settings_candidate_24_hour = true;
            explorer->settings_candidate_date_format = 0U;
        }
        settings_copy_candidate_to_saved(explorer);
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_SETTINGS_SAVED, "");
        clear_modal(explorer);
        (void)settings_apply_presentation(explorer);
        (void)settings_show_message(explorer,
                                    ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_TITLE),
                                    ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESET_COMPLETE));
        break;
    }
    case OPERATOR_ACTION_SETTINGS_SHOW_DELETE_PROGRAMS:
        (void)settings_open_delete_dialog(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_DELETE_CONFIRM: {
        if (!explorer->simulated_responses) {
            /* The controller deletes the programs the dialog named, one at a time by ID (M21-7b). */
            explorer->settings_delete_pending = 0U;
            explorer->settings_deleted = 0U;
            explorer->settings_deleting = true;
            settings_delete_next(explorer);
            break;
        }
        /* The simulated controller accepts the deletion. */
        unsigned removed = 0U;
        for (size_t slot = 0U; slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS; ++slot) {
            if ((explorer->settings_delete_pending & (1U << slot)) != 0U && remove_program(explorer, (uint8_t)slot)) {
                ++removed;
            }
        }
        explorer->settings_delete_pending = 0U;
        char detail[96];
        (void)snprintf(detail, sizeof(detail),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_PROGRAMS_DELETED_DETAIL_FORMAT), removed);
        clear_modal(explorer);
        (void)rebuild_page(explorer);
        (void)settings_show_message(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_PROGRAMS_DELETED), detail);
        break;
    }
    case OPERATOR_ACTION_SETTINGS_SHOW_RESTART_DISPLAY:
        (void)open_dialog(explorer,
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DISPLAY_TITLE),
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DISPLAY_DETAIL),
                          OPERATOR_ACTION_SETTINGS_RESTART_DISPLAY_CONFIRM,
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DISPLAY_CONFIRM),
                          OPERATOR_TONE_DANGER);
        break;
    case OPERATOR_ACTION_SETTINGS_RESTART_DISPLAY_CONFIRM:
        clear_modal(explorer);
        (void)settings_show_message(
            explorer,
            ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DISPLAY_RESTART_PREVIEW),
            ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DISPLAY_COMPLETE));
        break;
    case OPERATOR_ACTION_SETTINGS_ASSESS_RESTART:
        (void)settings_open_restart_assessment(explorer);
        break;
    case OPERATOR_ACTION_SETTINGS_RESTART_CONFIRM:
        if (!explorer->simulated_responses) {
            send_restart(explorer); /* WI-H09: the controller answers */
            break;
        }
        clear_modal(explorer);
        (void)settings_show_restart_outcome(explorer);
        break;
    case OPERATOR_ACTION_BACK_PROGRAM_DETAIL:
        if (explorer->program_editor_active) {
            (void)furnace_hmi_operator_screens_navigate(
                explorer, FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR);
        }
        else {
            (void)furnace_hmi_operator_screens_navigate(
                explorer, FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL);
        }
        break;
    case OPERATOR_ACTION_PREVIOUS_PROGRAM_PAGE:
        if (explorer->program_page > 0U) {
            explorer->program_page--;
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_NEXT_PROGRAM_PAGE:
        if ((size_t)explorer->program_page + 1U <
            (listed_program_count(explorer) + 5U) / 6U) {
            explorer->program_page++;
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_PREVIOUS_STAGE_PAGE:
        if (explorer->program_stage_page > 0U) {
            explorer->program_stage_page--;
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_NEXT_STAGE_PAGE:
        if ((size_t)explorer->program_stage_page + 1U <
            (program_authored_stage_count(selected_program_entry(explorer)) + 8U) / 9U) {
            explorer->program_stage_page++;
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_PREVIOUS_STAGE:
        if (explorer->selected_stage > 0U) {
            store_selected_stage_draft(explorer);
            load_stage_draft(explorer, explorer->selected_stage - 1U);
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_NEXT_STAGE:
        if (explorer->selected_stage + 1U < stage_session_count(explorer)) {
            store_selected_stage_draft(explorer);
            load_stage_draft(explorer, explorer->selected_stage + 1U);
        }
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SHOW_NOTICES:
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NOTIFICATIONS),
                          "",
                          OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        break;
    case OPERATOR_ACTION_SHOW_SERVICE:
        (void)furnace_hmi_operator_screens_show_service_warning(explorer);
        break;
    case OPERATOR_ACTION_SHOW_DELETE:
    {
        char detail[96];
        (void)snprintf(detail, sizeof(detail),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_PROGRAM_DETAIL_FORMAT),
                       program_name_text(explorer, explorer->selected_program));
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CONFIRM_DELETE),
                          detail, OPERATOR_ACTION_DELETE_REQUESTED,
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT), OPERATOR_TONE_DANGER);
        break;
    }
    case OPERATOR_ACTION_SHOW_RENAME:
        (void)keyboard_open_text(
            explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_PROGRAM_NAME),
            explorer->program_editor_active ? explorer->program_editor_name :
                program_name_text(explorer, explorer->selected_program),
            OPERATOR_KEYBOARD_TARGET_PROGRAM_NAME, 0U);
        break;
    case OPERATOR_ACTION_SHOW_STAGE_RENAME:
        if (value >= 0 && value < (int)FURNACE_HMI_OPERATOR_MAX_STAGES) {
            (void)keyboard_open_text(
                explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_STAGE_NAME),
                stage_name_text(explorer, (size_t)value),
                OPERATOR_KEYBOARD_TARGET_STAGE_NAME, (uint8_t)value);
        }
        break;
    case OPERATOR_ACTION_STAGE_EDIT_VALUE:
        if (value == OPERATOR_KEYBOARD_TARGET_DRAFT_TARGET) {
            (void)keyboard_open_number(
                explorer, ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_TARGET),
                explorer->draft_target_c, OPERATOR_KEYBOARD_TARGET_DRAFT_TARGET,
                explorer->selected_stage, OPERATOR_TARGET_MIN_C(explorer), OPERATOR_TARGET_MAX_C(explorer), 1,
                false);
        }
        else if (value == OPERATOR_KEYBOARD_TARGET_DRAFT_RATE) {
            const int32_t rate = explorer->draft_rate_tenths_c_per_minute < 0
                ? -explorer->draft_rate_tenths_c_per_minute
                : explorer->draft_rate_tenths_c_per_minute;
            (void)keyboard_open_number(
                explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RATE), rate,
                OPERATOR_KEYBOARD_TARGET_DRAFT_RATE, explorer->selected_stage,
                OPERATOR_RATE_MIN(explorer), OPERATOR_RATE_MAX(explorer), 1, true);
        }
        else if (value == OPERATOR_KEYBOARD_TARGET_DRAFT_DURATION) {
            (void)keyboard_open_number(
                explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DURATION),
                explorer->draft_duration_minutes > 0 ? explorer->draft_duration_minutes : 1,
                OPERATOR_KEYBOARD_TARGET_DRAFT_DURATION,
                explorer->selected_stage, 1, FURNACE_HMI_OPERATOR_PROGRAM_MAX_STAGE_MINUTES, 1, false);
        }
        break;
    case OPERATOR_ACTION_SHOW_SAVE:
        /* Web saveProgramEditor: Save program saves at once; not without the controller's limits. */
        if (explorer->program_editor_active && !editing_offered(explorer)) {
            show_limits_unknown(explorer);
        }
        else if (explorer->program_editor_active) {
            commit_program_editor(explorer);
        }
        break;
    case OPERATOR_ACTION_LEAVE_PROGRAM_EDITOR:
        if (explorer->program_editor_dirty) {
            (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES),
                              ui_string(FURNACE_HMI_UI_STRING_UI_LAB_UNSAVED_PROGRAM_DETAIL),
                              OPERATOR_ACTION_CONFIRM_DISCARD,
                              ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES), OPERATOR_TONE_DANGER);
        }
        else if (explorer->program_editor_active) {
            const furnace_hmi_operator_page_t return_page = explorer->program_editor_return_page;
            clear_staged_session(explorer);
            explorer->page = return_page;
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_SHOW_DELETE_STAGE: {
        char title[48];
        (void)snprintf(title, sizeof(title),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_STAGE_TITLE_FORMAT),
                       (unsigned int)explorer->selected_stage + 1U);
        (void)open_dialog(explorer, title, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_STAGE_DETAIL),
                          OPERATOR_ACTION_DELETE_STAGE, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_STAGE),
                          OPERATOR_TONE_DANGER);
        break;
    }
    case OPERATOR_ACTION_DELETE_STAGE:
        clear_modal(explorer);
        stage_session_delete(explorer);
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_ADD_STAGE_AFTER:
        stage_session_add_after(explorer);
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_EDIT_STAGE_POSITION:
        (void)keyboard_open_number(
            explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MOVE_STAGE_TITLE),
            (int32_t)explorer->selected_stage + 1, OPERATOR_KEYBOARD_TARGET_STAGE_POSITION,
            explorer->selected_stage, 1, (int32_t)explorer->staged_stage_count, 1, false);
        break;
    case OPERATOR_ACTION_SHOW_DISCARD:
        if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR) {
            (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_STAGE_TITLE),
                              ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_STAGE_DETAIL),
                              OPERATOR_ACTION_CONFIRM_DISCARD,
                              ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES), OPERATOR_TONE_DANGER);
            break;
        }
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES),
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_DETAIL),
                          OPERATOR_ACTION_CONFIRM_DISCARD,
                          ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES), OPERATOR_TONE_DANGER);
        break;
    case OPERATOR_ACTION_SHOW_RUN_DETAILS: {
        char detail[256];
        snprintf(detail, sizeof(detail), "%s\n%s", explorer->state->program_name, explorer->state->stage_name);
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_DETAILS),
                          detail,
                          OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        break;
    }
    case OPERATOR_ACTION_ADD_STAGE:
        if (explorer->program_editor_active) {
            if (explorer->staged_stage_count < OPERATOR_STAGES_MAX(explorer)) {
                explorer->program_editor_dirty = true;
                explorer->selected_stage = explorer->staged_stage_count;
                explorer->staged_stage_count++;
                {
                    const size_t added = explorer->selected_stage;
                    const int32_t previous = added > 0U ? explorer->staged_targets[added - 1U]
                                                        : OPERATOR_TARGET_MIN_C(explorer) - 1;
                    int32_t target = previous + 1 > 120 ? previous + 1 : 120;
                    target = target > OPERATOR_TARGET_MAX_C(explorer) ? OPERATOR_TARGET_MAX_C(explorer) : target;
                    target = target < OPERATOR_TARGET_MIN_C(explorer) ? OPERATOR_TARGET_MIN_C(explorer) : target;
                    explorer->draft_target_c = target;
                }
                explorer->draft_rate_tenths_c_per_minute =
                    10 < OPERATOR_RATE_MIN(explorer) ? OPERATOR_RATE_MIN(explorer)
                    : 10 > OPERATOR_RATE_MAX(explorer) ? OPERATOR_RATE_MAX(explorer) : 10;
                explorer->draft_duration_minutes = OPERATOR_MINUTES_UNKNOWN; /* the controller's plan */
                explorer->draft_stage_kind = OPERATOR_DRAFT_STAGE_HEATING;
                explorer->staged_name_valid[explorer->selected_stage] = false;
                store_selected_stage_draft(explorer);
                (void)furnace_hmi_operator_screens_navigate(
                    explorer, FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR);
            }
            break;
        }
        /* Legacy stage-editor entry remains bounded for existing smoke paths. */
        /* fall through */
    case OPERATOR_ACTION_NEW_DRAFT:
        if (action == OPERATOR_ACTION_NEW_DRAFT) {
            if (!editing_offered(explorer)) {
                show_limits_unknown(explorer);
                break;
            }
            begin_program_editor(explorer, true);
            (void)furnace_hmi_operator_screens_navigate(
                explorer, FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR);
            break;
        }
        explorer->selected_stage = 0U;
        explorer->draft_target_c = program_stage(explorer, 0U).target_c;
        explorer->draft_rate_tenths_c_per_minute = program_stage(explorer, 0U).delta_c_per_minute;
        explorer->draft_duration_minutes = program_stage(explorer, 0U).duration_minutes;
        explorer->draft_stage_kind = OPERATOR_DRAFT_STAGE_HEATING;
        (void)furnace_hmi_operator_screens_navigate(explorer,
                                                    FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR);
        break;
    case OPERATOR_ACTION_RETURN_HOME:
        if (navigation_locked(explorer->state)) {
            break; /* the controller holds Running: nothing to leave */
        }
        /*
         * Navigation never ends the controller's final cooling (owner, Phase 21
         * M21-2b; controller RUN-17, API-12): while it cools, Home is shown and
         * nothing is sent. A run is closed only after its cooling.
         */
        if (explorer->state->run_phase == FURNACE_HMI_RUN_PHASE_COOLING) {
            clear_modal(explorer);
            explorer->page = FURNACE_HMI_OPERATOR_PAGE_HOME;
            explorer->trajectory_domain_initialized = false;
            update_nav_selection(explorer);
            (void)rebuild_page(explorer);
            break;
        }
        /* A completed or stopped run is closed by the controller; Home follows its report. */
        if (explorer->simulated_responses &&
            (explorer->state->run_state == FURNACE_HMI_RUN_STATE_COMPLETE || run_was_stopped(explorer))) {
            explorer->run_stopped = false;
            post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_CLOSE_RUN);
            break;
        }
        /* Only a run the controller has ended (fault, or completed without a simulation) is left this way. */
        if (explorer->state->run_state == FURNACE_HMI_RUN_STATE_FAULT ||
            explorer->state->run_state == FURNACE_HMI_RUN_STATE_COMPLETE || run_was_stopped(explorer)) {
            clear_modal(explorer);
            explorer->page = FURNACE_HMI_OPERATOR_PAGE_HOME;
            explorer->trajectory_domain_initialized = false;
            update_nav_selection(explorer);
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_PAUSE_PREVIEW:
    case OPERATOR_ACTION_RESUME_PREVIEW:
        if (!explorer->simulated_responses && explorer->command_awaiting) {
            break;
        }
        post_request(explorer, action == OPERATOR_ACTION_PAUSE_PREVIEW ? FURNACE_HMI_OPERATOR_REQUEST_PAUSE
                                                                       : FURNACE_HMI_OPERATOR_REQUEST_RESUME);
        break;
    case OPERATOR_ACTION_STOP_PREVIEW:
        /* A program run is cut where it stands and cools on Running (web stopProgramRun). */
        clear_modal(explorer);
        if (!explorer->simulated_responses) {
            /* The controller reports the stop (run_stopped); nothing is assumed. */
            if (!explorer->stop_awaiting) {
                post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_STOP);
            }
            break;
        }
        if (explorer->state->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM && !run_was_stopped(explorer) &&
            (explorer->state->run_state == FURNACE_HMI_RUN_STATE_RUNNING ||
             explorer->state->run_state == FURNACE_HMI_RUN_STATE_PAUSED)) {
            explorer->run_stopped = true;
            explorer->stopped_program_id = explorer->state->program_id;
            log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_PROGRAM_STOPPED, explorer->state->program_name);
        }
        post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_STOP);
        break;
    case OPERATOR_ACTION_SHOW_FAULTS:
        explorer->modal_note[0] = '\0';
        (void)open_faults(explorer);
        break;
    case OPERATOR_ACTION_FAULT_ACKNOWLEDGE:
    case OPERATOR_ACTION_FAULT_RECOVER:
        /* Requests only: the entry changes when the controller reports it (ADR-0018). */
    {
        if (!fault_command_available(explorer)) { break; }
        /* The entry the operator saw, by its ID: gone or changed, nothing is sent (review L1). */
        const furnace_hmi_fault_entry_t *entry = NULL;
        for (uint8_t index = 0U; index < explorer->state->fault_count; ++index) {
            const furnace_hmi_fault_entry_t *f = &explorer->state->faults[index];
            if ((int)f->fault_id == (value & 0xFF) && (int)f->source == ((value >> 8) & 0xFF)) {
                entry = f;
            }
        }
        if (entry == NULL || !fault_offers(entry, action)) {
            (void)snprintf(explorer->modal_note, sizeof(explorer->modal_note), "%s",
                           ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_0));
            (void)open_faults(explorer);
            break;
        }
        if (!explorer->command_awaiting) {
            explorer->fault_target_id = entry->fault_id;
            explorer->fault_target_source = entry->source;
            explorer->modal_note[0] = '\0';
            post_request(explorer, action == OPERATOR_ACTION_FAULT_ACKNOWLEDGE ? FURNACE_HMI_OPERATOR_REQUEST_FAULT_ACKNOWLEDGE
                                                                              : FURNACE_HMI_OPERATOR_REQUEST_FAULT_RECOVERY);
            (void)open_faults(explorer);
        }
        break;
    }
    case OPERATOR_ACTION_DECISION_CONTINUE:
        if (explorer->state->awaiting_decision && !explorer->command_awaiting) {
            explorer->modal_note[0] = '\0';
            post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_CONTINUE);
            (void)open_decision(explorer);
        }
        break;
    case OPERATOR_ACTION_DECISION_STOP:
        if (!explorer->stop_awaiting) {
            explorer->modal_note[0] = '\0';
            post_request(explorer, FURNACE_HMI_OPERATOR_REQUEST_STOP);
            if (explorer->state->awaiting_decision) {
                (void)open_decision(explorer);
            }
        }
        break;
    case OPERATOR_ACTION_START_AGAIN:
        /* The same program from the start (web startProgramAgain). */
        if (!explorer->simulated_responses) {
            /* The controller's program of the run shown, if it is still in the library. */
            const size_t slot = library_slot_of(explorer->programs, explorer->state->program_id);
            if (slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS) {
                request_program_start(explorer, slot);
            } else {
                (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_REJECTED_TITLE),
                                  ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_2),
                                  OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
            }
            break;
        }
        if (run_was_stopped(explorer) && program_listed(explorer, explorer->running_program)) {
            /* The furnace is still hot: the simulated controller may propose a later stage. */
            request_program_start(explorer, explorer->running_program);
        }
        break;
    case OPERATOR_ACTION_DECREMENT_TARGET:
        if (explorer->draft_target_c > OPERATOR_TARGET_MIN_C(explorer)) { explorer->draft_target_c -= 1; }
        drop_fill(explorer); /* WI-A06: the operator's own value now (review D1) */
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_INCREMENT_TARGET:
        if (explorer->draft_target_c < OPERATOR_TARGET_MAX_C(explorer)) { explorer->draft_target_c += 1; }
        drop_fill(explorer); /* WI-A06: the operator's own value now (review D1) */
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_DECREMENT_RATE:
        if (explorer->draft_rate_tenths_c_per_minute > -OPERATOR_RATE_MAX(explorer) && explorer->draft_rate_tenths_c_per_minute != 1 &&
            !(explorer->draft_rate_tenths_c_per_minute > 0 && explorer->draft_rate_tenths_c_per_minute <= OPERATOR_RATE_MIN(explorer))) { explorer->draft_rate_tenths_c_per_minute -= 1; }
        drop_fill(explorer); /* WI-A06: the operator's own value now (review D1) */
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_INCREMENT_RATE:
        if (explorer->draft_rate_tenths_c_per_minute < OPERATOR_RATE_MAX(explorer) && explorer->draft_rate_tenths_c_per_minute != -1) { explorer->draft_rate_tenths_c_per_minute += 1; }
        drop_fill(explorer); /* WI-A06: the operator's own value now (review D1) */
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_DECREMENT_DURATION:
    case OPERATOR_ACTION_INCREMENT_DURATION: {
        /* A Hold's duration is the operator's; a Heating one, a minute from the planned one, asks
         * the controller for its rate (WI-A06). A Heating stage not yet planned has none to step. */
        const int32_t minutes = explorer->draft_duration_minutes;
        const bool down = action == OPERATOR_ACTION_DECREMENT_DURATION;
        const int32_t stepped = down ? (minutes > 1 ? minutes - 1 : 1) : (minutes < INT32_MAX ? minutes + 1 : minutes);
        if (explorer->draft_stage_kind == OPERATOR_DRAFT_STAGE_HOLD) {
            explorer->draft_duration_minutes = stepped;
        }
        else if (minutes >= 1 && stepped != minutes) {
            request_fill(explorer, stepped);
        }
        (void)rebuild_page(explorer);
        break;
    }
    case OPERATOR_ACTION_SET_DRAFT_HEATING:
        if (explorer->draft_stage_kind != OPERATOR_DRAFT_STAGE_HEATING) {
            explorer->draft_duration_minutes = OPERATOR_MINUTES_UNKNOWN; /* the controller's plan */
        }
        explorer->draft_stage_kind = OPERATOR_DRAFT_STAGE_HEATING;
        if (explorer->draft_rate_tenths_c_per_minute <= 0) {
            explorer->draft_rate_tenths_c_per_minute = 10;
        }
        drop_fill(explorer); /* WI-A06: the operator's own value now (review D1) */
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SET_DRAFT_HOLD:
        explorer->draft_stage_kind = OPERATOR_DRAFT_STAGE_HOLD;
        explorer->draft_target_c = explorer->selected_stage == 0
            ? reference_start_c(explorer, explorer->draft_target_c)
            : program_stage(explorer, explorer->selected_stage - 1U).target_c;
        explorer->draft_rate_tenths_c_per_minute = 0;
        if (explorer->draft_duration_minutes < 1) {
            explorer->draft_duration_minutes = 1; /* a Hold's duration is the operator's */
        }
        drop_fill(explorer); /* WI-A06: the operator's own value now (review D1) */
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_TOGGLE_FAVOURITE:
        if (!toggle_program_favourite(explorer, (uint8_t)value)) {
            (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAVOURITES),
                              ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAVOURITE_LIMIT),
                              OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        }
        else {
            (void)rebuild_page(explorer);
        }
        break;
    case OPERATOR_ACTION_SHOW_GRAPH_VIEW:
        explorer->running_view_mode = 0U;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SHOW_SPLIT_VIEW:
        explorer->running_view_mode = 1U;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_SHOW_VISUAL_VIEW:
        explorer->running_view_mode = 2U;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_CONFIRM_DISCARD:
        if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR && explorer->stage_session_open) {
            close_stage_session(explorer, false);
            break;
        }
        if (explorer->program_editor_active &&
            explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR) {
            clear_modal(explorer);
            load_stage_draft(explorer, explorer->selected_stage);
            explorer->page = FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR;
            (void)rebuild_page(explorer);
            break;
        }
        if (explorer->program_editor_active) {
            const furnace_hmi_operator_page_t return_page =
                explorer->program_editor_return_page;
            clear_staged_session(explorer);
            clear_modal(explorer);
            explorer->page = return_page;
            (void)rebuild_page(explorer);
            break;
        }
        clear_staged_session(explorer);
        clear_modal(explorer);
        explorer->page = FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES;
        (void)rebuild_page(explorer);
        break;
    case OPERATOR_ACTION_CONFIRM_SAVE_ALL: {
        if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR && explorer->stage_session_open) {
            /* Web saveStageEditor: saved directly; Save is disabled while any
             * stage is invalid. */
            char error[112];
            stage_session_sync(explorer);
            if (!stage_session_error(explorer, error, sizeof(error))) {
                close_stage_session(explorer, true);
            }
            break;
        }
        const operator_stage_fixture_t before = program_stage(explorer, explorer->selected_stage);
        store_selected_stage_draft(explorer);
        const operator_stage_fixture_t after = program_stage(explorer, explorer->selected_stage);
        if (explorer->program_editor_active &&
            (before.kind != after.kind || before.target_c != after.target_c ||
             before.delta_c_per_minute != after.delta_c_per_minute ||
             before.duration_minutes != after.duration_minutes)) {
            explorer->program_editor_dirty = true;
        }
        if (explorer->program_editor_active &&
            explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR) {
            clear_modal(explorer);
            explorer->page = FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR;
            (void)rebuild_page(explorer);
            break;
        }
        if (explorer->program_editor_active) {
            const furnace_hmi_operator_page_t return_page =
                explorer->program_editor_return_page;
            clear_staged_session(explorer);
            clear_modal(explorer);
            explorer->page = return_page;
            (void)rebuild_page(explorer);
            break;
        }
        explorer->staged_program = UINT8_MAX;
        explorer->staged_session_active = false;
        clear_modal(explorer);
        explorer->page = FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES;
        (void)rebuild_page(explorer);
        break;
    }
    case OPERATOR_ACTION_CLOSE_MODAL:
        clear_modal(explorer);
        break;
    case OPERATOR_ACTION_ACKNOWLEDGE_PREVIEW:
        (void)open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CONTROLLER_OWNED),
                          "",
                          OPERATOR_ACTION_CLOSE_MODAL, NULL, OPERATOR_TONE_PRIMARY);
        break;
    case OPERATOR_ACTION_DELETE_REQUESTED:
        delete_selected_program(explorer);
        break;
    case OPERATOR_ACTION_SAVE_ACKNOWLEDGED:
        /* The same save, with the estimate the controller asked the operator to acknowledge. */
        if (explorer->simulated_responses) {
            /* The labs: the draft is still open; it is saved if it still has that estimate. */
            if (explorer->program_editor_active && explorer->library_request.kind == FURNACE_HMI_OPERATOR_REQUEST_NONE &&
                explorer->library_request.acknowledged_duration_s > 0U) {
                explorer->library_request.kind = FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE;
                commit_program_editor(explorer);
            } else {
                clear_modal(explorer); /* the draft is gone: nothing to save */
            }
            break;
        }
        if (explorer->library_request.kind == FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE &&
            explorer->library_request.acknowledged_duration_s > 0U) {
            send_controller_change(explorer, &explorer->library_request);
        }
        break;
    case OPERATOR_ACTION_PROPOSAL_CONFIRM:
    case OPERATOR_ACTION_PROPOSAL_CANCEL:
    case OPERATOR_ACTION_START_WAITING_CANCEL:
        answer_proposal(explorer, action);
        break;
    }
}

static void deferred_action(void *user_data)
{
    furnace_hmi_operator_screens_t *explorer = user_data;
    if (explorer == NULL || explorer->root == NULL) {
        return;
    }
    explorer->action_pending = false;
    apply_action(explorer, (operator_action_t)explorer->pending_action,
                 explorer->pending_action_value);
    /* An open Faults dialog or decision panel shows at once what the action changed (a Stop pending). */
    if (explorer->faults_open || explorer->decision_open) {
        follow_modals(explorer);
    }
}

static void action_callback(lv_event_t *event)
{
    const furnace_hmi_operator_action_slot_t *slot = lv_event_get_user_data(event);
    furnace_hmi_operator_screens_t *explorer = action_owner(event);
    if (slot == NULL || explorer == NULL) {
        return;
    }
    bool is_modal_action = false;
    if (explorer->modal != NULL) {
        for (size_t index = 0U; index < sizeof(explorer->modal_actions) / sizeof(explorer->modal_actions[0]); ++index) {
            if (slot == &explorer->modal_actions[index]) {
                is_modal_action = true;
                break;
            }
        }
    }
    /* Stop, on Running and on Manual, is never lost behind another tap (review). */
    const bool stop = slot->action == OPERATOR_ACTION_STOP_PREVIEW || slot->action == OPERATOR_ACTION_MANUAL_STOP ||
                      slot->action == OPERATOR_ACTION_DECISION_STOP;
    if (explorer->modal != NULL && lv_event_get_target_obj(event) != NULL &&
        !is_modal_action && !stop) { return; }
    if (explorer->action_pending) {
        if (stop) { explorer->pending_action = slot->action; explorer->pending_action_value = slot->value; }
        return;
    }
    explorer->pending_action = slot->action;
    explorer->pending_action_value = slot->value;
    if (!explorer->action_pending) {
        explorer->action_pending = true;
        lv_async_call(deferred_action, explorer);
    }
}

static void normalize_observation_validity(furnace_hmi_dashboard_state_t *state)
{
    if (state->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT) { return; }
    state->start_proposal.measured_valid = false;
    const furnace_hmi_value_validity_t validity = state->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE
        ? FURNACE_HMI_VALUE_VALIDITY_STALE : FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE;
    furnace_hmi_i32_value_t *values[] = { &state->current_temperature_c, &state->target_temperature_c,
        &state->target_delta_c_per_minute, &state->elapsed_seconds, &state->remaining_seconds,
        &state->heater_demand_percent, &state->estimated_power_kw_x100, &state->fan_rpm,
        &state->service_time_hours, &state->service_due_at_hours, &state->service_forecast_completion_hours };
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) { values[i]->validity = validity; }
    state->door_closed.validity = validity; state->fan_running.validity = validity;
    state->service_run_gate = FURNACE_HMI_SERVICE_RUN_GATE_UNKNOWN;
    for (size_t i = 0; i < state->graph_sample_count; ++i) { state->graph_samples[i].measured_validity = validity; }
}

bool furnace_hmi_operator_screens_create(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    const furnace_hmi_dashboard_state_t *state,
    const furnace_hmi_operator_content_t *content
)
{
    if (explorer == NULL || parent == NULL || explorer->root != NULL || state == NULL ||
        content == NULL || content->library_count > FURNACE_HMI_OPERATOR_MAX_PROGRAMS ||
        content->recent_count > FURNACE_HMI_OPERATOR_MAX_RECENT_PROGRAMS ||
        content->log_count > FURNACE_HMI_OPERATOR_LOG_CAPACITY ||
        !furnace_hmi_dashboard_state_is_well_formed(state)) {
        return false;
    }
    memset(explorer, 0, sizeof(*explorer));
    explorer->keyboard_cyrillic_enabled = OPERATOR_CYRILLIC_KEYBOARD_BUILD;
    explorer->library_known = content->library_known;
    explorer->clock_known = content->clock_known;
    explorer->log_known = content->log_known;
    explorer->device_catalogue_known = content->device_catalogue_known;
    explorer->simulated_responses = content->simulated_responses;
    explorer->program_limits = content->program_limits;
    explorer->planning_reference = content->planning_reference;
    explorer->program_checker = content->program_checker;
    explorer->program_checker_context = content->program_checker_context;
    explorer->fill_stage = FURNACE_HMI_PROGRAM_CHECK_NO_FILL;
    if (content->simulated_responses) {
        simulate_recording(explorer); /* WI-H13 */
        simulate_run_records(explorer);
    }
    if (content->device_catalogue_known) {
        explorer->device_catalogue = content->device_catalogue;
    }
    explorer->observation = *state;
    normalize_observation_validity(&explorer->observation);
    explorer->state = &explorer->observation;
    /* A Program run that ended in a fault opens on Running so the graph shows where it stopped. */
    explorer->page = ((state->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM ||
                       state->mode == FURNACE_HMI_MACHINE_MODE_MANUAL) &&
                      (state->run_state == FURNACE_HMI_RUN_STATE_RUNNING || state->run_state == FURNACE_HMI_RUN_STATE_PAUSED)) ||
        (state->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM && state->run_state == FURNACE_HMI_RUN_STATE_FAULT) ||
        navigation_locked(state)
        ? held_page(explorer) : FURNACE_HMI_OPERATOR_PAGE_HOME;
    if (content->library_known) {
        memcpy(explorer->programs, content->programs, sizeof(explorer->programs));
        explorer->library_count = content->library_count;
    }
    explorer->running_view_mode = 1U;
    explorer->settings_tab = OPERATOR_SETTINGS_TAB_DISPLAY;
    explorer->settings_pending_tab = OPERATOR_SETTINGS_TAB_DISPLAY;
    if (content->clock_known) {
        explorer->clock = content->clock;
    }
    explorer->clock_draft = explorer->clock;
    explorer->settings_connections_enabled = false;
    /* The controller's event log, and this display starting. */
    if (content->log_known) {
        memcpy(explorer->log_events, content->log_events, sizeof(explorer->log_events));
        explorer->log_count = content->log_count;
        log_add_named(explorer, FURNACE_HMI_OPERATOR_LOG_DISPLAY_STARTED, "");
    }
    explorer->settings_restart_assessment = 0U;
    explorer->settings_restart_result = 0U;
    explorer->settings_saved_numeric[OPERATOR_SETTINGS_NUMBER_BRIGHTNESS] = 80;
    explorer->settings_saved_numeric[OPERATOR_SETTINGS_NUMBER_DIM] = 0;
    memcpy(explorer->settings_candidate_numeric, explorer->settings_saved_numeric,
           sizeof(explorer->settings_candidate_numeric));
    explorer->settings_saved_running_view = 1U;
    explorer->settings_candidate_running_view = 1U;
    explorer->settings_saved_24_hour = true;
    explorer->settings_candidate_24_hour = true;
    /* Theme and language are global: start from what is shown now. */
    explorer->settings_saved_theme = (uint8_t)operator_theme_selected();
    explorer->settings_candidate_theme = explorer->settings_saved_theme;
    explorer->settings_saved_language = (uint8_t)furnace_hmi_ui_language();
    explorer->settings_candidate_language = explorer->settings_saved_language;
    explorer->device_tab = 0U;
    explorer->device_filter = 0U;
    explorer->device_page = 0U;
    explorer->device_selected_component = 0U;
    explorer->device_selected_task = 0U;
    explorer->device_component_selected = false;
   explorer->selected_program = 0U;
   explorer->selected_stage = 2U;
    explorer->manual_target_c = 120;
    explorer->manual_rate_tenths_c_per_minute = 20;
    manual_within_limits(explorer);
    explorer->manual_running = false;
    explorer->manual_paused = false;
    explorer->manual_light_on = false;
    follow_manual_session(explorer);
    {
        const operator_stage_fixture_t initial = program_stage(explorer, 2U);
        explorer->draft_target_c = initial.target_c;
        explorer->draft_rate_tenths_c_per_minute = initial.delta_c_per_minute;
        explorer->draft_duration_minutes = initial.duration_minutes;
        explorer->draft_stage_kind = (uint8_t)fixture_stage_kind(&initial);
    }
    /* The programs run most recently, newest first (web demoRecent). */
    if (content->library_known) {
        memcpy(explorer->quick_launch_recent, content->recent, sizeof(explorer->quick_launch_recent));
        explorer->recent_count = content->recent_count;
    }

    explorer->root = lv_obj_create(parent);
    if (explorer->root == NULL) {
        return false;
    }
    lv_obj_add_flag(explorer->root, LV_OBJ_FLAG_FLOATING);
    /* The smoke path changes the display resolution before creating a route.
     * Use the current display dimensions when the screen object has not yet
     * resolved its percentage geometry after that change. */
    const int32_t parent_width = lv_obj_get_width(parent);
    const int32_t parent_height = lv_obj_get_height(parent);
    lv_obj_set_size(
        explorer->root,
        parent_width > 0 ? parent_width : lv_display_get_horizontal_resolution(NULL),
        parent_height > 0 ? parent_height : lv_display_get_vertical_resolution(NULL)
    );
    lv_obj_set_style_bg_color(explorer->root, OPERATOR_BACKGROUND, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(explorer->root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(explorer->root, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(explorer->root, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(explorer->root, OPERATOR_PANEL_PADDING, LV_PART_MAIN);
    lv_obj_set_style_pad_row(explorer->root, OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_pad_top(explorer->root, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(explorer->root, LV_FLEX_FLOW_COLUMN);
    remove_scroll(explorer->root);
    explorer->state_strip = lv_obj_create(explorer->root);
    if (explorer->state_strip == NULL) {
        furnace_hmi_operator_screens_destroy(explorer);
        return false;
    }
    lv_obj_set_width(explorer->state_strip, parent_width);
    lv_obj_set_height(explorer->state_strip, FURNACE_HMI_OPERATOR_LIGHT_TARGET_HEIGHT);
    lv_obj_set_style_min_height(explorer->state_strip, FURNACE_HMI_OPERATOR_LIGHT_TARGET_HEIGHT,
                                LV_PART_MAIN);
    lv_obj_set_style_margin_left(explorer->state_strip, -OPERATOR_PANEL_PADDING, LV_PART_MAIN);
    lv_obj_set_style_margin_right(explorer->state_strip, -OPERATOR_PANEL_PADDING, LV_PART_MAIN);
    /* Cancel the root row gap: the strip itself is the top border. */
    lv_obj_set_style_margin_bottom(explorer->state_strip, -OPERATOR_SPACE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(explorer->state_strip, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(explorer->state_strip, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(explorer->state_strip, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(explorer->state_strip, 0, LV_PART_MAIN);
    remove_scroll(explorer->state_strip);
    lv_obj_add_flag(explorer->state_strip, LV_OBJ_FLAG_CLICKABLE);
    explorer->state_strip_line = lv_obj_create(explorer->state_strip);
    if (explorer->state_strip_line == NULL) {
        furnace_hmi_operator_screens_destroy(explorer);
        return false;
    }
    lv_obj_set_size(explorer->state_strip_line, parent_width, 3);
    lv_obj_set_pos(explorer->state_strip_line, 0, 0);
    lv_obj_set_style_border_width(explorer->state_strip_line, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(explorer->state_strip_line, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(explorer->state_strip_line, 0, LV_PART_MAIN);
    remove_scroll(explorer->state_strip_line);
    /* Invisible centred bar whose soft shadow is the light-on glow. */
    explorer->state_strip_glow = lv_obj_create(explorer->state_strip);
    if (explorer->state_strip_glow == NULL) {
        furnace_hmi_operator_screens_destroy(explorer);
        return false;
    }
    lv_obj_set_size(explorer->state_strip_glow, parent_width / 2, 1);
    lv_obj_set_pos(explorer->state_strip_glow, parent_width / 4, 0);
    lv_obj_set_style_radius(explorer->state_strip_glow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(explorer->state_strip_glow, 0, LV_PART_MAIN);
    lv_obj_remove_flag(explorer->state_strip_glow, LV_OBJ_FLAG_CLICKABLE);
    remove_scroll(explorer->state_strip_glow);
    explorer->header_actions[0].explorer = explorer;
    explorer->header_actions[0].action = OPERATOR_ACTION_TOGGLE_LIGHT;
    explorer->header_actions[0].value = 0;
    lv_obj_add_event_cb(explorer->state_strip, action_callback, LV_EVENT_CLICKED,
                        &explorer->header_actions[0]);

    explorer->sensor_status = create_label(explorer->root, "", &furnace_hmi_font_semibold_15,
                                           OPERATOR_THEME_AMBER_TEXT);
    if (!explorer->sensor_status) {
        furnace_hmi_operator_screens_destroy(explorer);
        return false;
    }
    lv_obj_set_width(explorer->sensor_status, lv_pct(100));
    lv_obj_set_style_text_align(explorer->sensor_status, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

    /* Bottom navigation: four separate tiles on the page, 8 px apart. */
    explorer->nav = create_transparent_container(explorer->root);
    if (explorer->nav == NULL) {
        furnace_hmi_operator_screens_destroy(explorer);
        return false;
    }
    lv_obj_set_width(explorer->nav, lv_pct(100));
    lv_obj_set_height(explorer->nav, OPERATOR_BUTTON_MIN_HEIGHT);
    lv_obj_set_flex_flow(explorer->nav, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(explorer->nav, OPERATOR_SPACE, LV_PART_MAIN);
    const operator_action_t nav_actions[] = {
        OPERATOR_ACTION_HOME, OPERATOR_ACTION_PROGRAMS, OPERATOR_ACTION_DEVICE, OPERATOR_ACTION_SETTINGS,
    };
    const furnace_hmi_icon_t nav_icons[] = {
        FURNACE_HMI_ICON_HOME, FURNACE_HMI_ICON_PROGRAM, FURNACE_HMI_ICON_FURNACE, FURNACE_HMI_ICON_SLIDERS,
    };
    for (size_t index = 0; index < sizeof(nav_texts) / sizeof(nav_texts[0]); ++index) {
        lv_obj_t *button = create_action_button(
            explorer->nav, ui_string(nav_texts[index]), OPERATOR_TONE_QUIET, &explorer->nav_actions[index], explorer,
            nav_actions[index], 0
        );
        if (button == NULL) {
            furnace_hmi_operator_screens_destroy(explorer);
            return false;
        }
        lv_obj_set_flex_grow(button, 1);
        lv_obj_set_height(button, OPERATOR_BUTTON_MIN_HEIGHT);
        (void)add_button_icon(button, nav_icons[index], OPERATOR_ICON_START, OPERATOR_ICON_SIZE);
        lv_obj_set_style_pad_column(button, 10, LV_PART_MAIN);
    }
    update_nav_selection(explorer);
    if (!update_header(explorer) || !rebuild_page(explorer)) {
        furnace_hmi_operator_screens_destroy(explorer);
        return false;
    }
    lv_obj_update_layout(explorer->root);
    /* An active fault in the first snapshot is presented once, like a new report. */
    if (state_has_fault_alert(explorer->state) && !explorer->state->awaiting_decision &&
        !open_alert(explorer, OPERATOR_ALERT_FAULT)) {
        furnace_hmi_operator_screens_destroy(explorer);
        return false;
    }
    /* A decision already awaited at creation is shown at once (M21-5c). */
    follow_modals(explorer);
    return true;
}

bool furnace_hmi_operator_screens_refresh_presentation(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || explorer->root == NULL || explorer->nav == NULL) {
        return false;
    }
    /* Built once at creation: the root, the light strip and the navigation. */
    lv_obj_set_style_bg_color(explorer->root, OPERATOR_BACKGROUND, LV_PART_MAIN);
    for (uint32_t index = 0U; index < sizeof(nav_texts) / sizeof(nav_texts[0]); ++index) {
        lv_obj_t *button = lv_obj_get_child(explorer->nav, (int32_t)index);
        const uint32_t count = button == NULL ? 0U : lv_obj_get_child_count(button);
        for (uint32_t child = 0U; child < count; ++child) {
            lv_obj_t *label = lv_obj_get_child(button, (int32_t)child);
            if (lv_obj_check_type(label, &lv_label_class)) {
                lv_label_set_text(label, ui_string(nav_texts[index]));
            }
        }
    }
    update_nav_selection(explorer);
    return update_header(explorer) && rebuild_page(explorer);
}

static void update_value_label(lv_obj_t *label, const furnace_hmi_i32_value_t *value, furnace_hmi_ui_string_id_t format)
{
    if (label == NULL) { return; }
    char text[48]; format_observation_value(text, sizeof(text), value, format); lv_label_set_text(label, text);
}

static bool update_observation(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_dashboard_state_t *state);

/* Which alert, if any, a new observation raises: a newly reported fault, the
 * link lost, or the link restored while the link-lost alert is still open. */
static uint8_t alert_for_transition(const furnace_hmi_operator_screens_t *explorer,
                                    const furnace_hmi_dashboard_state_t *next)
{
    const furnace_hmi_dashboard_state_t *previous = &explorer->observation;
    if (state_has_fault_alert(next) &&
        (!state_has_fault_alert(previous) || previous->fault_kind != next->fault_kind ||
         previous->fault_id != next->fault_id)) {
        return OPERATOR_ALERT_FAULT;
    }
    if (previous->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT &&
        next->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE) {
        return OPERATOR_ALERT_LINK_LOST;
    }
    if (previous->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE &&
        next->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT &&
        explorer->modal != NULL && explorer->alert_open == OPERATOR_ALERT_LINK_LOST) {
        return OPERATOR_ALERT_LINK_RESTORED;
    }
    return OPERATOR_ALERT_NONE;
}

bool furnace_hmi_operator_screens_update(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_dashboard_state_t *state)
{
    if (explorer == NULL || explorer->root == NULL || state == NULL || !furnace_hmi_dashboard_state_is_well_formed(state)) { return false; }
    const uint8_t alert = alert_for_transition(explorer, state);
    if (!update_observation(explorer, state)) { return false; }
    follow_modals(explorer);
    /* Keep the disabled proposal and its warning visible on loss of telemetry. */
    if (alert == OPERATOR_ALERT_LINK_LOST && explorer->proposal_open) { return true; }
    if (alert != OPERATOR_ALERT_NONE) {
        if (explorer->decision_open) {
            /* A fault waits for the panel; the panel itself shows a lost link (no countdown, no commands). */
            if (alert == OPERATOR_ALERT_FAULT) {
                explorer->pending_alert = alert;
            }
        }
        else if (!open_alert(explorer, alert)) {
            return false;
        }
    }
    return true;
}

/*
 * Modal lifetime is independent of telemetry/page subtree refreshes: the open
 * modal, and what it is (alert, Faults dialog, decision panel), survive the
 * page's rebuild.
 */
static bool rebuild_page_keeping_modal(furnace_hmi_operator_screens_t *explorer)
{
    /* An open keypad keeps working: its objects live in the modal, which is kept (review). */
    lv_obj_t *keyboard_input = explorer->keyboard_input;
    lv_obj_t *keyboard_hint = explorer->keyboard_hint;
    lv_obj_t *keyboard_apply = explorer->keyboard_apply;
    lv_obj_t *keyboard_layout = explorer->keyboard_layout;
    const size_t keyboard_button_count = explorer->keyboard_button_count;
    const uint8_t keyboard_mode = explorer->keyboard_mode;
    lv_obj_t *modal = explorer->modal;
    const size_t modal_count = explorer->modal_action_count;
    const uint8_t alert_open = explorer->alert_open;
    const bool faults_open = explorer->faults_open;
    const bool decision_open = explorer->decision_open;
    const bool proposal_open = explorer->proposal_open;
    const bool start_waiting_open = explorer->start_waiting_open;
    lv_obj_t *decision_time_label = explorer->decision_time_label;
    lv_obj_t *decision_continue = explorer->decision_continue_button;
    lv_obj_t *decision_stop = explorer->decision_stop_button;
    explorer->modal = NULL;
    const bool rebuilt = rebuild_page(explorer);
    explorer->modal = modal;
    explorer->modal_action_count = modal_count;
    explorer->alert_open = alert_open;
    explorer->faults_open = faults_open;
    explorer->decision_open = decision_open;
    explorer->proposal_open = proposal_open;
    explorer->start_waiting_open = start_waiting_open;
    explorer->decision_time_label = decision_time_label;
    explorer->decision_continue_button = decision_continue;
    explorer->decision_stop_button = decision_stop;
    explorer->keyboard_input = keyboard_input;
    explorer->keyboard_hint = keyboard_hint;
    explorer->keyboard_apply = keyboard_apply;
    explorer->keyboard_layout = keyboard_layout;
    explorer->keyboard_button_count = keyboard_button_count;
    explorer->keyboard_mode = keyboard_mode;
    if (modal != NULL) { lv_obj_move_to_index(modal, -1); }
    return rebuilt;
}

static bool update_observation(furnace_hmi_operator_screens_t *explorer, const furnace_hmi_dashboard_state_t *state)
{
    const bool new_run = state->controller_session_epoch != explorer->observation.controller_session_epoch ||
        state->program_id != explorer->observation.program_id || state->program_revision != explorer->observation.program_revision ||
        state->elapsed_seconds.value < explorer->observation.elapsed_seconds.value;
    const bool structure_changed = state->availability != explorer->observation.availability ||
        state->mode != explorer->observation.mode || state->run_state != explorer->observation.run_state ||
        state->stage_index != explorer->observation.stage_index || new_run ||
        state->stage_kind != explorer->observation.stage_kind || state->run_phase != explorer->observation.run_phase ||
        program_timing_live(state) != program_timing_live(&explorer->observation) ||
        state->timing.limit_stop != explorer->observation.timing.limit_stop ||
        state->awaiting_decision != explorer->observation.awaiting_decision ||
        hold_title(state) != hold_title(&explorer->observation) ||
        state->fault_total != explorer->observation.fault_total || state->faults_known != explorer->observation.faults_known;
    /* WI-H13-c2 review F2: Health's Sensors follows the status, not only each health report. */
    const bool health_inputs_changed = explorer->page == FURNACE_HMI_OPERATOR_PAGE_DEVICE &&
        explorer->device_tab == OPERATOR_DEVICE_TAB_HEALTH &&
        (state->current_temperature_c.value != explorer->observation.current_temperature_c.value ||
         state->current_temperature_c.validity != explorer->observation.current_temperature_c.validity ||
         state->faults_outdated != explorer->observation.faults_outdated ||
         state->fault_count != explorer->observation.fault_count ||
         memcmp(state->faults, explorer->observation.faults, sizeof(state->faults)) != 0);
    /* A cooling Manual session counts its cooling time on each observation (one per second). */
    if (explorer->manual_cooling) {
        ++explorer->manual_cooling_seconds;
    }
    log_observation(explorer, &explorer->observation, state);
    explorer->observation = *state; normalize_observation_validity(&explorer->observation);
    explorer->state = &explorer->observation; state = explorer->state;
    /* Outcomes first: a failed retarget returns to the controller's values. */
    follow_commands(explorer);
    follow_manual_session(explorer);
    if (new_run) { explorer->trajectory_domain_initialized = false; explorer->running_cooling_full = false; }
    if (!update_header(explorer)) { return false; }
    /* Manual is a locally composed host presentation. A new observation can
     * refresh its live labels and forecast but must not destroy/recreate its
     * trajectory while the operator starts, pauses, resumes or stops. */
    /* The controller's lifecycle holds Running on every observation (interface: Lifecycle). */
    const bool locked = navigation_locked(state);
    if ((structure_changed && explorer->page != FURNACE_HMI_OPERATOR_PAGE_MANUAL) ||
        (locked && explorer->page != held_page(explorer))) {
        if (locked) {
            if (explorer->page != held_page(explorer)) {
                clear_modal(explorer);
            }
            explorer->page = held_page(explorer);
        } else if (state->mode == FURNACE_HMI_MACHINE_MODE_PROGRAM && (state->run_state == FURNACE_HMI_RUN_STATE_RUNNING || state->run_state == FURNACE_HMI_RUN_STATE_PAUSED)) {
            explorer->page = FURNACE_HMI_OPERATOR_PAGE_RUNNING;
        } else if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_RUNNING && state->mode == FURNACE_HMI_MACHINE_MODE_IDLE) {
            explorer->page = FURNACE_HMI_OPERATOR_PAGE_HOME;
        }
        /* Modal lifetime is independent of telemetry/page subtree refreshes. */
        if (!rebuild_page_keeping_modal(explorer)) { return false; }
    } else if (health_inputs_changed && !rebuild_page_keeping_modal(explorer)) {
        return false;
    }
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_RUNNING) {
        int64_t window_end = 0;
        bool overflows = false;
        const bool want_toggle = explorer->running_view_mode != 2U &&
            running_cooling_window(explorer, &window_end, &overflows) && overflows;
        if (explorer->cooling_toggle != NULL) {
            show_cooling_toggle(explorer, want_toggle);
        }
        else if (want_toggle) {
            if (!rebuild_page_keeping_modal(explorer)) { return false; }
        }
    }
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_MANUAL) {
        return update_manual_run_state(explorer);
    }
    update_value_label(explorer->home_temperature, &state->current_temperature_c, FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
    update_value_label(explorer->home_target, &state->target_temperature_c, FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_NUMBER);
    update_value_label(explorer->live_fan, &state->fan_rpm, FURNACE_HMI_UI_STRING_DASHBOARD_FAN_FORMAT);
    if (explorer->live_door) { lv_label_set_text(explorer->live_door, door_text(state)); }
    char text[80], value[40];
    if (explorer->device_values[0] != NULL) {
        const furnace_hmi_i32_value_t *values[] = { &state->current_temperature_c, &state->heater_demand_percent, &state->fan_rpm };
        const furnace_hmi_ui_string_id_t formats[] = { FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_C, FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_PERCENT, FURNACE_HMI_UI_STRING_DASHBOARD_FAN_FORMAT };
        const furnace_hmi_ui_string_id_t labels[] = { FURNACE_HMI_UI_STRING_UI_LAB_CURRENT_TEMPERATURE, FURNACE_HMI_UI_STRING_UI_LAB_HEATER_DEMAND, FURNACE_HMI_UI_STRING_UI_LAB_FAN_STATUS, FURNACE_HMI_UI_STRING_UI_LAB_DOOR_STATUS };
        for (size_t i = 0; i < 4; ++i) {
            if (i < 3) { format_observation_value(value, sizeof(value), values[i], formats[i]); }
            else { snprintf(value, sizeof(value), "%s", door_text(state)); }
            snprintf(text, sizeof(text), ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FIELD_TEXT_FORMAT), ui_string(labels[i]), value);
            lv_label_set_text(explorer->device_values[i], text);
        }
    }
    if (explorer->home_remaining) { format_remaining(text, sizeof(text), &state->remaining_seconds); lv_label_set_text(explorer->home_remaining, text); }
    update_running_readings(explorer);
    update_run_notices(explorer);
    lv_obj_update_layout(explorer->root);
    return explorer->trajectory == NULL || update_trajectory(explorer);
}

bool furnace_hmi_operator_screens_navigate(
    furnace_hmi_operator_screens_t *explorer,
    furnace_hmi_operator_page_t page
)
{
    if (explorer == NULL || explorer->root == NULL || page >= FURNACE_HMI_OPERATOR_PAGE_COUNT) {
        return false;
    }
    if (navigation_locked(explorer->state) && page != held_page(explorer)) {
        return false;
    }
    if ((explorer->modal != NULL && page != explorer->page) ||
        (explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR && page != explorer->page) ||
        (explorer->page == FURNACE_HMI_OPERATOR_PAGE_MANUAL && (explorer->manual_running || explorer->manual_cooling) &&
         page != explorer->page) ||
        (explorer->page == FURNACE_HMI_OPERATOR_PAGE_RUNNING &&
        page != FURNACE_HMI_OPERATOR_PAGE_RUNNING)) {
        return false;
    }
    if (explorer->page != page) {
        explorer->trajectory_domain_initialized = false;
        if (page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR) {
            begin_stage_session(explorer, explorer->page);
        }
        if (page == FURNACE_HMI_OPERATOR_PAGE_MANUAL) {
            prepare_start(explorer);
        }
    }
    explorer->page = page;
    if (!rebuild_page(explorer)) { return false; }
    lv_obj_update_layout(explorer->root);
    return explorer->trajectory == NULL || update_trajectory(explorer);
}

bool furnace_hmi_operator_screens_show_service_warning(
    furnace_hmi_operator_screens_t *explorer
)
{
    if (explorer == NULL || explorer->root == NULL) {
        return false;
    }
    char detail[512];
    if (state_is_current(explorer->state)) {
        char current[32];
        char due[32];
        char forecast[32];
        format_observation_value(current, sizeof(current), &explorer->state->service_time_hours,
                                 FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_HOURS);
        format_observation_value(due, sizeof(due), &explorer->state->service_due_at_hours,
                                 FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_HOURS);
        format_observation_value(forecast, sizeof(forecast),
                                 &explorer->state->service_forecast_completion_hours,
                                 FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_HOURS);
        (void)snprintf(detail, sizeof(detail),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SERVICE_DIALOG_FORMAT),
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SERVICE_DIALOG_DETAIL),
                       ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_SERVICE), current,
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SERVICE_DUE), due,
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FORECAST_COMPLETION), forecast,
                       ui_string(explorer->state->service_run_gate == FURNACE_HMI_SERVICE_RUN_GATE_ACKNOWLEDGEMENT_REQUIRED
                           ? FURNACE_HMI_UI_STRING_UI_LAB_ACKNOWLEDGEMENT_REQUIRED : FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
    }
    else {
        (void)snprintf(detail, sizeof(detail), "%s",
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NO_CURRENT_SNAPSHOT));
    }
    return open_dialog(explorer, ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SERVICE_WARNING), detail,
                       state_is_current(explorer->state) && explorer->state->service_run_gate == FURNACE_HMI_SERVICE_RUN_GATE_ACKNOWLEDGEMENT_REQUIRED ? OPERATOR_ACTION_ACKNOWLEDGE_PREVIEW : OPERATOR_ACTION_CLOSE_MODAL,
                       ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ACKNOWLEDGE_PREVIEW), OPERATOR_TONE_PRIMARY);
}

bool furnace_hmi_operator_screens_take_request(
    furnace_hmi_operator_screens_t *explorer,
    furnace_hmi_operator_request_t *request
)
{
    if (explorer == NULL || request == NULL) {
        return false;
    }
    if (explorer->request.kind != FURNACE_HMI_OPERATOR_REQUEST_NONE) {
        *request = explorer->request;
        memset(&explorer->request, 0, sizeof(explorer->request));
        return true;
    }
    if (explorer->stop_requested) {
        explorer->stop_requested = false;
        memset(request, 0, sizeof(*request));
        request->kind = FURNACE_HMI_OPERATOR_REQUEST_STOP;
        request->run_id = explorer->stop_run_id;
        return true;
    }
    return false;
}

void furnace_hmi_operator_screens_request_submitted(
    furnace_hmi_operator_screens_t *explorer,
    furnace_hmi_operator_request_kind_t kind,
    uint32_t submission
)
{
    if (explorer == NULL || !answered_by_controller(explorer, kind)) {
        return;
    }
    const bool stop = kind == FURNACE_HMI_OPERATOR_REQUEST_STOP;
    if (submission != 0U) {
        if (stop) { explorer->stop_submission = submission; }
        else { explorer->command_submission = submission; }
        return;
    }
    /* Not handed over: nothing was sent. */
    const furnace_hmi_command_feedback_t busy = {
        .submission = 0U, .state = FURNACE_HMI_FEEDBACK_NOT_SENT, .reason = FURNACE_HMI_NOT_SENT_BUSY };
    if (stop) {
        explorer->stop_awaiting = false;
        show_command_problem(explorer, true, kind, &busy);
    } else {
        ordinary_command_done(explorer, &busy);
    }
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_MANUAL) {
        (void)update_manual_run_state(explorer);
    }
}

/* The slot of the controller program `id` in `programs`, or FURNACE_HMI_OPERATOR_MAX_PROGRAMS. */
static size_t library_slot_of(const furnace_hmi_operator_program_t *programs, uint32_t id)
{
    for (size_t slot = 0U; id != 0U && slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS; ++slot) {
        if (programs[slot].present && programs[slot].id == id) {
            return slot;
        }
    }
    return FURNACE_HMI_OPERATOR_MAX_PROGRAMS;
}

/* Slot indices that name programs by their place: kept by controller ID, dropped when gone. */
static uint8_t library_follow(const furnace_hmi_operator_program_t *before,
                              const furnace_hmi_operator_program_t *after, uint8_t *slots,
                              uint8_t count)
{
    uint8_t kept = 0U;

    for (uint8_t index = 0U; index < count; ++index) {
        const uint8_t slot = slots[index];
        const size_t moved = slot < FURNACE_HMI_OPERATOR_MAX_PROGRAMS
                                 ? library_slot_of(after, before[slot].id)
                                 : FURNACE_HMI_OPERATOR_MAX_PROGRAMS;
        if (moved < FURNACE_HMI_OPERATOR_MAX_PROGRAMS && !after[moved].damaged) {
            slots[kept++] = (uint8_t)moved;
        }
    }
    return kept;
}

bool furnace_hmi_operator_screens_set_library(furnace_hmi_operator_screens_t *explorer,
                                              const furnace_hmi_operator_library_t *library)
{
    if (explorer == NULL || explorer->root == NULL || library == NULL ||
        library->count > FURNACE_HMI_OPERATOR_MAX_PROGRAMS ||
        library->state > FURNACE_HMI_OPERATOR_LIBRARY_TOO_LARGE) {
        return false;
    }
    const bool current = library->state == FURNACE_HMI_OPERATOR_LIBRARY_CURRENT;
    const bool editing = explorer->program_editor_active || explorer->stage_session_open;
    /* The selection, favourites and recent programs name slots of the last complete listing;
     * they follow their IDs from it, also across a listing that is not complete (review M5). */
    const furnace_hmi_operator_program_t *before = explorer->library_last;
    const furnace_hmi_operator_program_t *was = &before[explorer->selected_program % FURNACE_HMI_OPERATOR_MAX_PROGRAMS];
    const uint32_t selected_id = was->id;
    const uint32_t selected_revision = was->revision;
    const uint32_t running_id =
        before[explorer->running_program % FURNACE_HMI_OPERATOR_MAX_PROGRAMS].id;

    memset(explorer->programs, 0, sizeof(explorer->programs));
    memset(explorer->program_name_overrides, 0, sizeof(explorer->program_name_overrides));
    for (size_t slot = 0U; current && slot < library->count; ++slot) {
        explorer->programs[slot] = library->programs[slot];
        explorer->programs[slot].present = true;
        /* Named by the controller, never by the string catalogue. */
        explorer->programs[slot].library = false;
        explorer->programs[slot].name[sizeof(explorer->programs[slot].name) - 1U] = '\0';
    }
    explorer->library_count = 0U;
    explorer->library_known = current;
    explorer->library_from_controller = true;
    explorer->library_state = library->state;
    explorer->library_updating = current && library->updating;
    if (current) {
        explorer->favourite_count = library_follow(before, explorer->programs,
                                                   explorer->quick_launch_favourites,
                                                   explorer->favourite_count);
        explorer->recent_count = library_follow(before, explorer->programs,
                                                explorer->quick_launch_recent, explorer->recent_count);
        const size_t running = library_slot_of(explorer->programs, running_id);
        if (running < FURNACE_HMI_OPERATOR_MAX_PROGRAMS) {
            explorer->running_program = (uint8_t)running;
        }
    }

    const size_t selected = library_slot_of(explorer->programs, selected_id);
    const bool gone = selected >= FURNACE_HMI_OPERATOR_MAX_PROGRAMS ||
                      explorer->programs[selected].damaged;
    const bool changed = !gone && explorer->programs[selected].revision != selected_revision;
    if (!gone) {
        /* An open draft keeps its own copy; only its place in the listing follows. */
        if (explorer->staged_program == explorer->selected_program) {
            explorer->staged_program = (uint8_t)selected;
        }
        explorer->selected_program = (uint8_t)selected;
    }
    if (current) {
        memcpy(explorer->library_last, explorer->programs, sizeof(explorer->library_last));
    }
    if (editing) {
        /* The draft stays as it was made; a save names its base revision (the controller
         * refuses it when that is no longer current) or, for a program gone, NOT_FOUND. */
        return true;
    }
    /* A plain dialog about the program (Start, Delete) was for what is no longer listed. The
     * proposal and waiting panels, Faults, the decision and alerts are not about the library. */
    const bool plain_modal = explorer->modal != NULL && !explorer->proposal_open && !explorer->start_waiting_open &&
                             !explorer->faults_open && !explorer->decision_open && explorer->alert_open == 0U;
    switch (explorer->page) {
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL:
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES:
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAM_LOADING:
        if ((gone || changed) && plain_modal) {
            clear_modal(explorer);
        }
        if (gone) {
            /* What was open is no longer in the library. */
            explorer->page = FURNACE_HMI_OPERATOR_PAGE_PROGRAMS;
        }
        return rebuild_page_keeping_modal(explorer);
    case FURNACE_HMI_OPERATOR_PAGE_HOME:
    case FURNACE_HMI_OPERATOR_PAGE_PROGRAMS:
    case FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD:
        return rebuild_page_keeping_modal(explorer);
    default:
        return true;
    }
}

bool furnace_hmi_operator_screens_set_diagnostics(furnace_hmi_operator_screens_t *explorer,
                                                  const furnace_hmi_controller_health_t *health,
                                                  const furnace_hmi_controller_history_t *history)
{
    if (explorer == NULL || explorer->root == NULL || health == NULL || history == NULL) {
        return false;
    }
    explorer->health = health;
    explorer->history = history;
    /* Only what shows them is drawn again; an entry's details stay open. */
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_DEVICE &&
        (explorer->device_tab == OPERATOR_DEVICE_TAB_COMPONENTS || explorer->device_tab == OPERATOR_DEVICE_TAB_HEALTH)) {
        return rebuild_page_keeping_modal(explorer);
    }
    return true;
}

bool furnace_hmi_operator_screens_set_conditions(furnace_hmi_operator_screens_t *explorer,
                                                 const furnace_hmi_controller_conditions_t *conditions)
{
    if (explorer == NULL || explorer->root == NULL || conditions == NULL) {
        return false;
    }
    explorer->conditions = conditions;
    /* Health is drawn again only for a change: the link counters rarely change. */
    if (memcmp(conditions, &explorer->conditions_shown, sizeof(*conditions)) == 0) {
        return true;
    }
    explorer->conditions_shown = *conditions;
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_DEVICE && explorer->device_tab == OPERATOR_DEVICE_TAB_HEALTH) {
        return rebuild_page_keeping_modal(explorer);
    }
    return true;
}

/* Manual's values within the controller's limits (MAN-03). */
static void manual_within_limits(furnace_hmi_operator_screens_t *explorer)
{
    if (!explorer->program_limits.known) {
        return;
    }
    if (explorer->manual_target_c < OPERATOR_TARGET_MIN_C(explorer)) {
        explorer->manual_target_c = OPERATOR_TARGET_MIN_C(explorer);
    }
    if (explorer->manual_target_c > OPERATOR_TARGET_MAX_C(explorer)) {
        explorer->manual_target_c = OPERATOR_TARGET_MAX_C(explorer);
    }
    if (explorer->manual_rate_tenths_c_per_minute < OPERATOR_RATE_MIN(explorer)) {
        explorer->manual_rate_tenths_c_per_minute = OPERATOR_RATE_MIN(explorer);
    }
    if (explorer->manual_rate_tenths_c_per_minute > OPERATOR_RATE_MAX(explorer)) {
        explorer->manual_rate_tenths_c_per_minute = OPERATOR_RATE_MAX(explorer);
    }
}

bool furnace_hmi_operator_program_limits_equal(const furnace_hmi_operator_program_limits_t *a,
                                               const furnace_hmi_operator_program_limits_t *b)
{
    return a->known == b->known && a->max_stages == b->max_stages && a->hold_allowed == b->hold_allowed &&
           a->target_min_c == b->target_min_c && a->target_max_c == b->target_max_c &&
           a->rate_min_tenths == b->rate_min_tenths && a->rate_max_tenths == b->rate_max_tenths &&
           a->curing_max_minutes == b->curing_max_minutes &&
           a->recommended_curing_minutes == b->recommended_curing_minutes &&
           a->name_max_code_points == b->name_max_code_points;
}

bool furnace_hmi_operator_planning_reference_equal(const furnace_hmi_operator_planning_reference_t *a,
                                                   const furnace_hmi_operator_planning_reference_t *b)
{
    return a->known == b->known && a->decicelsius == b->decicelsius &&
           a->min_decicelsius == b->min_decicelsius && a->max_decicelsius == b->max_decicelsius &&
           a->change_permitted == b->change_permitted && a->storable == b->storable;
}

bool furnace_hmi_operator_screens_set_clock(furnace_hmi_operator_screens_t *explorer,
                                            const furnace_hmi_operator_controller_clock_t *clock)
{
    if (explorer == NULL || explorer->root == NULL || clock == NULL) {
        return false;
    }
    /* Within 1970 to about 6000 the minute fits 32 bits (the host passes only the controller's
     * range; this guards the cast). */
    const bool known = clock->reported && clock->set && clock->wall_ms >= 0 &&
                       clock->wall_ms / 60000 <= (int64_t)INT32_MAX / 2;
    const bool unset = clock->reported && !clock->set;
    furnace_hmi_operator_clock_t shown = explorer->clock;
    if (known) {
        /* Minutes since 1970 fit 32 bits for millennia; a time before 1970 is never offered. */
        shown = civil_from_minute((int32_t)(clock->wall_ms / 60000));
    }
    const bool changed = known != explorer->clock_known || unset != explorer->clock_unset ||
                         (known && memcmp(&shown, &explorer->clock, sizeof(shown)) != 0);
    if (!changed) {
        return true;
    }
    explorer->clock = shown;
    explorer->clock_known = known;
    explorer->clock_unset = unset;
    /* Only what shows the clock is drawn again (M21-7e review): Date & time and the Device log. */
    if ((explorer->page == FURNACE_HMI_OPERATOR_PAGE_SETTINGS && explorer->settings_tab == OPERATOR_SETTINGS_TAB_TIME) ||
        (explorer->page == FURNACE_HMI_OPERATOR_PAGE_DEVICE && explorer->device_tab == OPERATOR_DEVICE_TAB_COMPONENTS)) {
        return rebuild_page_keeping_modal(explorer);
    }
    return true;
}

bool furnace_hmi_operator_screens_set_program_limits(
    furnace_hmi_operator_screens_t *explorer, const furnace_hmi_operator_program_limits_t *limits,
    const furnace_hmi_operator_planning_reference_t *reference)
{
    if (explorer == NULL || explorer->root == NULL || limits == NULL || reference == NULL) {
        return false;
    }
    if (furnace_hmi_operator_program_limits_equal(&explorer->program_limits, limits) &&
        furnace_hmi_operator_planning_reference_equal(&explorer->planning_reference, reference)) {
        return true;
    }
    explorer->program_limits = *limits;
    /* Limits the editors could not hold offer nothing (the host checks them too). */
    if (explorer->program_limits.max_stages > FURNACE_HMI_OPERATOR_MAX_STAGES ||
        explorer->program_limits.max_stages == 0U ||
        explorer->program_limits.target_min_c > explorer->program_limits.target_max_c ||
        explorer->program_limits.target_max_c <= 0 || explorer->program_limits.rate_min_tenths < 1 ||
        explorer->program_limits.rate_min_tenths > explorer->program_limits.rate_max_tenths ||
        explorer->program_limits.curing_max_minutes <= 0) {
        explorer->program_limits.known = false;
    }
    /* An answer shown for an earlier value no longer describes the value in effect. */
    if (explorer->setting_outcome != FURNACE_HMI_OPERATOR_SETTING_PENDING &&
        (reference->known != explorer->planning_reference.known ||
         reference->decicelsius != explorer->planning_reference.decicelsius)) {
        explorer->setting_outcome = FURNACE_HMI_OPERATOR_SETTING_IDLE;
    }
    explorer->planning_reference = *reference;
    /* WI-A06: the draft's check was against the earlier limits or reference: it is checked again. */
    explorer->check_draft_valid = false;
    /* A keypad holds the range of the limits it opened with: it closes. */
    if (explorer->keyboard_mode != 0U) {
        clear_modal(explorer);
    }
    if (!explorer->manual_running) {
        manual_within_limits(explorer);
    }
    if (!rebuild_page_keeping_modal(explorer)) {
        return false;
    }
    /* What the controller's state enables and shows (Manual Start among it) follows the limits too. */
    return explorer->state == NULL || furnace_hmi_operator_screens_update(explorer, explorer->state);
}

bool furnace_hmi_operator_screens_set_recording(furnace_hmi_operator_screens_t *explorer,
                                                const furnace_hmi_controller_recording_t *recording)
{
    if (explorer == NULL || explorer->root == NULL || recording == NULL) {
        return false;
    }
    explorer->recording = recording;
    if ((explorer->page == FURNACE_HMI_OPERATOR_PAGE_SETTINGS && explorer->settings_tab == OPERATOR_SETTINGS_TAB_RECORDING) ||
        (explorer->page == FURNACE_HMI_OPERATOR_PAGE_DEVICE && explorer->device_tab == OPERATOR_DEVICE_TAB_HEALTH &&
         explorer->health_section == OPERATOR_HEALTH_STORAGE + 1U)) {
        return rebuild_page_keeping_modal(explorer);
    }
    return true;
}

bool furnace_hmi_operator_screens_take_recording_read(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || !explorer->recording_read_wanted) {
        return false;
    }
    explorer->recording_read_wanted = false;
    return true;
}

bool furnace_hmi_operator_screens_set_run_records(furnace_hmi_operator_screens_t *explorer,
                                                  const furnace_hmi_controller_run_records_t *records,
                                                  const furnace_hmi_controller_run_record_t *record)
{
    if (explorer == NULL || explorer->root == NULL || records == NULL || record == NULL) {
        return false;
    }
    explorer->run_records = records;
    explorer->run_record = record;
    if (explorer->page == FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY || explorer->page == FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD) {
        return rebuild_page_keeping_modal(explorer);
    }
    return true;
}

bool furnace_hmi_operator_screens_take_program_check(furnace_hmi_operator_screens_t *explorer,
                                                     furnace_hmi_program_draft_t *draft)
{
    if (explorer == NULL || draft == NULL || !explorer->check_untaken) {
        return false;
    }
    explorer->check_untaken = false;
    explorer->check_current = false; /* until the host gives this draft's check */
    *draft = explorer->check_draft;
    return true;
}

bool furnace_hmi_operator_screens_set_program_check(furnace_hmi_operator_screens_t *explorer,
                                                    const furnace_hmi_program_check_t *check, bool current)
{
    if (explorer == NULL || explorer->root == NULL || check == NULL) {
        return false;
    }
    if (current == explorer->check_current && memcmp(check, &explorer->check, sizeof(*check)) == 0) {
        return true;
    }
    explorer->check = *check;
    explorer->check_current = current;
    if (editing_draft_shown(explorer)) {
        (void)apply_check(explorer); /* a fill changes the draft: the redraw checks it again */
    }
    if (editing_draft_shown(explorer) && (explorer->page == FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR ||
                                          explorer->page == FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR ||
                                          stored_program_shown(explorer))) {
        /* WI-A06 slice 3: a stored program's plan replaces "Checking…" as it comes. */
        return rebuild_page_keeping_modal(explorer);
    }
    return true;
}

bool furnace_hmi_operator_screens_take_run_records_read(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL || !explorer->run_records_read_wanted) {
        return false;
    }
    explorer->run_records_read_wanted = false;
    return true;
}

bool furnace_hmi_operator_screens_take_run_record_open(furnace_hmi_operator_screens_t *explorer, uint32_t *sequence)
{
    if (explorer == NULL || sequence == NULL || !explorer->run_record_open_wanted) {
        return false;
    }
    explorer->run_record_open_wanted = false;
    *sequence = explorer->run_record_open_sequence;
    return true;
}

bool furnace_hmi_operator_screens_take_history_read(furnace_hmi_operator_screens_t *explorer,
                                                    furnace_hmi_history_filter_t *filter)
{
    if (explorer == NULL || !explorer->history_read_wanted) {
        return false;
    }
    explorer->history_read_wanted = false;
    if (filter != NULL) {
        *filter = log_controller_filter(explorer);
    }
    return true;
}

void furnace_hmi_operator_screens_destroy(furnace_hmi_operator_screens_t *explorer)
{
    if (explorer == NULL) {
        return;
    }
    lv_async_call_cancel(deferred_action, explorer);
    if (explorer->root != NULL && lv_obj_is_valid(explorer->root)) {
        lv_obj_delete(explorer->root);
    }
    memset(explorer, 0, sizeof(*explorer));
}

int32_t furnace_hmi_operator_program_curing_minutes(const furnace_hmi_operator_program_t *program)
{
    return program_curing_minutes(program);
}

int32_t furnace_hmi_operator_program_cooling_minutes(const furnace_hmi_operator_program_t *program)
{
    return program_cooling_minutes(program);
}

int32_t furnace_hmi_operator_clock_minute(const furnace_hmi_operator_clock_t *clock)
{
    return days_from_civil(clock->year, clock->month, clock->day) * 1440 + clock->hour * 60 + clock->minute;
}
