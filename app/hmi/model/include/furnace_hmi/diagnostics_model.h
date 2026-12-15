/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_DIAGNOSTICS_MODEL_H
#define FURNACE_HMI_DIAGNOSTICS_MODEL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The controller's health and event history as the HMI read them (Phase 21
 * M21-7c; ADR-0020; controller interface "Diagnostics"). Plain data
 * (ADR-0003) shared by the client, which fills it, and the presentation, which
 * shows it; codes and units as received.
 */

/** Subsystems in one HEALTH report (controller interface: at most 16). */
#define FURNACE_HMI_CONTROLLER_HEALTH_SUBSYSTEMS 16U /* 16 since wire 0.18 (furnace WI-J12) */
/** The controller's persistent logs: CRITICAL 1, GENERAL 2, AUDIT 3. */
#define FURNACE_HMI_CONTROLLER_HISTORY_LOGS 3U
/** The newest entries read from each log; provisional HMI value (plan, M21-7c). */
#define FURNACE_HMI_CONTROLLER_HISTORY_PER_LOG 40U
#define FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY \
    (FURNACE_HMI_CONTROLLER_HISTORY_LOGS * FURNACE_HMI_CONTROLLER_HISTORY_PER_LOG)
/** Typed parameters of one entry (DIAG-10). */
#define FURNACE_HMI_CONTROLLER_EVENT_PARAMS 8U

/** Health states (overall and per subsystem), as received. */
typedef enum {
    FURNACE_HMI_HEALTH_UNKNOWN = 0,
    FURNACE_HMI_HEALTH_OK = 1,
    FURNACE_HMI_HEALTH_WARNING = 2,
    FURNACE_HMI_HEALTH_FAULT = 3,
} furnace_hmi_health_state_t;

typedef struct {
    uint8_t subsystem;
    uint8_t state;
    uint32_t detail;
} furnace_hmi_controller_subsystem_t;

/** The newest HEALTH report of this controller session. */
typedef struct {
    /** A report of the current controller session was received. */
    bool valid;
    /**
     * The report is up to date: the link is current and a report came within
     * two health intervals. Otherwise it is the last one known, shown as stale
     * (ADR-0020: the controller keeps recording meanwhile).
     */
    bool current;
    uint64_t uptime_ms;
    uint32_t boot_count;
    uint8_t overall;
    bool reset_cause_known;
    uint32_t reset_cause;
    /** Controller UART support counts since boot. Independent of LINK and display counters. */
    bool uart_available;
    uint32_t uart_rx_dropped;
    uint32_t uart_tx_dropped;
    uint32_t uart_line_errors;
    uint8_t subsystem_count;
    furnace_hmi_controller_subsystem_t subsystems[FURNACE_HMI_CONTROLLER_HEALTH_SUBSYSTEMS];
    uint8_t faults_active;
    uint8_t faults_latched;
    uint8_t faults_unacknowledged;
    uint32_t service_s;
    bool service_valid;
    /** Requests asked again after no answer; saturating. */
    uint32_t retries;
} furnace_hmi_controller_health_t;

/** One history entry, as stored by the controller. */
typedef struct {
    uint32_t log_sequence;
    uint32_t boot_id;
    uint64_t mono_ms;
    int64_t wall_ms;
    uint16_t event_id;
    /** The log it came from: 1 critical, 2 general, 3 audit. */
    uint8_t log;
    uint8_t wall_state;
    uint8_t severity;
    uint8_t category;
    uint8_t param_count;
    uint8_t param_types[FURNACE_HMI_CONTROLLER_EVENT_PARAMS];
    uint32_t param_values[FURNACE_HMI_CONTROLLER_EVENT_PARAMS];
} furnace_hmi_controller_history_entry_t;

