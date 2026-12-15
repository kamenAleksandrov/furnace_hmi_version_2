/* SPDX-License-Identifier: Apache-2.0 */

/*
 * The texts of the controller's history entries and health (Phase 21 M21-7c;
 * plan, "M21-7c, the Device log and health"). Every entry gets a text: an
 * event this HMI does not know is named by its number, never dropped.
 */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <furnace_hmi/ui_strings.h>

#include "operator_diagnostics.h"

/* Event IDs (furnace core/diag, enum furnace_diag_event_id; stable values). */
#define EVENT_RECORDS_LOST 1U
#define EVENT_WALL_CLOCK 2U
#define EVENT_CONTROLLER_STARTED 10U
#define EVENT_RUN 11U
#define EVENT_FAULT 12U
#define EVENT_SENSING_STATE 13U
#define EVENT_SENSOR_CHANNEL 14U
#define EVENT_LINK 15U
#define EVENT_FAULT_EVENTS_MISSED 16U
#define EVENT_MEASUREMENT_STATE 17U
#define EVENT_BOOT 30U
#define EVENT_CONFIGURATION 31U
#define EVENT_COUNTER_WRITE_FAILED 32U
/* Furnace WI-J12-c: repeat summaries, storage write classes, a log's lost entries. */
#define EVENT_REPEATS 3U
#define EVENT_STORAGE_WRITE 34U
#define EVENT_LOG_ENTRIES_LOST 35U
#define STORE_CLASSES 9U /* furnace enum furnace_app_store_class */
#define LOG_CRITICAL_RECORD 5U /* a log is named by its first record (furnace app_runtime.h) */
#define LOG_GENERAL_RECORD 9U
#define LOG_AUDIT_RECORD 13U

#define RUN_CODES 39U
#define FAULT_TRANSITIONS 11U /* 10, 11: a Continue's cover (WI-F03) */
#define FAULT_CLASSES 5U
#define FAULT_CONSEQUENCES 5U
#define CONFIG_ACTIONS 14U /* 13, 14: CLOCK_SET applied and refused (M21-7e) */
#define MEASUREMENT_STATES 6U
#define SENSING_STATES 7U
#define SUBSYSTEMS 14U

/* Health subsystems whose detail is a count (controller interface, 20d-4). */
#define SUBSYSTEM_CONTROL_LOOP 1U
#define SUBSYSTEM_RECORDER 6U
#define SUBSYSTEM_EVENT_LOG 9U
/* Wire 0.18 (furnace WI-J12): the sensor channels, the heater outputs, the fan, watchdog and reset. */
#define SUBSYSTEM_SENSORS 11U
#define SUBSYSTEM_ACTUATOR 12U
#define SUBSYSTEM_FAN 13U
#define SUBSYSTEM_WATCHDOG 14U

static const char *text_of(furnace_hmi_ui_string_id_t id)
{
    return furnace_hmi_ui_string(id);
}

/* Parameter index's value, 0 when the entry has fewer. */
static uint32_t param(const furnace_hmi_controller_history_entry_t *e, uint8_t index)
{
    return (index < e->param_count) ? e->param_values[index] : 0U;
}

static bool history_alarm(const furnace_hmi_controller_history_entry_t *e)
{
    return e->category == OPERATOR_DIAG_CATEGORY_FAULT || e->category == OPERATOR_DIAG_CATEGORY_SENSOR ||
           e->category == OPERATOR_DIAG_CATEGORY_ACTUATOR || e->severity >= OPERATOR_DIAG_SEVERITY_ERROR;
}

bool operator_history_listed(const furnace_hmi_controller_history_entry_t *e, operator_history_group_t group)
{
    const bool run = e->category == OPERATOR_DIAG_CATEGORY_RUN;

    switch (group) {
    case OPERATOR_HISTORY_PROGRAMS:
        return run;
    case OPERATOR_HISTORY_ALARMS:
        return history_alarm(e);
    case OPERATOR_HISTORY_SYSTEM:
        return !run && !history_alarm(e);
    default:
        return false;
    }
}

/* Run event codes whose stage is meaningful (furnace core/run, enum furnace_run_event_code). */
static bool run_code_names_stage(uint32_t code)
{
    return (code >= 2U && code <= 15U) || code == 22U || code == 29U || code == 30U;
}

static void run_text(const furnace_hmi_controller_history_entry_t *e, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t codes[RUN_CODES] = {
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_1,  FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_2,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_3,  FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_4,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_5,  FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_6,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_7,  FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_8,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_9,  FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_10,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_11, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_12,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_13, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_14,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_15, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_16,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_17, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_18,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_19, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_20,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_21, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_22,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_23, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_24,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_25, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_26,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_27, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_28,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_29, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_30,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_31, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_32,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_33, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_34,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_35, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_36,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_37, FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_38,
        FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_39,
    };
    const uint32_t code = param(e, 0U);
    const uint32_t run = param(e, 3U);
    char unknown[32];
    const char *what;

    if (code >= 1U && code <= RUN_CODES) {
        what = text_of(codes[code - 1U]);
    } else {
        (void)snprintf(unknown, sizeof(unknown), text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_STATE_FORMAT),
                       (unsigned int)code);
        what = unknown;
    }
    if (run_code_names_stage(code)) {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_STAGE_FORMAT),
                       (unsigned int)run, (unsigned int)(param(e, 1U) + 1U), what);
    } else {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_RUN_FORMAT),
                       (unsigned int)run, what);
    }
}

/* "<format>" with a table text for code 1..count, or "state <code>". */
static void coded_text(furnace_hmi_ui_string_id_t format, const furnace_hmi_ui_string_id_t *table,
                       uint32_t count, uint32_t code, char *buffer, size_t capacity)
{
    char state[32];
    const char *what = state;

    if (code >= 1U && code <= count) {
        what = text_of(table[code - 1U]);
    } else {
        (void)snprintf(state, sizeof(state), text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_STATE_FORMAT),
                       (unsigned int)code);
    }
    (void)snprintf(buffer, capacity, text_of(format), what);
}

static void fault_text(const furnace_hmi_controller_history_entry_t *e, char *buffer,
                       size_t capacity)
{
    static const furnace_hmi_ui_string_id_t transitions[FAULT_TRANSITIONS] = {
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_1,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_2,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_3,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_4,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_5,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_6,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_7,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_8,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_9,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_10,
        FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_11,
    };
    char name[64];
    char state[32];
    const uint32_t transition = param(e, 3U);
    const char *what = state;

    if (transition >= 1U && transition <= FAULT_TRANSITIONS) {
        what = text_of(transitions[transition - 1U]);
    } else {
        (void)snprintf(state, sizeof(state), text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_STATE_FORMAT),
                       (unsigned int)transition);
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_FORMAT),
                   operator_fault_title((uint8_t)param(e, 0U), name, sizeof(name)), what);
}

static void config_text(const furnace_hmi_controller_history_entry_t *e, char *buffer,
                        size_t capacity)
{
    static const furnace_hmi_ui_string_id_t actions[CONFIG_ACTIONS] = {
        FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_1,  FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_2,
        FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_3,  FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_4,
        FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_5,  FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_6,
        FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_7,  FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_8,
        FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_9,  FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_10,
        FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_11, FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_12,
        FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_13, FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_14,
    };
    const uint32_t action = param(e, 0U);

    if (action >= 1U && action <= CONFIG_ACTIONS) {
        (void)snprintf(buffer, capacity, "%s", text_of(actions[action - 1U]));
    } else {
        char severity[32];

        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_UNKNOWN_FORMAT),
                       (unsigned int)e->event_id, operator_severity_text(e->severity, severity, sizeof(severity)));
    }
}

/* A storage write class's name: "settings", "general log", ... or "storage <n>". */
static const char *store_class_text(uint32_t cls, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t classes[STORE_CLASSES] = {
        FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_1, FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_2,
        FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_3, FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_4,
        FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_5, FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_6,
        FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_7, FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_8,
        FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_9,
    };

    if (cls >= 1U && cls <= STORE_CLASSES) {
        return text_of(classes[cls - 1U]);
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_FORMAT), (unsigned int)cls);
    return buffer;
}

