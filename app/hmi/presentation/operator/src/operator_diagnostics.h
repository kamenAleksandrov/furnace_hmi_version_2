/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Internal to the operator screens: the texts of the controller's history
 * entries and health (Phase 21 M21-7c). No LVGL; codes as the furnace
 * firmware defines them (core/diag, core/run, core/fault, app/runtime).
 */

#ifndef FURNACE_HMI_OPERATOR_DIAGNOSTICS_H
#define FURNACE_HMI_OPERATOR_DIAGNOSTICS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <furnace_hmi/dashboard_model.h>
#include <furnace_hmi/diagnostics_model.h>

/* Device log filters an entry belongs to besides All (plan, M21-7c). */
typedef enum {
    OPERATOR_HISTORY_PROGRAMS = 1,
    OPERATOR_HISTORY_ALARMS,
    OPERATOR_HISTORY_SYSTEM,
} operator_history_group_t;

/* The controller's diagnostic categories and severities (furnace core/diag). */
#define OPERATOR_DIAG_CATEGORY_SYSTEM 1U
#define OPERATOR_DIAG_CATEGORY_DIAG 2U
#define OPERATOR_DIAG_CATEGORY_RUN 3U
#define OPERATOR_DIAG_CATEGORY_FAULT 4U
#define OPERATOR_DIAG_CATEGORY_SENSOR 5U
#define OPERATOR_DIAG_CATEGORY_ACTUATOR 6U
#define OPERATOR_DIAG_CATEGORY_COMM 7U
#define OPERATOR_DIAG_CATEGORY_CONFIG 8U
#define OPERATOR_DIAG_SEVERITY_WARNING 1U
#define OPERATOR_DIAG_SEVERITY_ERROR 2U
#define OPERATOR_DIAG_SEVERITY_COUNT 4U

/* Whether a filter lists an entry: Programs every run entry, Alarms faults, sensing, actuators and
 * anything of severity Error or above (a faulted run is in both, owner 2026-11-20), System the rest. */
bool operator_history_listed(const furnace_hmi_controller_history_entry_t *entry, operator_history_group_t group);

/* The operator's text of an entry; an unknown event is named by its number. */
void operator_history_text(const furnace_hmi_controller_history_entry_t *entry, char *buffer,
                           size_t capacity);

/* A severity's name; an unknown one is named by its number, never as information. */
const char *operator_severity_text(uint8_t severity, char *buffer, size_t capacity);

/* Time since the controller start, "+h:mm:ss". */
void operator_history_since_start(uint64_t mono_ms, char *buffer, size_t capacity);

/* The raw parameters, "type:value" each, for the details. */
void operator_history_parameters(const furnace_hmi_controller_history_entry_t *entry, char *buffer,
                                 size_t capacity);

/* The same controller classification in the live list and event history. */
const char *operator_fault_class(uint32_t code, char *buffer, size_t capacity);

/* A controller fault's name: the catalogue's text for its ID, or its number. */
const char *operator_fault_title(uint8_t fault_id, char *buffer, size_t capacity);

/*
 * WI-H13-c: two entries are the same event in the Summary: the same event ID and subject (a run
 * entry's event code; a fault's ID, source and transition; otherwise the first parameter).
 */
bool operator_history_same_event(const furnace_hmi_controller_history_entry_t *a,
                                 const furnace_hmi_controller_history_entry_t *b);

/* The Summary's text of an event: its entry text without the run it happened in. */
void operator_history_event_text(const furnace_hmi_controller_history_entry_t *entry, char *buffer,
                                 size_t capacity);

/*
 * A fault entry (event 12): true and its decoded details, with whether it is a current fault in faults[].
 * faults_usable: the list is current and up to date; complete: it holds every entry the controller lists.
 * A fault not found in an unusable or partial list is "not known", never "not current" (review 1).
 */
bool operator_fault_entry_detail(const furnace_hmi_controller_history_entry_t *entry, bool faults_usable,
                                 bool complete, const furnace_hmi_fault_entry_t *faults, uint8_t fault_count,
                                 char *buffer, size_t capacity);

/* A health subsystem's name, and the summary of its detail. */
const char *operator_subsystem_name(uint8_t subsystem, char *buffer, size_t capacity);
void operator_subsystem_detail(const furnace_hmi_controller_subsystem_t *subsystem, char *buffer,
                               size_t capacity);

/* ---- WI-H13-c2: the health dashboard ------------------------------------------------------- */

/*
 * The dashboard's sections, in the owner's order (2026-12-01); Outputs (the heater outputs and
 * the fan, wire 0.18, furnace WI-J12) takes the grid's free sixth place.
 */
typedef enum {
    OPERATOR_HEALTH_SENSORS = 0,
    OPERATOR_HEALTH_RUNTIME,
    OPERATOR_HEALTH_COMMUNICATION,
    OPERATOR_HEALTH_STORAGE,
    OPERATOR_HEALTH_MAINTENANCE,
    OPERATOR_HEALTH_OUTPUTS,
    OPERATOR_HEALTH_SECTIONS,
} operator_health_section_t;

/* A row or a section without a health state: a fact. */
#define OPERATOR_HEALTH_FACT 0xFFU
/* The most rows one section has (Runtime: seven parts, the watchdog with the reset cause, and the uptime). */
#define OPERATOR_HEALTH_ROWS 8U

/* What the dashboard is built from; every pointer but health may be NULL (then "not known"). */
typedef struct {
    const furnace_hmi_controller_health_t *health;
    const furnace_hmi_controller_conditions_t *conditions;
    const furnace_hmi_controller_recording_t *recording;
    const furnace_hmi_dashboard_state_t *state;
} operator_health_inputs_t;

/* One part of a section: a reported subsystem with its state, or a fact (OPERATOR_HEALTH_FACT). */
typedef struct {
    char name[48];
    char detail[112];
    uint8_t state;
} operator_health_row_t;

/* A section as its card shows it: its state, the state's text, and two lines. */
typedef struct {
    uint8_t state;
    char state_text[48];
    char line[112];
    char caption[112];
} operator_health_summary_t;

/*
 * A section's parts in order. A subsystem the controller did not report is UNKNOWN, "Not
 * reported", never OK (DIAG-09). Returns the row count (at most capacity).
 */
uint8_t operator_health_rows(operator_health_section_t section, const operator_health_inputs_t *inputs,
                             operator_health_row_t *rows, uint8_t capacity);

/*
 * A section's card. Runtime, Communication and Storage take their worst part, ranked FAULT,
 * WARNING, UNKNOWN, OK as the controller ranks its overall state, and name it; Sensors the
 * controller's measurement state (QUALIFIED OK; UNQUALIFIED and STALE WARNING; INVALID and
 * QUALIFICATION_FAILED FAULT; startup qualification and not known UNKNOWN); Maintenance is facts.
 */
void operator_health_summary(operator_health_section_t section, const operator_health_inputs_t *inputs,
                             operator_health_summary_t *summary);

/* A health state's text; an unknown code reads as unknown, never as OK. */
const char *operator_health_state_text(uint8_t state);

#endif /* FURNACE_HMI_OPERATOR_DIAGNOSTICS_H */