/** How the reading of one log ended. */
typedef enum {
    FURNACE_HMI_HISTORY_LOG_NOT_READ = 0,
    /** Read: the newest entries, or every entry the log holds. */
    FURNACE_HMI_HISTORY_LOG_READ,
    /** The controller has no persistent log in this start (UNAVAILABLE). */
    FURNACE_HMI_HISTORY_LOG_UNAVAILABLE,
    /** A page failed (READ_FAILED or a refused filter): what came before it is kept. */
    FURNACE_HMI_HISTORY_LOG_FAILED,
} furnace_hmi_history_log_state_t;

typedef struct {
    uint8_t state;
    uint32_t first_retained;
    uint32_t next_sequence;
    /** Entries evicted while the log was read: they are missing. */
    uint32_t evicted;
    /** The log held more than was read; older entries of every log are left out. */
    bool truncated;
} furnace_hmi_controller_history_log_t;

/**
 * What the controller is asked to search for (WI-H13-c; controller interface "Diagnostics",
 * EVENT_HISTORY_REQUEST). All zero is the whole history. Categories are not asked: the Device
 * log's groups are judged by the screens.
 */
typedef struct {
    /** Entries of this severity or above (0 every entry). */
    uint8_t min_severity;
    /** One controller start (boot identity); 0 every start. */
    uint32_t boot_id;
    /** A monotonic range within boot_id, both ends included; both 0 the whole start. */
    uint64_t from_ms;
    uint64_t to_ms;
} furnace_hmi_history_filter_t;

/** Where the history stands. */
typedef enum {
    /** Nothing read in this controller session. */
    FURNACE_HMI_HISTORY_NONE = 0,
    /** A read ended: entries and per-log states are its result. */
    FURNACE_HMI_HISTORY_READ,
} furnace_hmi_history_state_t;

/**
 * The newest complete read of the controller's logs, merged newest first. It
 * stays until the next read ends; a new controller session discards it.
 */
typedef struct {
    uint8_t state;
    /** A read is in progress; the entries are still the previous read's. */
    bool reading;
    /** The latest read was stopped by the link; the entries are an older read's. */
    bool interrupted;
    /** The filter the entries were read with (WI-H13-c). */
    furnace_hmi_history_filter_t filter;
    furnace_hmi_controller_history_log_t logs[FURNACE_HMI_CONTROLLER_HISTORY_LOGS];
    uint16_t count;
    furnace_hmi_controller_history_entry_t entries[FURNACE_HMI_CONTROLLER_HISTORY_CAPACITY];
    /** Pages asked again after no answer or BUSY; saturating. */
    uint32_t retries;
} furnace_hmi_controller_history_t;

/* ---- recording settings (WI-H13; controller interface "Recording configuration") ---------- */

/** Streams one DIAG_CONFIG holds at most (controller interface; 8 since the wire 0.18 amendment). */
#define FURNACE_HMI_CONTROLLER_RECORDING_STREAMS 8U
/** The controller's streams: the event stream is always on and never adjustable. */
#define FURNACE_HMI_RECORDING_STREAM_EVENTS 0U
#define FURNACE_HMI_RECORDING_STREAM_TRACE 1U
#define FURNACE_HMI_RECORDING_STREAM_HEALTH 2U
/* Furnace WI-J12-b (DIAG-08): the grouped telemetry streams. */
#define FURNACE_HMI_RECORDING_STREAM_TEMPERATURES 3U
#define FURNACE_HMI_RECORDING_STREAM_OUTPUTS 4U
#define FURNACE_HMI_RECORDING_STREAM_PROGRESS 5U
#define FURNACE_HMI_RECORDING_STREAM_LINK_STATS 6U
#define FURNACE_HMI_RECORDING_STREAM_RUNTIME_STATS 7U

/** One telemetry stream's recording in effect and its engineering bounds, as received. */
typedef struct {
    uint8_t stream;
    bool enabled;
    /** The engineering configuration lets an operator change it (SD-23). */
    bool operator_adjustable;
    uint32_t interval_ms;
    /** The engineering bounds of interval_ms, inclusive. */
    uint32_t min_ms;
    uint32_t max_ms;
} furnace_hmi_controller_recording_stream_t;