/* The log a LOG_ENTRIES_LOST entry names by its first record, as a storage class. */
static uint32_t log_class(uint32_t first_record)
{
    switch (first_record) {
    case LOG_CRITICAL_RECORD:
        return 7U;
    case LOG_GENERAL_RECORD:
        return 8U;
    case LOG_AUDIT_RECORD:
        return 9U;
    default:
        return first_record + 100U; /* unknown: "storage <n>" */
    }
}

/* A repeat summary: "<source>: <n> more changes" (furnace ADR-0011 amendment, WI-J12-c). */
static void repeats_text(const furnace_hmi_controller_history_entry_t *e, char *buffer, size_t capacity)
{
    char source[96];
    char part[48];
    const uint32_t counted = param(e, 0U);
    const uint32_t from = param(e, 1U);

    switch (counted) {
    case EVENT_SENSOR_CHANNEL:
        (void)snprintf(source, sizeof(source), text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEAT_SENSOR_FORMAT),
                       (unsigned int)from);
        break;
    case EVENT_LINK:
        (void)snprintf(source, sizeof(source), "%s", text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEAT_LINK));
        break;
    case EVENT_SENSING_STATE:
        (void)snprintf(source, sizeof(source), "%s", text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEAT_SENSING));
        break;
    case EVENT_MEASUREMENT_STATE:
        (void)snprintf(source, sizeof(source), "%s", text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEAT_MEASUREMENT));
        break;
    case EVENT_STORAGE_WRITE:
        (void)snprintf(source, sizeof(source), text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEAT_STORAGE_FORMAT),
                       store_class_text(from, part, sizeof(part)));
        break;
    case EVENT_FAULT: { /* the source: fault ID in the low 16 bits */
        char name[64];

        (void)snprintf(source, sizeof(source), "%s",
                       operator_fault_title((uint8_t)(from & 0xFFFFU), name, sizeof(name)));
        break;
    }
    default:
        (void)snprintf(source, sizeof(source), text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEAT_EVENT_FORMAT),
                       (unsigned int)counted);
        break;
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEATS_FORMAT), source,
                   (unsigned int)param(e, 2U));
}

void operator_history_text(const furnace_hmi_controller_history_entry_t *e, char *buffer,
                           size_t capacity)
{
    char part[48];

    static const furnace_hmi_ui_string_id_t measurement[MEASUREMENT_STATES] = {
        FURNACE_HMI_UI_STRING_CTRL_LOG_MEASUREMENT_1, FURNACE_HMI_UI_STRING_CTRL_LOG_MEASUREMENT_2,
        FURNACE_HMI_UI_STRING_CTRL_LOG_MEASUREMENT_3, FURNACE_HMI_UI_STRING_CTRL_LOG_MEASUREMENT_4,
        FURNACE_HMI_UI_STRING_CTRL_LOG_MEASUREMENT_5, FURNACE_HMI_UI_STRING_CTRL_LOG_MEASUREMENT_6,
    };
    static const furnace_hmi_ui_string_id_t sensing[SENSING_STATES] = {
        FURNACE_HMI_UI_STRING_CTRL_LOG_SENSING_1, FURNACE_HMI_UI_STRING_CTRL_LOG_SENSING_2,
        FURNACE_HMI_UI_STRING_CTRL_LOG_SENSING_3, FURNACE_HMI_UI_STRING_CTRL_LOG_SENSING_4,
        FURNACE_HMI_UI_STRING_CTRL_LOG_SENSING_5, FURNACE_HMI_UI_STRING_CTRL_LOG_SENSING_6,
        FURNACE_HMI_UI_STRING_CTRL_LOG_SENSING_7,
    };

    switch (e->event_id) {
    case EVENT_RUN:
        run_text(e, buffer, capacity);
        return;
    case EVENT_FAULT:
        fault_text(e, buffer, capacity);
        return;
    case EVENT_CONFIGURATION:
        config_text(e, buffer, capacity);
        return;
    case EVENT_MEASUREMENT_STATE:
        coded_text(FURNACE_HMI_UI_STRING_CTRL_LOG_MEASUREMENT_FORMAT, measurement, MEASUREMENT_STATES,
                   param(e, 0U), buffer, capacity);
        return;
    case EVENT_SENSING_STATE:
        coded_text(FURNACE_HMI_UI_STRING_CTRL_LOG_SENSING_FORMAT, sensing, SENSING_STATES,
                   param(e, 0U), buffer, capacity);
        return;
    case EVENT_SENSOR_CHANNEL:
        (void)snprintf(buffer, capacity,
                       text_of(param(e, 1U) != 0U ? FURNACE_HMI_UI_STRING_CTRL_LOG_SENSOR_FAULT_FORMAT
                                                  : FURNACE_HMI_UI_STRING_CTRL_LOG_SENSOR_OK_FORMAT),
                       (unsigned int)param(e, 0U));
        return;
    case EVENT_LINK:
        (void)snprintf(buffer, capacity, "%s",
                       text_of(param(e, 0U) != 0U ? FURNACE_HMI_UI_STRING_CTRL_LOG_LINK_UP
                                                  : FURNACE_HMI_UI_STRING_CTRL_LOG_LINK_DOWN));
        return;
    case EVENT_RECORDS_LOST:
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_RECORDS_LOST_FORMAT),
                       (unsigned int)param(e, 1U));
        return;
    case EVENT_FAULT_EVENTS_MISSED:
        (void)snprintf(buffer, capacity,
                       text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_EVENTS_MISSED_FORMAT),
                       (unsigned int)param(e, 0U));
        return;
    case EVENT_WALL_CLOCK:
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_WALL_CLOCK));
        return;
    case EVENT_CONTROLLER_STARTED:
        (void)snprintf(buffer, capacity, "%s",
                       text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_CONTROLLER_STARTED));
        return;
    case EVENT_BOOT:
        /* WARNING when the reset cause is known and unusual (furnace ADR-0017). */
        (void)snprintf(buffer, capacity,
                       text_of(e->severity >= OPERATOR_DIAG_SEVERITY_WARNING
                                   ? FURNACE_HMI_UI_STRING_CTRL_LOG_BOOT_RESET_FORMAT
                                   : FURNACE_HMI_UI_STRING_CTRL_LOG_BOOT_FORMAT),
                       (unsigned int)param(e, 0U));
        return;
    case EVENT_COUNTER_WRITE_FAILED:
        (void)snprintf(buffer, capacity, "%s",
                       text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_COUNTER_WRITE_FAILED));
        return;
    case EVENT_REPEATS:
        repeats_text(e, buffer, capacity);
        return;
    case EVENT_STORAGE_WRITE:
        (void)snprintf(buffer, capacity,
                       text_of(param(e, 1U) != 0U ? FURNACE_HMI_UI_STRING_CTRL_LOG_STORAGE_FAILING_FORMAT
                                                  : FURNACE_HMI_UI_STRING_CTRL_LOG_STORAGE_OK_FORMAT),
                       store_class_text(param(e, 0U), part, sizeof(part)));
        return;
    case EVENT_LOG_ENTRIES_LOST:
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_LOG_LOST_FORMAT),
                       (unsigned int)param(e, 1U), store_class_text(log_class(param(e, 0U)), part, sizeof(part)));
        return;
    default: {
        char severity[32];

        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_UNKNOWN_FORMAT),
                       (unsigned int)e->event_id, operator_severity_text(e->severity, severity, sizeof(severity)));
        return;
    }
    }
}

const char *operator_severity_text(uint8_t severity, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t severities[OPERATOR_DIAG_SEVERITY_COUNT] = {
        FURNACE_HMI_UI_STRING_CTRL_SEVERITY_0, FURNACE_HMI_UI_STRING_CTRL_SEVERITY_1,
        FURNACE_HMI_UI_STRING_CTRL_SEVERITY_2, FURNACE_HMI_UI_STRING_CTRL_SEVERITY_3,
    };

    if (severity < OPERATOR_DIAG_SEVERITY_COUNT) {
        return text_of(severities[severity]);
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_SEVERITY_FORMAT), (unsigned int)severity);
    return buffer;
}

void operator_history_since_start(uint64_t mono_ms, char *buffer, size_t capacity)
{
    const uint64_t seconds = mono_ms / 1000U;
    const uint64_t hours = seconds / 3600U;

    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_SINCE_START_FORMAT),
                   (unsigned int)(hours > UINT32_MAX ? UINT32_MAX : hours),
                   (unsigned int)((seconds / 60U) % 60U), (unsigned int)(seconds % 60U));
}

void operator_history_parameters(const furnace_hmi_controller_history_entry_t *e, char *buffer,
                                 size_t capacity)
{
    size_t used = 0U;

    buffer[0] = '\0';
    for (uint8_t i = 0U; i < e->param_count && i < FURNACE_HMI_CONTROLLER_EVENT_PARAMS; i++) {
        const int n = snprintf(buffer + used, capacity - used, "%s%u:%u", (i == 0U) ? "" : ", ",
                               (unsigned int)e->param_types[i], (unsigned int)e->param_values[i]);

        if (n < 0 || (size_t)n >= capacity - used) {
            return; /* truncated; still NUL-terminated */
        }
        used += (size_t)n;
    }
}

const char *operator_fault_title(uint8_t fault_id, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t titles[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_1,  FURNACE_HMI_UI_STRING_UI_LAB_FAULT_2,
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_3,  FURNACE_HMI_UI_STRING_UI_LAB_FAULT_4,
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_5,  FURNACE_HMI_UI_STRING_UI_LAB_FAULT_6,
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_7,  FURNACE_HMI_UI_STRING_UI_LAB_FAULT_8,
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_9,  FURNACE_HMI_UI_STRING_UI_LAB_FAULT_10,
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_11, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_12,
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_13, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_14,
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_15, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_16,
        FURNACE_HMI_UI_STRING_UI_LAB_FAULT_17, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_18,
    };

    if (fault_id >= 1U && fault_id <= sizeof(titles) / sizeof(titles[0])) {
        return text_of(titles[fault_id - 1U]);
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_TITLE_FORMAT),
                   (unsigned int)fault_id);
    return buffer;
}

const char *operator_subsystem_name(uint8_t subsystem, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t names[SUBSYSTEMS] = {
        FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_1, FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_2,
        FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_3, FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_4,
        FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_5, FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_6,
        FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_7, FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_8,
        FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_9, FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_10,
        FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_11, FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_12,
        FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_13, FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_14,
    };

    if (subsystem >= 1U && subsystem <= SUBSYSTEMS) {
        return text_of(names[subsystem - 1U]);
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_FORMAT),
                   (unsigned int)subsystem);
    return buffer;
}

void operator_subsystem_detail(const furnace_hmi_controller_subsystem_t *s, char *buffer,
                               size_t capacity)
{
    if (s->subsystem == SUBSYSTEM_CONTROL_LOOP) {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_DETAIL_SKIPPED_FORMAT),
                       (unsigned int)s->detail);
    } else if (s->subsystem == SUBSYSTEM_RECORDER || s->subsystem == SUBSYSTEM_EVENT_LOG) {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_DETAIL_LOST_FORMAT),
                       (unsigned int)s->detail);
    } else {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_DETAIL_FLAGS_FORMAT),
                       (unsigned int)s->detail);
    }
}

/* ---- WI-H13-c: the Summary and a fault entry's details ------------------------------------- */

bool operator_history_same_event(const furnace_hmi_controller_history_entry_t *a,
                                 const furnace_hmi_controller_history_entry_t *b)
{
    if (a->event_id != b->event_id || param(a, 0U) != param(b, 0U)) {
        return false;
    }
    if (a->event_id == EVENT_FAULT) {
        return param(a, 1U) == param(b, 1U) && param(a, 3U) == param(b, 3U);
    }
    if (a->event_id == EVENT_SENSOR_CHANNEL) {
        return param(a, 1U) == param(b, 1U);
    }
    return true;
}

void operator_history_event_text(const furnace_hmi_controller_history_entry_t *e, char *buffer,
                                 size_t capacity)
{
    char text[160];

    if (e->event_id != EVENT_RUN) {
        operator_history_text(e, buffer, capacity);
        return;
    }
    /* The run's own text, without the run and stage numbers. */
    const char *colon;

    run_text(e, text, sizeof(text));
    colon = strstr(text, ": ");
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY_RUN_FORMAT),
                   colon != NULL ? colon + 2 : text);
}

const char *operator_fault_class(uint32_t code, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t classes[FAULT_CLASSES] = {
        FURNACE_HMI_UI_STRING_CTRL_FAULT_CLASS_0, FURNACE_HMI_UI_STRING_CTRL_FAULT_CLASS_1,
        FURNACE_HMI_UI_STRING_CTRL_FAULT_CLASS_2, FURNACE_HMI_UI_STRING_CTRL_FAULT_CLASS_3,
        FURNACE_HMI_UI_STRING_CTRL_FAULT_CLASS_4,
    };
    if (code < FAULT_CLASSES) { return text_of(classes[code]); }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_STATE_FORMAT), (unsigned int)code);
    return buffer;
}

bool operator_fault_entry_detail(const furnace_hmi_controller_history_entry_t *e, bool faults_usable,
                                 bool complete, const furnace_hmi_fault_entry_t *faults, uint8_t fault_count,
                                 char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t consequences[FAULT_CONSEQUENCES] = {
        FURNACE_HMI_UI_STRING_CTRL_FAULT_CONSEQUENCE_0, FURNACE_HMI_UI_STRING_CTRL_FAULT_CONSEQUENCE_1,
        FURNACE_HMI_UI_STRING_CTRL_FAULT_CONSEQUENCE_2, FURNACE_HMI_UI_STRING_CTRL_FAULT_CONSEQUENCE_3,
        FURNACE_HMI_UI_STRING_CTRL_FAULT_CONSEQUENCE_4,
    };
    char class_text[32];
    char consequence_text[32];
    char now[96];
    const uint32_t fault_class = param(e, 2U);
    const uint32_t consequence = param(e, 4U);

    if (e->event_id != EVENT_FAULT) {
        return false;
    }
    const char *classification = operator_fault_class(fault_class, class_text, sizeof(class_text));
    if (consequence < FAULT_CONSEQUENCES) {
        (void)snprintf(consequence_text, sizeof(consequence_text), "%s", text_of(consequences[consequence]));
    } else {
        (void)snprintf(consequence_text, sizeof(consequence_text),
                       text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_STATE_FORMAT), (unsigned int)consequence);
    }
    /* Active versus historical: the controller's current entry of this fault and source, if any. */
    (void)snprintf(now, sizeof(now), "%s",
                   text_of(faults_usable && complete ? FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_NONE
                                                     : FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_UNKNOWN));
    for (uint8_t i = 0U; faults_usable && i < fault_count; ++i) {
        const furnace_hmi_fault_entry_t *f = &faults[i];

        if (f->fault_id == param(e, 0U) && f->source == param(e, 1U)) {
            (void)snprintf(now, sizeof(now),
                           text_of(f->active    ? FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_ACTIVE_FORMAT
                                   : f->latched ? FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_LATCHED_FORMAT
                                                : FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_LISTED_FORMAT),
                           (unsigned int)f->occurrences);
            break;
        }
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_DETAIL_FORMAT),
                   (unsigned int)param(e, 1U), classification, consequence_text, (int)(int32_t)param(e, 6U), now);
    return true;
}

/* ---- WI-H13-c2: the health dashboard ------------------------------------------------------- */

/* Health subsystems (controller interface, Diagnostics) and their sections. */
#define SUBSYSTEM_THREAD_CONTROL 2U
#define SUBSYSTEM_THREAD_PERSISTENCE 5U
#define SUBSYSTEM_STORAGE 7U
#define SUBSYSTEM_CONFIGURATION 8U
#define SUBSYSTEM_LINK 10U