/**
 * The controller's recording settings (DIAG_CONFIG), read on request. A change's result gives a
 * stream's settings afterwards and replaces them here at once (see the client).
 */
typedef struct {
    /** A DIAG_CONFIG of this controller session was received. */
    bool valid;
    /** A read is in progress; the streams are still the previous read's. */
    bool reading;
    uint8_t count;
    furnace_hmi_controller_recording_stream_t streams[FURNACE_HMI_CONTROLLER_RECORDING_STREAMS];
    /** Reads asked again after no answer; saturating. */
    uint32_t retries;
} furnace_hmi_controller_recording_t;

/* ---- run records (WI-H13; controller interface "Run records") ------------------------------- */

/** Summaries the HMI lists at most; the controller keeps 4 (PLACEHOLDER). Provisional HMI value. */
#define FURNACE_HMI_CONTROLLER_RUN_RECORDS 8U
/** Stages of one record: every stage a program can have. */
#define FURNACE_HMI_CONTROLLER_RUN_STAGES 18U
/** Trace points of one record; the controller's trace size (256, PLACEHOLDER; SD-24). */
#define FURNACE_HMI_CONTROLLER_TRACE_POINTS 256U
/** A trace value without a valid sample. */
#define FURNACE_HMI_TRACE_NO_VALUE INT16_MIN
/** A record's state: executing, outcome known with the final cooling running, closed. */
#define FURNACE_HMI_RUN_RECORD_ACTIVE 1U
#define FURNACE_HMI_RUN_RECORD_ENDED 2U
#define FURNACE_HMI_RUN_RECORD_CLOSED 3U
/** The outcome of a run cut by a restart: never resumed (SD-14). */
#define FURNACE_HMI_RUN_OUTCOME_INTERRUPTED_BY_RESTART 9U

/** A stored run record's summary, as RUN_RECORD gives it; codes as received. */
typedef struct {
    uint32_t sequence;
    uint8_t state;
    uint32_t run_id;
    uint8_t session_kind;
    uint32_t program_id;
    uint32_t program_revision;
    /** As it ran, UTF-8, NUL-terminated; empty for Manual. */
    char program_name[125];
    uint8_t starting_stage;
    uint8_t stage_count;
    uint8_t stage_index;
    int32_t start_temperature;
    uint32_t start_boot;
    uint32_t update_boot;
    bool start_wall_known;
    int64_t start_wall_ms;
    bool update_wall_known;
    int64_t update_wall_ms;
    uint64_t run_elapsed_ms;
    uint64_t running_ms;
    uint64_t paused_ms;
    uint64_t accepted_ms;
    uint8_t outcome;
    uint8_t termination;
    uint32_t review_flags;
    uint32_t pause_reasons;
    uint8_t cooling;
    bool cooling_interrupted;
    uint64_t cooling_ms;
    uint32_t trace_interval_ms;
    uint16_t trace_count;
} furnace_hmi_controller_run_summary_t;

/** One stage's execution record (PROF-16), as RUN_STAGES gives it; times after the Start. */
typedef struct {
    uint8_t result;
    uint8_t kind;
    uint32_t entered_ms;
    uint32_t finished_ms;
    uint32_t nominal_ms;
    int32_t origin;
    int32_t target;
    int32_t entry;
    uint32_t credited_ms;
    uint32_t interrupted_ms;
    uint16_t interruption_count;
    uint32_t excursion_ms;
    uint32_t paused_ms;
    uint32_t holdback_ms;
    uint16_t holdback_count;
    int32_t max_lag;
    int32_t max_overshoot;
    int32_t max_deviation;
    uint32_t approach_end_ms;
    uint32_t undershoot_ms;
    uint32_t decision_wait_ms;
    uint16_t decision_count;
} furnace_hmi_controller_run_stage_t;