/* Thread flags: liveness judged, stalled, stack measured, stack margin low. */
#define THREAD_JUDGED 0x1U
#define THREAD_STALLED 0x2U
#define THREAD_STACK_MEASURED 0x4U
#define THREAD_STACK_LOW 0x8U
#define STORAGE_FLAGS 7U
#define CONFIG_STATES 8U
#define SETTINGS_STATES 4U
#define INSTALL_STATES 3U

/* measurement_state (SENS-08) and store_readiness (FAULT-12) as the controller sends them. */
#define MEASUREMENT_STATES_KNOWN 7U
#define STORE_STATES 4U
/* Faults of the measurement (furnace core/fault): MEASUREMENT_INVALID 1, MEASUREMENT_STALE 2,
 * SENSOR_CHANNEL 3 (the client's sensor fault kind). */
#define FAULT_MEASUREMENT_INVALID 1U
#define FAULT_MEASUREMENT_STALE 2U
#define FAULT_SENSOR_CHANNEL 3U

static const uint8_t runtime_parts[] = {
    SUBSYSTEM_CONTROL_LOOP, SUBSYSTEM_THREAD_CONTROL, 3U, 4U, SUBSYSTEM_THREAD_PERSISTENCE,
    SUBSYSTEM_CONFIGURATION,
};
static const uint8_t communication_parts[] = { SUBSYSTEM_LINK };
static const uint8_t storage_parts[] = { SUBSYSTEM_STORAGE, SUBSYSTEM_RECORDER, SUBSYSTEM_EVENT_LOG };
static const uint8_t sensor_parts[] = { SUBSYSTEM_SENSORS };
static const uint8_t output_parts[] = { SUBSYSTEM_ACTUATOR, SUBSYSTEM_FAN };

/* SENSORS detail (furnace WI-J12): the state, faulted channels, the excluded count and flags. */
#define SENSORS_STATES 7U
#define SENSORS_TRIPPED (1UL << 24)
#define SENSORS_EXPIRED (1UL << 25)
#define SENSORS_INVALID (1UL << 26)
/* ACTUATOR and FAN detail flags. */
#define ACTUATOR_SSR_ON 0x1U
#define ACTUATOR_CONTACTOR_ON 0x2U
#define ACTUATOR_FEEDBACK 0x4U
#define ACTUATOR_NESTED 0x8U
#define ACTUATOR_FAULTS 3U
#define FAN_ON 0x1U
#define FAN_FORCED 0x2U
#define FAN_OUTPUT 0x4U
#define FAN_FEEDBACK 0x8U
/* WATCHDOG detail flags. */
#define WATCHDOG_SUPERVISING 0x1U
#define WATCHDOG_RESET_UNUSUAL 0x4U

const char *operator_health_state_text(uint8_t state)
{
    static const furnace_hmi_ui_string_id_t states[] = {
        FURNACE_HMI_UI_STRING_HEALTH_STATE_0, FURNACE_HMI_UI_STRING_HEALTH_STATE_1,
        FURNACE_HMI_UI_STRING_HEALTH_STATE_2, FURNACE_HMI_UI_STRING_HEALTH_STATE_3,
    };
    return text_of(states[state < sizeof(states) / sizeof(states[0]) ? state : 0U]);
}

/* The controller's ranking of its overall state: FAULT, WARNING, UNKNOWN, OK. */
static uint8_t health_rank(uint8_t state)
{
    return state == FURNACE_HMI_HEALTH_FAULT ? 3U
         : state == FURNACE_HMI_HEALTH_WARNING ? 2U
         : state == FURNACE_HMI_HEALTH_OK ? 0U : 1U;
}

/* An unknown code is UNKNOWN. */
static uint8_t health_known(uint8_t state)
{
    return state <= FURNACE_HMI_HEALTH_FAULT ? state : FURNACE_HMI_HEALTH_UNKNOWN;
}

static const furnace_hmi_controller_subsystem_t *reported(const furnace_hmi_controller_health_t *health,
                                                          uint8_t subsystem)
{
    for (uint8_t i = 0U; i < health->subsystem_count && i < FURNACE_HMI_CONTROLLER_HEALTH_SUBSYSTEMS; ++i) {
        if (health->subsystems[i].subsystem == subsystem) {
            return &health->subsystems[i];
        }
    }
    return NULL;
}

/* "<format>" of a code's table text, or "code n" for one this HMI does not know. */
static const char *table_text(const furnace_hmi_ui_string_id_t *table, uint32_t count, uint32_t code,
                              char *buffer, size_t capacity)
{
    if (code < count) {
        return text_of(table[code]);
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_CODE_FORMAT), (unsigned int)code);
    return buffer;
}

static void thread_detail(uint32_t flags, char *buffer, size_t capacity)
{
    const char *liveness = text_of((flags & THREAD_STALLED) != 0U    ? FURNACE_HMI_UI_STRING_HEALTH_THREAD_STALLED
                                   : (flags & THREAD_JUDGED) == 0U ? FURNACE_HMI_UI_STRING_HEALTH_THREAD_NOT_JUDGED
                                                                   : FURNACE_HMI_UI_STRING_HEALTH_THREAD_RUNNING);

    (void)snprintf(buffer, capacity,
                   text_of((flags & THREAD_STACK_LOW) != 0U        ? FURNACE_HMI_UI_STRING_HEALTH_STACK_LOW_FORMAT
                           : (flags & THREAD_STACK_MEASURED) != 0U ? FURNACE_HMI_UI_STRING_HEALTH_STACK_OK_FORMAT
                                                                   : FURNACE_HMI_UI_STRING_HEALTH_STACK_UNMEASURED_FORMAT),
                   liveness);
}

/* The configuration in bits 0-7, the settings in 8-15, an installation in 16-23 (0 none). */
static void configuration_detail(uint32_t detail, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t configs[CONFIG_STATES] = {
        FURNACE_HMI_UI_STRING_HEALTH_CONFIG_0, FURNACE_HMI_UI_STRING_HEALTH_CONFIG_1,
        FURNACE_HMI_UI_STRING_HEALTH_CONFIG_2, FURNACE_HMI_UI_STRING_HEALTH_CONFIG_3,
        FURNACE_HMI_UI_STRING_HEALTH_CONFIG_4, FURNACE_HMI_UI_STRING_HEALTH_CONFIG_5,
        FURNACE_HMI_UI_STRING_HEALTH_CONFIG_6, FURNACE_HMI_UI_STRING_HEALTH_CONFIG_7,
    };
    static const furnace_hmi_ui_string_id_t settings[SETTINGS_STATES] = {
        FURNACE_HMI_UI_STRING_HEALTH_SETTINGS_0, FURNACE_HMI_UI_STRING_HEALTH_SETTINGS_1,
        FURNACE_HMI_UI_STRING_HEALTH_SETTINGS_2, FURNACE_HMI_UI_STRING_HEALTH_SETTINGS_3,
    };
    static const furnace_hmi_ui_string_id_t installs[INSTALL_STATES] = {
        FURNACE_HMI_UI_STRING_HEALTH_INSTALL_1, FURNACE_HMI_UI_STRING_HEALTH_INSTALL_2,
        FURNACE_HMI_UI_STRING_HEALTH_INSTALL_3,
    };
    char config_code[24];
    char settings_code[24];
    char both[96];
    const uint32_t install = (detail >> 16) & 0xFFU;

    (void)snprintf(both, sizeof(both), text_of(FURNACE_HMI_UI_STRING_HEALTH_LIST_FORMAT),
                   table_text(configs, CONFIG_STATES, detail & 0xFFU, config_code, sizeof(config_code)),
                   table_text(settings, SETTINGS_STATES, (detail >> 8) & 0xFFU, settings_code, sizeof(settings_code)));
    if (install == 0U) {
        (void)snprintf(buffer, capacity, "%s", both);
        return;
    }
    char install_code[24];
    const char *install_text = install_code;

    if (install <= INSTALL_STATES) {
        install_text = text_of(installs[install - 1U]);
    } else {
        (void)snprintf(install_code, sizeof(install_code), text_of(FURNACE_HMI_UI_STRING_HEALTH_CODE_FORMAT),
                       (unsigned int)install);
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_LIST_FORMAT), both, install_text);
}

/* Every storage flag set, in the controller's bit order; none: no problem reported. */
static void storage_detail(uint32_t flags, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t texts[STORAGE_FLAGS] = {
        FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_0, FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_1,
        FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_2, FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_3,
        FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_4, FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_5,
        FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_6,
    };
    /* FAULT-level conditions first (bits 0, 1, 3, 4), so a cut text never hides them (review F3). */
    static const uint8_t order[32] = { 0U,  1U,  3U,  4U,  2U,  5U,  6U,  7U,  8U,  9U,  10U,
                                       11U, 12U, 13U, 14U, 15U, 16U, 17U, 18U, 19U, 20U, 21U,
                                       22U, 23U, 24U, 25U, 26U, 27U, 28U, 29U, 30U, 31U };
    size_t used = 0U;

    buffer[0] = '\0';
    for (uint8_t index = 0U; index < 32U; ++index) {
        const uint8_t bit = order[index];

        if ((flags & (1UL << bit)) == 0U) {
            continue;
        }
        char unknown[24];
        const char *text = unknown;

        if (bit < STORAGE_FLAGS) {
            text = text_of(texts[bit]);
        } else {
            (void)snprintf(unknown, sizeof(unknown), text_of(FURNACE_HMI_UI_STRING_HEALTH_CODE_FORMAT),
                           (unsigned int)(1UL << bit));
        }
        const int n = snprintf(buffer + used, capacity - used, "%s%s", used == 0U ? "" : ", ", text);

        if (n < 0 || (size_t)n >= capacity - used) {
            return; /* truncated; the label ends it with dots */
        }
        used += (size_t)n;
    }
    if (used == 0U) {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_STORAGE_NO_PROBLEM));
    }
}

/* Appends ", text" (or text first); false once the buffer is full (the label ends it with dots). */
static bool append_text(char *buffer, size_t capacity, size_t *used, const char *text)
{
    const int n = snprintf(buffer + *used, capacity - *used, "%s%s", *used == 0U ? "" : ", ", text);

    if (n < 0 || (size_t)n >= capacity - *used) {
        return false;
    }
    *used += (size_t)n;
    return true;
}

/* WI-J12: the chamber state, the faulted channels by the controller's numbers, the excluded count, the flags. */
static void sensors_detail(uint32_t detail, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t states[SENSORS_STATES] = {
        FURNACE_HMI_UI_STRING_HEALTH_SENSORS_STATE_1, FURNACE_HMI_UI_STRING_HEALTH_SENSORS_STATE_2,
        FURNACE_HMI_UI_STRING_HEALTH_SENSORS_STATE_3, FURNACE_HMI_UI_STRING_HEALTH_SENSORS_STATE_4,
        FURNACE_HMI_UI_STRING_HEALTH_SENSORS_STATE_5, FURNACE_HMI_UI_STRING_HEALTH_SENSORS_STATE_6,
        FURNACE_HMI_UI_STRING_HEALTH_SENSORS_STATE_7,
    };
    const uint32_t state = detail & 0xFFU;
    const uint32_t faulted = (detail >> 8) & 0xFFU;
    const uint32_t excluded = (detail >> 16) & 0xFFU;
    char text[48];
    size_t used = 0U;

    buffer[0] = '\0';
    if (state >= 1U && state <= SENSORS_STATES) {
        (void)snprintf(text, sizeof(text), "%s", text_of(states[state - 1U]));
    } else {
        (void)snprintf(text, sizeof(text), text_of(FURNACE_HMI_UI_STRING_HEALTH_CODE_FORMAT), (unsigned int)state);
    }
    if (!append_text(buffer, capacity, &used, text)) {
        return;
    }
    if ((detail & SENSORS_TRIPPED) != 0U &&
        !append_text(buffer, capacity, &used, text_of(FURNACE_HMI_UI_STRING_HEALTH_SENSORS_TRIPPED))) {
        return;
    }
    if (faulted != 0U) {
        char channels[24];
        size_t at = 0U;

        channels[0] = '\0';
        for (unsigned int ch = 0U; ch < 8U; ++ch) {
            if ((faulted & (1U << ch)) != 0U) {
                const int n = snprintf(channels + at, sizeof(channels) - at, "%s%u", at == 0U ? "" : " ", ch);

                at += n > 0 ? (size_t)n : 0U;
            }
        }
        (void)snprintf(text, sizeof(text), text_of(FURNACE_HMI_UI_STRING_HEALTH_SENSORS_FAULTED_FORMAT), channels);
        if (!append_text(buffer, capacity, &used, text)) {
            return;
        }
    }
    if (excluded != 0U) {
        (void)snprintf(text, sizeof(text), text_of(FURNACE_HMI_UI_STRING_HEALTH_SENSORS_EXCLUDED_FORMAT),
                       (unsigned int)excluded);
        if (!append_text(buffer, capacity, &used, text)) {
            return;
        }
    }
    if ((detail & SENSORS_EXPIRED) != 0U &&
        !append_text(buffer, capacity, &used, text_of(FURNACE_HMI_UI_STRING_HEALTH_SENSORS_EXPIRED))) {
        return;
    }
    if ((detail & SENSORS_INVALID) != 0U) {
        (void)append_text(buffer, capacity, &used, text_of(FURNACE_HMI_UI_STRING_HEALTH_SENSORS_INVALID));
    }
}

/* WI-J12: the commanded outputs, a write failure, a port defect, the contactor closes; never proof. */
static void actuator_detail(uint32_t detail, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t faults[ACTUATOR_FAULTS] = {
        FURNACE_HMI_UI_STRING_HEALTH_ACTUATOR_FAULT_1, FURNACE_HMI_UI_STRING_HEALTH_ACTUATOR_FAULT_2,
        FURNACE_HMI_UI_STRING_HEALTH_ACTUATOR_FAULT_3,
    };
    const uint32_t fault = (detail >> 8) & 0xFFU;
    char text[64];
    size_t used = 0U;

    buffer[0] = '\0';
    /* A failure first, so a cut text never hides it. */
    if (fault != 0U) {
        if (fault <= ACTUATOR_FAULTS) {
            (void)snprintf(text, sizeof(text), "%s", text_of(faults[fault - 1U]));
        } else {
            (void)snprintf(text, sizeof(text), text_of(FURNACE_HMI_UI_STRING_HEALTH_CODE_FORMAT), (unsigned int)fault);
        }
        if (!append_text(buffer, capacity, &used, text)) {
            return;
        }
    }
    if ((detail & ACTUATOR_NESTED) != 0U &&
        !append_text(buffer, capacity, &used, text_of(FURNACE_HMI_UI_STRING_HEALTH_ACTUATOR_NESTED))) {
        return;
    }
    (void)snprintf(text, sizeof(text), text_of(FURNACE_HMI_UI_STRING_HEALTH_ACTUATOR_COMMANDED_FORMAT),
                   text_of((detail & ACTUATOR_SSR_ON) != 0U ? FURNACE_HMI_UI_STRING_HEALTH_ON
                                                            : FURNACE_HMI_UI_STRING_HEALTH_OFF),
                   text_of((detail & ACTUATOR_CONTACTOR_ON) != 0U ? FURNACE_HMI_UI_STRING_HEALTH_ON
                                                                  : FURNACE_HMI_UI_STRING_HEALTH_OFF));
    if (!append_text(buffer, capacity, &used, text)) {
        return;
    }
    (void)snprintf(text, sizeof(text), text_of(FURNACE_HMI_UI_STRING_HEALTH_ACTUATOR_CLOSES_FORMAT),
                   (unsigned int)(detail >> 16));
    if (!append_text(buffer, capacity, &used, text)) {
        return;
    }
    if ((detail & ACTUATOR_FEEDBACK) == 0U) {
        (void)append_text(buffer, capacity, &used, text_of(FURNACE_HMI_UI_STRING_HEALTH_NO_FEEDBACK));
    }
}