/** One trace point: lowest and highest valid temperature in its interval, setpoint at its end. */
typedef struct {
    int16_t low;
    int16_t high;
    int16_t setpoint;
} furnace_hmi_controller_trace_point_t;

/** How a run-record read ended. */
typedef enum {
    /** Nothing read in this controller session. */
    FURNACE_HMI_RUN_READ_NONE = 0,
    FURNACE_HMI_RUN_READ_DONE,
    /** NOT_FOUND: no such record (any longer). */
    FURNACE_HMI_RUN_READ_NOT_FOUND,
    /** UNAVAILABLE: the controller keeps no run records in this start. */
    FURNACE_HMI_RUN_READ_UNAVAILABLE,
    /** READ_FAILED, no answer after every attempt, or never consistent. */
    FURNACE_HMI_RUN_READ_FAILED,
} furnace_hmi_run_read_state_t;

/** The listing: the stored records' summaries, newest first. Kept until the next read ends. */
typedef struct {
    uint8_t state;
    /** A read is in progress; the summaries are still the previous read's. */
    bool reading;
    /** The latest read was stopped by the link; the summaries are an older read's. */
    bool interrupted;
    /** Records the controller held at the read; more than count when above the HMI's bound. */
    uint8_t stored;
    uint8_t count;
    furnace_hmi_controller_run_summary_t summaries[FURNACE_HMI_CONTROLLER_RUN_RECORDS];
    /** Requests asked again after no answer, BUSY or a shifted listing; saturating. */
    uint32_t retries;
} furnace_hmi_controller_run_records_t;

/** One opened record: its summary from the listing, its stages and its trace. */
typedef struct {
    uint8_t state;
    /** A read is in progress; nothing below is complete until it ends. */
    bool reading;
    bool interrupted;
    furnace_hmi_controller_run_summary_t summary;
    uint8_t stage_count;
    furnace_hmi_controller_run_stage_t stages[FURNACE_HMI_CONTROLLER_RUN_STAGES];
    /** The trace as read: point i covers i * trace_interval_ms after the Start. */
    uint32_t trace_interval_ms;
    uint16_t trace_count;
    furnace_hmi_controller_trace_point_t trace[FURNACE_HMI_CONTROLLER_TRACE_POINTS];
} furnace_hmi_controller_run_record_t;

/* ---- the health dashboard (WI-H13-c2) ------------------------------------------------------- */

/**
 * What Device > Health shows beside the HEALTH report: the controller's measurement and storage
 * from its newest STATUS, and this display's own link. The link is the HMI's view and is shown
 * apart from the controller's health, never merged into it (ADR-0020). Codes as received.
 */
typedef struct {
    /** A STATUS of the current controller session was received; otherwise the next five are 0. */
    bool status_known;
    /** SENS-08: QUALIFIED 1, UNQUALIFIED 2, STALE 3, INVALID 4, STARTUP_PENDING 5, QUALIFICATION_FAILED 6. */
    uint8_t measurement_state;
    /** What the start found in storage: NONE 0, OK 1, DAMAGED 2, WRITE_FAILED 3. */
    uint8_t storage;
    bool log_persistent;
    /** FAULT-12: NOT_REQUESTED 1, PREPARING 2, READY 3, FAILED 4. */
    uint8_t store_readiness;
    /** The controller's measurement warning (SENS-08): it outlasts a qualified measurement until recovery. */
    bool warning_active;
    /** This display's link: its availability of the controller's state (furnace_hmi_state_availability_t). */
    uint8_t link;
    /** The controller's protocol version, from its HELLO_ACK. */
    bool protocol_known;
    uint8_t protocol_major;
    uint8_t protocol_minor;
    /** This display's link counters since it started; saturating. */
    uint32_t frames_dropped;
    uint32_t frames_ignored;
    uint32_t event_gaps;
    uint32_t snapshots_incomplete;
    uint32_t write_shortfalls;
} furnace_hmi_controller_conditions_t;

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_DIAGNOSTICS_MODEL_H */