/* WI-J12: failed writes first, then the command, a Stop's force, no fan output, no feedback. */
static void fan_detail(uint32_t detail, char *buffer, size_t capacity)
{
    const uint32_t failures = (detail >> 16) & 0xFFU;
    char text[64];
    size_t used = 0U;

    buffer[0] = '\0';
    if (failures != 0U) {
        (void)snprintf(text, sizeof(text), text_of(FURNACE_HMI_UI_STRING_HEALTH_FAN_FAILURES_FORMAT),
                       (unsigned int)failures);
        if (!append_text(buffer, capacity, &used, text)) {
            return;
        }
    }
    (void)snprintf(text, sizeof(text), text_of(FURNACE_HMI_UI_STRING_HEALTH_FAN_COMMANDED_FORMAT),
                   text_of((detail & FAN_ON) != 0U ? FURNACE_HMI_UI_STRING_HEALTH_ON : FURNACE_HMI_UI_STRING_HEALTH_OFF));
    if (!append_text(buffer, capacity, &used, text)) {
        return;
    }
    if ((detail & FAN_FORCED) != 0U &&
        !append_text(buffer, capacity, &used, text_of(FURNACE_HMI_UI_STRING_HEALTH_FAN_FORCED))) {
        return;
    }
    if ((detail & FAN_OUTPUT) == 0U &&
        !append_text(buffer, capacity, &used, text_of(FURNACE_HMI_UI_STRING_HEALTH_FAN_NO_OUTPUT))) {
        return;
    }
    if ((detail & FAN_FEEDBACK) == 0U) {
        (void)append_text(buffer, capacity, &used, text_of(FURNACE_HMI_UI_STRING_HEALTH_NO_FEEDBACK));
    }
}

/* WI-J12: whether a watchdog supervises, then this start's reset cause (unusual when the controller says so). */
static void watchdog_detail(uint32_t detail, const furnace_hmi_controller_health_t *health, char *buffer,
                            size_t capacity)
{
    char reset[48];

    if (health->reset_cause_known) {
        (void)snprintf(reset, sizeof(reset),
                       text_of((detail & WATCHDOG_RESET_UNUSUAL) != 0U ? FURNACE_HMI_UI_STRING_HEALTH_WATCHDOG_RESET_UNUSUAL_FORMAT
                                                                       : FURNACE_HMI_UI_STRING_HEALTH_WATCHDOG_RESET_FORMAT),
                       (unsigned int)health->reset_cause);
    } else {
        (void)snprintf(reset, sizeof(reset), "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_WATCHDOG_RESET_UNKNOWN));
    }
    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_LIST_FORMAT),
                   text_of((detail & WATCHDOG_SUPERVISING) != 0U ? FURNACE_HMI_UI_STRING_HEALTH_WATCHDOG_ACTIVE
                                                                 : FURNACE_HMI_UI_STRING_HEALTH_WATCHDOG_NONE),
                   reset);
}

/* A subsystem's detail as the controller's rules define it (interface, Diagnostics). */
static void part_detail(const furnace_hmi_controller_subsystem_t *s, char *buffer, size_t capacity)
{
    switch (s->subsystem) {
    case SUBSYSTEM_SENSORS:
        sensors_detail(s->detail, buffer, capacity);
        return;
    case SUBSYSTEM_ACTUATOR:
        actuator_detail(s->detail, buffer, capacity);
        return;
    case SUBSYSTEM_FAN:
        fan_detail(s->detail, buffer, capacity);
        return;
    case SUBSYSTEM_THREAD_CONTROL:
    case 3U:
    case 4U:
    case SUBSYSTEM_THREAD_PERSISTENCE:
        thread_detail(s->detail, buffer, capacity);
        return;
    case SUBSYSTEM_STORAGE:
        storage_detail(s->detail, buffer, capacity);
        return;
    case SUBSYSTEM_CONFIGURATION:
        configuration_detail(s->detail, buffer, capacity);
        return;
    case SUBSYSTEM_EVENT_LOG:
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_EVENT_LOG_LOST_FORMAT),
                       (unsigned int)s->detail);
        return;
    case SUBSYSTEM_LINK:
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_LINK_DETAIL_FORMAT),
                       (unsigned int)(s->detail & 0xFFU), (unsigned int)((s->detail >> 8) & 0xFFU),
                       (unsigned int)((s->detail >> 16) & 0xFFU), (unsigned int)((s->detail >> 24) & 0xFFU));
        return;
    default:
        operator_subsystem_detail(s, buffer, capacity);
        return;
    }
}

/* Appends a row; false when full. */
static operator_health_row_t *add_row(operator_health_row_t *rows, uint8_t *count, uint8_t capacity,
                                      const char *name, uint8_t state)
{
    if (*count >= capacity) {
        return NULL;
    }
    operator_health_row_t *row = &rows[(*count)++];

    (void)snprintf(row->name, sizeof(row->name), "%s", name);
    row->detail[0] = '\0';
    row->state = state;
    return row;
}

static void add_parts(const furnace_hmi_controller_health_t *health, const uint8_t *parts, size_t part_count,
                      operator_health_row_t *rows, uint8_t *count, uint8_t capacity)
{
    for (size_t i = 0U; i < part_count; ++i) {
        const furnace_hmi_controller_subsystem_t *s = reported(health, parts[i]);
        char name[48];
        operator_health_row_t *row =
            add_row(rows, count, capacity, operator_subsystem_name(parts[i], name, sizeof(name)),
                    s != NULL ? health_known(s->state) : FURNACE_HMI_HEALTH_UNKNOWN);

        if (row == NULL) {
            return;
        }
        if (s != NULL) {
            part_detail(s, row->detail, sizeof(row->detail));
        } else {
            (void)snprintf(row->detail, sizeof(row->detail), "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_PART_NOT_REPORTED));
        }
    }
}

/* The fact row: name and its value. */
static void add_fact(operator_health_row_t *rows, uint8_t *count, uint8_t capacity, furnace_hmi_ui_string_id_t name,
                     const char *value)
{
    operator_health_row_t *row = add_row(rows, count, capacity, text_of(name), OPERATOR_HEALTH_FACT);

    if (row != NULL) {
        (void)snprintf(row->detail, sizeof(row->detail), "%s", value);
    }
}

static bool status_known(const operator_health_inputs_t *in)
{
    return in->conditions != NULL && in->conditions->status_known;
}

static uint8_t measurement_code(const operator_health_inputs_t *in)
{
    return status_known(in) && in->conditions->measurement_state < MEASUREMENT_STATES_KNOWN
               ? in->conditions->measurement_state
               : 0U;
}

static uint8_t measurement_state_health(const operator_health_inputs_t *in);

static bool warning_active(const operator_health_inputs_t *in)
{
    return status_known(in) && in->conditions->warning_active;
}

/* The controller's warning outlasts a qualified measurement until recovery: never OK under it (review F1). */
static uint8_t measurement_health(const operator_health_inputs_t *in)
{
    if (warning_active(in) && health_rank(measurement_state_health(in)) < health_rank(FURNACE_HMI_HEALTH_WARNING)) {
        return FURNACE_HMI_HEALTH_WARNING;
    }
    return measurement_state_health(in);
}

static uint8_t measurement_state_health(const operator_health_inputs_t *in)
{
    switch (measurement_code(in)) {
    case 1U:
        return FURNACE_HMI_HEALTH_OK;
    case 2U:
    case 3U:
        return FURNACE_HMI_HEALTH_WARNING;
    case 4U:
    case 6U:
        return FURNACE_HMI_HEALTH_FAULT;
    default:
        return FURNACE_HMI_HEALTH_UNKNOWN; /* not known, or the startup qualification */
    }
}

static const char *measurement_text(const operator_health_inputs_t *in)
{
    static const furnace_hmi_ui_string_id_t names[MEASUREMENT_STATES_KNOWN] = {
        FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_0, FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_1,
        FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_2, FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_3,
        FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_4, FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_5,
        FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_6,
    };
    return text_of(names[measurement_code(in)]);
}

static void temperature_text(const operator_health_inputs_t *in, char *buffer, size_t capacity)
{
    const furnace_hmi_dashboard_state_t *state = in->state;

    if (state != NULL && state->current_temperature_c.validity != FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE &&
        measurement_code(in) == 1U) {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_TEMPERATURE_FORMAT),
                       (int)state->current_temperature_c.value);
    } else {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_TEMPERATURE_NONE));
    }
}

/* The controller's current measurement faults, from its fault list; not known without it. */
static void measurement_faults_text(const operator_health_inputs_t *in, char *buffer, size_t capacity)
{
    const furnace_hmi_dashboard_state_t *state = in->state;
    unsigned int count = 0U;

    if (state == NULL || !state->faults_known || state->faults_outdated ||
        state->availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT) {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_NOT_KNOWN));
        return;
    }
    for (uint8_t i = 0U; i < state->fault_count && i < FURNACE_HMI_DASHBOARD_MAX_FAULTS; ++i) {
        if (state->faults[i].fault_id == FAULT_MEASUREMENT_INVALID ||
            state->faults[i].fault_id == FAULT_MEASUREMENT_STALE || state->faults[i].fault_id == FAULT_SENSOR_CHANNEL) {
            ++count;
        }
    }
    if (count == 0U && state->fault_total > state->fault_count) {
        /* Part of the list only: a measurement fault may be among the rest. */
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_NOT_KNOWN));
    } else if (count == 0U) {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_SENSOR_FAULTS_NONE));
    } else {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_SENSOR_FAULTS_FORMAT), count);
    }
}

static void connection_text(const operator_health_inputs_t *in, char *buffer, size_t capacity)
{
    const furnace_hmi_controller_conditions_t *c = in->conditions;

    if (c == NULL || c->link == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE) {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_NONE));
    } else if (c->link != FURNACE_HMI_STATE_AVAILABILITY_CURRENT) {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_STALE));
    } else if (c->protocol_known) {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_CONNECTED_FORMAT),
                       (unsigned int)c->protocol_major, (unsigned int)c->protocol_minor);
    } else {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_CONNECTED));
    }
}

/* A recording stream as the controller's DIAG_CONFIG gives it, or why it is not shown. */
static void recording_text(const operator_health_inputs_t *in, uint8_t stream, char *buffer, size_t capacity)
{
    const furnace_hmi_controller_recording_t *r = in->recording;

    if (r == NULL || !r->valid) {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_RECORDING_NOT_READ));
        return;
    }
    for (uint8_t i = 0U; i < r->count && i < FURNACE_HMI_CONTROLLER_RECORDING_STREAMS; ++i) {
        if (r->streams[i].stream != stream) {
            continue;
        }
        if (!r->streams[i].enabled) {
            (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_OFF));
        } else {
            (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_RECORDING_EVERY_FORMAT),
                           (unsigned int)(r->streams[i].interval_ms / 1000U));
        }
        return;
    }
    (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_RECORDING_NOT_OFFERED));
}

static void store_text(const operator_health_inputs_t *in, char *buffer, size_t capacity)
{
    static const furnace_hmi_ui_string_id_t names[STORE_STATES] = {
        FURNACE_HMI_UI_STRING_HEALTH_STORE_1, FURNACE_HMI_UI_STRING_HEALTH_STORE_2,
        FURNACE_HMI_UI_STRING_HEALTH_STORE_3, FURNACE_HMI_UI_STRING_HEALTH_STORE_4,
    };
    const uint8_t code = status_known(in) ? in->conditions->store_readiness : 0U;

    if (code >= 1U && code <= STORE_STATES) {
        (void)snprintf(buffer, capacity, "%s", text_of(names[code - 1U]));
    } else if (code == 0U) {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_NOT_KNOWN));
    } else {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_CODE_FORMAT), (unsigned int)code);
    }
}

static void uptime_text(const furnace_hmi_controller_health_t *health, char *buffer, size_t capacity)
{
    const uint64_t minutes = health->uptime_ms / 60000U;

    (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_UPTIME_FORMAT),
                   (unsigned int)(minutes / 60U > UINT32_MAX ? UINT32_MAX : minutes / 60U),
                   (unsigned int)(minutes % 60U));
}

static void service_text(const furnace_hmi_controller_health_t *health, char *buffer, size_t capacity)
{
    if (health->service_valid) {
        (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_SERVICE_FORMAT),
                       (unsigned int)(health->service_s / 3600U));
    } else {
        (void)snprintf(buffer, capacity, "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_SERVICE_UNKNOWN));
    }
}

uint8_t operator_health_rows(operator_health_section_t section, const operator_health_inputs_t *in,
                             operator_health_row_t *rows, uint8_t capacity)
{
    const furnace_hmi_controller_health_t *health = in->health;
    const furnace_hmi_controller_conditions_t *c = in->conditions;
    char value[112];
    uint8_t count = 0U;

    switch (section) {
    case OPERATOR_HEALTH_SENSORS: {
        operator_health_row_t *row = add_row(rows, &count, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT),
                                             measurement_health(in));

        if (row != NULL) {
            (void)snprintf(row->detail, sizeof(row->detail), "%s", measurement_text(in));
        }
        row = add_row(rows, &count, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_WARNING),
                      !status_known(in) ? FURNACE_HMI_HEALTH_UNKNOWN
                      : warning_active(in) ? FURNACE_HMI_HEALTH_WARNING : FURNACE_HMI_HEALTH_OK);
        if (row != NULL) {
            (void)snprintf(row->detail, sizeof(row->detail), "%s",
                           text_of(!status_known(in) ? FURNACE_HMI_UI_STRING_HEALTH_NOT_KNOWN
                                   : warning_active(in) ? FURNACE_HMI_UI_STRING_HEALTH_WARNING_ACTIVE
                                                        : FURNACE_HMI_UI_STRING_HEALTH_WARNING_OFF));
        }
        add_parts(health, sensor_parts, sizeof(sensor_parts), rows, &count, capacity); /* wire 0.18 */
        temperature_text(in, value, sizeof(value));
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_TEMPERATURE, value);
        measurement_faults_text(in, value, sizeof(value));
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_SENSOR_FAULTS, value);
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_EACH_SENSOR,
                 text_of(FURNACE_HMI_UI_STRING_HEALTH_EACH_SENSOR_NOT_REPORTED));
        break;
    }
    case OPERATOR_HEALTH_RUNTIME: {
        add_parts(health, runtime_parts, sizeof(runtime_parts), rows, &count, capacity);
        /* Wire 0.18: the watchdog row carries this start's reset cause, which was a fact before. */
        const furnace_hmi_controller_subsystem_t *watchdog = reported(health, SUBSYSTEM_WATCHDOG);
        char name[48];
        operator_health_row_t *row =
            add_row(rows, &count, capacity, operator_subsystem_name(SUBSYSTEM_WATCHDOG, name, sizeof(name)),
                    watchdog != NULL ? health_known(watchdog->state) : FURNACE_HMI_HEALTH_UNKNOWN);

        if (row != NULL && watchdog != NULL) {
            watchdog_detail(watchdog->detail, health, row->detail, sizeof(row->detail));
        } else if (row != NULL) {
            (void)snprintf(row->detail, sizeof(row->detail), "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_PART_NOT_REPORTED));
        }
        uptime_text(health, value, sizeof(value));
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_UPTIME, value);
        break;
    }
    case OPERATOR_HEALTH_OUTPUTS:
        add_parts(health, output_parts, sizeof(output_parts), rows, &count, capacity);
        break;
    case OPERATOR_HEALTH_COMMUNICATION:
        add_parts(health, communication_parts, sizeof(communication_parts), rows, &count, capacity);
        if (health->uart_available) {
            (void)snprintf(value, sizeof(value), text_of(FURNACE_HMI_UI_STRING_HEALTH_UART_FORMAT),
                           (unsigned int)health->uart_rx_dropped, (unsigned int)health->uart_tx_dropped,
                           (unsigned int)health->uart_line_errors);
        }
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_UART,
                 health->uart_available ? value : text_of(FURNACE_HMI_UI_STRING_HEALTH_PART_NOT_REPORTED));
        connection_text(in, value, sizeof(value));
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_CONNECTION, value);
        if (c != NULL) {
            (void)snprintf(value, sizeof(value), text_of(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_ERRORS_FORMAT),
                           (unsigned int)c->frames_dropped, (unsigned int)c->frames_ignored,
                           (unsigned int)c->event_gaps, (unsigned int)c->snapshots_incomplete);
        } else {
            (void)snprintf(value, sizeof(value), "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_NOT_KNOWN));
        }
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_ERRORS, value);
        (void)snprintf(value, sizeof(value), text_of(FURNACE_HMI_UI_STRING_HEALTH_COUNT_FORMAT),
                       (unsigned int)health->retries);
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_REPEATED, value);
        break;
    case OPERATOR_HEALTH_STORAGE:
        add_parts(health, storage_parts, sizeof(storage_parts), rows, &count, capacity);
        store_text(in, value, sizeof(value));
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_STORE, value);
        recording_text(in, FURNACE_HMI_RECORDING_STREAM_TRACE, value, sizeof(value));
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TRACE, value);
        recording_text(in, FURNACE_HMI_RECORDING_STREAM_HEALTH, value, sizeof(value));
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_HEALTH, value);
        break;
    case OPERATOR_HEALTH_MAINTENANCE:
        service_text(health, value, sizeof(value));
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_SERVICE, value);
        (void)snprintf(value, sizeof(value), text_of(FURNACE_HMI_UI_STRING_HEALTH_COUNT_FORMAT),
                       (unsigned int)health->boot_count);
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_STARTS, value);
        add_fact(rows, &count, capacity, FURNACE_HMI_UI_STRING_HEALTH_SERVICE_INTERVAL,
                 text_of(FURNACE_HMI_UI_STRING_HEALTH_SERVICE_INTERVAL_NOT_REPORTED));
        break;
    default:
        break;
    }
    return count;
}

/* The worst part of a section, named; "+n more" when others share its state. */
static void worst_part(const operator_health_row_t *rows, uint8_t count, operator_health_summary_t *summary)
{
    uint8_t worst = FURNACE_HMI_HEALTH_OK;
    uint8_t first = 0U;
    unsigned int same = 0U;
    bool any = false;

    for (uint8_t i = 0U; i < count; ++i) {
        if (rows[i].state == OPERATOR_HEALTH_FACT) {
            continue;
        }
        if (!any || health_rank(rows[i].state) > health_rank(worst)) {
            worst = rows[i].state;
            first = i;
            same = 1U;
        } else if (health_rank(rows[i].state) == health_rank(worst)) {
            ++same;
        }
        any = true;
    }
    summary->state = any ? worst : FURNACE_HMI_HEALTH_UNKNOWN;
    (void)snprintf(summary->state_text, sizeof(summary->state_text), "%s", operator_health_state_text(summary->state));
    if (any && worst == FURNACE_HMI_HEALTH_OK && same > 1U) {
        (void)snprintf(summary->line, sizeof(summary->line), "%s", text_of(FURNACE_HMI_UI_STRING_HEALTH_ALL_OK));
    } else if (any && same > 1U) {
        (void)snprintf(summary->line, sizeof(summary->line), text_of(FURNACE_HMI_UI_STRING_HEALTH_PART_MORE_FORMAT),
                       rows[first].name, operator_health_state_text(worst), same - 1U);
    } else if (any) {
        (void)snprintf(summary->line, sizeof(summary->line), text_of(FURNACE_HMI_UI_STRING_HEALTH_PART_FORMAT),
                       rows[first].name, operator_health_state_text(worst));
    }
}

/* The fact row named `name`'s value, "name: value". */
static void fact_line(const operator_health_row_t *rows, uint8_t count, furnace_hmi_ui_string_id_t name,
                      char *buffer, size_t capacity)
{
    for (uint8_t i = 0U; i < count; ++i) {
        if (strcmp(rows[i].name, text_of(name)) == 0) {
            (void)snprintf(buffer, capacity, text_of(FURNACE_HMI_UI_STRING_HEALTH_PART_FORMAT), rows[i].name,
                           rows[i].detail);
            return;
        }
    }
}

void operator_health_summary(operator_health_section_t section, const operator_health_inputs_t *in,
                             operator_health_summary_t *summary)
{
    operator_health_row_t rows[OPERATOR_HEALTH_ROWS];
    const uint8_t count = operator_health_rows(section, in, rows, OPERATOR_HEALTH_ROWS);
    char value[112];

    (void)memset(summary, 0, sizeof(*summary));
    switch (section) {
    case OPERATOR_HEALTH_SENSORS: {
        /* The measurement, unless the controller's sensor channels are worse (a trip under a qualified
         * measurement): a card is never better than a part it holds (wire 0.18). */
        const furnace_hmi_controller_subsystem_t *channels = reported(in->health, SUBSYSTEM_SENSORS);
        const uint8_t channels_state = channels != NULL ? health_known(channels->state) : FURNACE_HMI_HEALTH_UNKNOWN;
        char name[48];

        summary->state = measurement_health(in);
        (void)snprintf(summary->state_text, sizeof(summary->state_text), "%s",
                       warning_active(in) ? text_of(FURNACE_HMI_UI_STRING_HEALTH_WARNING_ACTIVE) : measurement_text(in));
        if (health_rank(channels_state) > health_rank(summary->state)) {
            summary->state = channels_state;
            (void)snprintf(summary->state_text, sizeof(summary->state_text),
                           text_of(FURNACE_HMI_UI_STRING_HEALTH_PART_FORMAT),
                           operator_subsystem_name(SUBSYSTEM_SENSORS, name, sizeof(name)),
                           operator_health_state_text(channels_state));
        }
        fact_line(rows, count, FURNACE_HMI_UI_STRING_HEALTH_TEMPERATURE, summary->line, sizeof(summary->line));
        fact_line(rows, count, FURNACE_HMI_UI_STRING_HEALTH_SENSOR_FAULTS, summary->caption, sizeof(summary->caption));
        break;
    }
    case OPERATOR_HEALTH_RUNTIME:
        worst_part(rows, count, summary);
        fact_line(rows, count, FURNACE_HMI_UI_STRING_HEALTH_UPTIME, summary->caption, sizeof(summary->caption));
        break;
    case OPERATOR_HEALTH_COMMUNICATION:
        worst_part(rows, count, summary);
        connection_text(in, value, sizeof(value));
        (void)snprintf(summary->caption, sizeof(summary->caption), text_of(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_LINE_FORMAT),
                       value);
        break;
    case OPERATOR_HEALTH_STORAGE:
        worst_part(rows, count, summary);
        fact_line(rows, count, FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TRACE, summary->caption, sizeof(summary->caption));
        break;
    case OPERATOR_HEALTH_MAINTENANCE:
        summary->state = OPERATOR_HEALTH_FACT;
        service_text(in->health, value, sizeof(value));
        (void)snprintf(summary->line, sizeof(summary->line), text_of(FURNACE_HMI_UI_STRING_HEALTH_SERVICE_LINE_FORMAT), value);
        (void)snprintf(summary->caption, sizeof(summary->caption), text_of(FURNACE_HMI_UI_STRING_HEALTH_STARTS_LINE_FORMAT),
                       (unsigned int)in->health->boot_count);
        break;
    case OPERATOR_HEALTH_OUTPUTS:
        worst_part(rows, count, summary);
        break;
    default:
        break;
    }
}
