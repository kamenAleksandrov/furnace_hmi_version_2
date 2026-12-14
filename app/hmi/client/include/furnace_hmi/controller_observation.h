/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_CONTROLLER_OBSERVATION_H
#define FURNACE_HMI_CONTROLLER_OBSERVATION_H

#include <stdbool.h>
#include <stdint.h>

#include <furnace_hmi/controller_command.h>
#include <furnace_hmi/dashboard_model.h>
#include <furnace_hmi/hmi_state_availability.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FURNACE_HMI_CONTROLLER_SESSION_ID_SIZE 16U
#define FURNACE_HMI_CONTROLLER_MODEL_ID_CAPACITY 32U
/* FURNACE_HMI_CONTROLLER_PROGRAM_NAME_CAPACITY: controller_command.h. */
/** The controller's fault table holds up to 27 entries (controller interface, FAULT_LIST). */
#define FURNACE_HMI_CONTROLLER_MAX_FAULTS 27U
/** status_age_ms before the first STATUS. */
#define FURNACE_HMI_CONTROLLER_AGE_NONE UINT32_MAX

/** The controller's `measured` validity codes (wire format §4); 0 is never valid. */
#define FURNACE_HMI_CONTROLLER_MEASURED_VALID 1U
#define FURNACE_HMI_CONTROLLER_MEASURED_STALE 2U
#define FURNACE_HMI_CONTROLLER_MEASURED_UNAVAILABLE 3U

/** Where the client stands with the controller. */
typedef enum {
    /** No accepted HELLO yet: HELLO is being sent. */
    FURNACE_HMI_LINK_CONNECTING = 0,
    /** The controller refused this protocol version. */
    FURNACE_HMI_LINK_INCOMPATIBLE,
    /** Connected; capabilities and snapshot not yet complete. */
    FURNACE_HMI_LINK_SYNCHRONIZING,
    /** Synchronized, and the newest STATUS is within the controller's link_silence_ms. */
    FURNACE_HMI_LINK_CONNECTED,
    /** Was connected; STATUS is overdue. HELLO is being sent again. */
    FURNACE_HMI_LINK_SILENT,
    FURNACE_HMI_LINK_COUNT,
} furnace_hmi_link_state_t;

/** Lifecycle of the client's one request, SNAPSHOT_REQUEST (PROTO-001). */
typedef enum {
    FURNACE_HMI_REQUEST_NONE = 0,
    FURNACE_HMI_REQUEST_PENDING,
    /** Answered with SNAPSHOT_END carrying its request ID. */
    FURNACE_HMI_REQUEST_COMPLETED,
    /** Answered with COMMAND_REJECTED; reject_reason holds the controller's code. */
    FURNACE_HMI_REQUEST_REJECTED,
    /** The controller session changed while it was pending: no result will come. */
    FURNACE_HMI_REQUEST_UNRESOLVED,
    FURNACE_HMI_REQUEST_COUNT,
} furnace_hmi_request_state_t;

/** One fault entry of the controller's FAULT_LIST; codes as the controller sends them. */
typedef struct {
    uint8_t fault_id;
    uint8_t source;
    uint8_t fault_class;
    bool condition_active;
    bool latched;
    bool acknowledged;
    /** Recovery eligibility (controller interface: Fault management), as received. */
    uint8_t recovery;
    /** QUALITY 1, EQUIPMENT 2, SAFETY 3, OPERATIONAL 4; 0 none. */
    uint8_t category;
    /** The policy permits a Continue; this occurrence was continued. */
    bool continuable;
    bool continued;
    /** Wire 0.17 (WI-F03): a Continue's run-wide cover releases this entry's repeats now. */
    bool covered;
    /** Repeats a cover released, and cover budgets used up, since the entry exists. */
    uint32_t covered_repeats;
    uint32_t cover_exhaustions;
    /** WI-H13-c: the entry's occurrences, as the controller counts them. */
    uint32_t occurrences;
} furnace_hmi_controller_fault_t;

/** Warning codes of one START_PROPOSAL (wire format). */
#define FURNACE_HMI_CONTROLLER_MAX_PROPOSAL_WARNINGS 8U

/** Where the program Start's proposal stands (M21-7a). */
typedef enum {
    FURNACE_HMI_PROPOSAL_NONE = 0,
    /** A proposal awaits Confirm or Cancel; its fields are the newest revision. */
    FURNACE_HMI_PROPOSAL_OPEN,
    /** START_PROPOSAL_INVALIDATED, or STATUS showed it invalidated: invalidation_reason says why. */
    FURNACE_HMI_PROPOSAL_INVALIDATED,
    /** START_CANCELLED, or STATUS showed it cancelled. */
    FURNACE_HMI_PROPOSAL_CANCELLED,
    /** START_ACCEPTED, or STATUS showed it consumed: the run started. */
    FURNACE_HMI_PROPOSAL_ACCEPTED,
    /** A newer transaction or another controller session: it can no longer be confirmed. */
    FURNACE_HMI_PROPOSAL_ENDED,
    FURNACE_HMI_PROPOSAL_COUNT,
} furnace_hmi_proposal_state_t;

/** A stage a proposed Start would skip (START_PROPOSAL skipped_stages). */
typedef struct {
    uint8_t index;
    uint8_t kind;
    int32_t target_decicelsius;
    uint32_t hold_minutes;
} furnace_hmi_controller_skipped_stage_t;

/**
 * The controller's proposal for a program Start, with the program the Start
 * named; codes as received. Only the controller's answer to the operator's
 * START_REQUEST opens one.
 */
typedef struct {
    furnace_hmi_proposal_state_t state;
    uint32_t transaction_id;
    uint32_t proposal_revision;
    uint32_t program_id;
    uint32_t program_revision;
    int32_t measured_decicelsius;
    uint8_t measured_validity;
    uint8_t proposed_stage;
    uint8_t skipped_count;
    furnace_hmi_controller_skipped_stage_t skipped[FURNACE_HMI_CONTROLLER_MAX_STAGES];
    uint32_t remaining_curing_s;
    bool duration_ack_required;
    uint32_t recommended_s;
    uint32_t maximum_s;
    uint8_t warnings_count;
    uint8_t warnings[FURNACE_HMI_CONTROLLER_MAX_PROPOSAL_WARNINGS];
    /** INVALIDATED: the controller's reason. */
    uint8_t invalidation_reason;
} furnace_hmi_controller_start_proposal_t;

/**
 * What the HMI knows of the controller, as plain data (ADR-0003: no codec
 * structure). Every value comes from a controller frame, and controller codes
 * are kept as received; their meaning is the controller interface's. Values
 * belong to the controller session in session_id and are discarded when it
 * changes (PROTO-008).
 */
typedef struct {
    furnace_hmi_link_state_t link;
    /** Local only. Advances whenever a connected interval ends, even for the same peer. */
    uint32_t start_generation;
    /** CURRENT only when the link is CONNECTED; STALE when kept data is overdue. */
    furnace_hmi_state_availability_t availability;
    /** Milliseconds since the newest STATUS; FURNACE_HMI_CONTROLLER_AGE_NONE before one. */
    uint32_t status_age_ms;
    uint32_t client_session_id;

    /* Identity, from HELLO_ACK. */
    bool identity_known;
    uint8_t session_id[FURNACE_HMI_CONTROLLER_SESSION_ID_SIZE];
    uint32_t firmware_id;
    uint32_t boot_count;
    /** The controller's protocol version, from the HELLO_ACK header (also when refused). */
    bool controller_version_known;
    uint8_t controller_proto_major;
    uint8_t controller_proto_minor;
    /** The HELLO_ACK result code of the last answer. */
    uint8_t hello_result;
    /** Controller session changes seen since the client started. */
    uint32_t controller_session_changes;

    /* CAPABILITIES of this session. */
    bool capabilities_valid;
    char model_id[FURNACE_HMI_CONTROLLER_MODEL_ID_CAPACITY + 1U];
    bool configured;
    uint8_t config_state;
    uint32_t config_revision;
    uint32_t profile_revision;
    uint32_t status_interval_ms;
    uint32_t heartbeat_interval_ms;
    uint32_t link_silence_ms;
    /** The longest Manual session; a Manual Start asks for it (owner 2026-11-11). */
    uint32_t manual_max_minutes;
    /**
     * The program limits of this furnace model (M21-7d; controller interface,
     * Capabilities): 0 without a configuration, never an HMI default. The
     * editors take them and never raise one; the controller validates anyway.
     */
    uint8_t max_stages;
    /** Bit n for stage kind n (HEATING 1, HOLD 2). */
    uint32_t stage_kinds;
    int32_t target_min_decicelsius;
    int32_t target_max_decicelsius;
    int32_t rate_min_decicelsius_per_min;
    int32_t rate_max_decicelsius_per_min;
    uint32_t curing_max_minutes;
    /** The advisory duration a longer program is acknowledged against (0 none). */
    uint32_t recommended_curing_minutes;
    /** The settable range of the planning reference. */
    int32_t planning_reference_min_decicelsius;
    int32_t planning_reference_max_decicelsius;
    uint8_t name_max_code_points;
    uint8_t name_max_bytes;
    uint8_t library_capacity;

    /* SETTINGS of this session (the snapshot's, then each SETTING_RESULT's value in effect). */
    bool settings_valid;
    /** NONE 0, DEFAULT 1, STORED 2, REJECTED 3 (controller interface, Settings). */
    uint8_t settings_state;
    /** The planning reference: the assumed start of a program's estimate (PROG-12). */
    int32_t planning_reference_decicelsius;

    /* The newest STATUS of this session. */
    bool status_valid;
    uint32_t status_sequence;
    int32_t temperature_decicelsius;
    uint8_t temperature_validity;
    uint32_t temperature_age_ms;
    uint8_t measurement_state;
    uint32_t measurement_qualified_s;
    uint8_t operating_mode;
    uint8_t restrictions_count;
    uint8_t run_state;
    uint8_t session_kind;
    uint32_t run_id;
    uint32_t program_id;
    uint32_t program_revision;
    uint8_t stage_index;
    uint8_t stage_count;
    uint8_t stage_kind;
    furnace_hmi_hold_progress_t hold;
    furnace_hmi_ramp_progress_t ramp;
    furnace_hmi_program_timing_t timing;
    char program_name[FURNACE_HMI_CONTROLLER_PROGRAM_NAME_CAPACITY + 1U];
    uint32_t run_elapsed_s;
    /** The final cooling: NONE 0, ACTIVE 1, COMPLETE 2, ENDED 3 (controller interface). */
    uint8_t cooling;
    uint32_t cooling_s;
    /** A Manual session: the requested target and rate, and the session time left. */
    int32_t manual_target_decicelsius;
    int32_t manual_rate_decicelsius_per_min;
    uint32_t manual_remaining_s;
    /** AWAITING_DECISION: the time left to decide. */
    uint32_t decision_remaining_s;
    /**
     * Wire 0.17 (WI-E15): a measurement-loss pause's operator-assistance time
     * left before the run ends latched; 0 when none counts.
     */
    uint32_t assistance_remaining_s;
    /** Wire 0.17 (WI-F03): covered repeats of this session and of the previous one. */
    uint32_t covered_repeats;
    uint32_t previous_covered_repeats;
    bool setpoint_valid;
    int32_t setpoint_decicelsius;
    bool heating_requested;
    bool heating_inhibited;
    uint8_t latched_class;
    uint32_t inhibit_ids;
    /** Inhibiting quality faults a Continue may release (bit per fault ID). */
    uint32_t continuable_ids;
    bool resume_allowed;
    uint8_t unacknowledged_faults;
    bool session_fresh;
    uint8_t store_readiness;
    /** What the start found in storage (NONE 0, OK 1, DAMAGED 2, WRITE_FAILED 3) and whether the logs persist (WI-H13-c2). */
    uint8_t storage;
    bool log_persistent;
    bool execution_active;
    bool heating_authorized;
    /** The controller's lifecycle decides navigation, never a local flag (interface: Lifecycle). */
    bool navigation_permitted;
    /** Operator settings may change (false while execution is active; M21-7d). */
    bool settings_changes_permitted;
    /**
     * The controller's wall clock (M21-7e, interface "Clock"), UTC: from STATUS, or from a
     * CLOCK_RESULT until a STATUS newer than that result arrives. clock_valid: this session
     * has reported it (its state may still be UNKNOWN). wall_ms was the controller's time at
     * clock_at_ms, the client's monotonic time when the reading arrived: a display advances
     * it from there, a record never does.
     */
    bool clock_valid;
    uint8_t wall_state;
    int64_t wall_ms;
    uint32_t clock_at_ms;
    uint8_t fan_feedback;
    uint8_t door_state;
    bool emergency_active;
    /** The controller's measurement warning; it stays until operator recovery, also after a restart (SENS-08). */
    bool warning_active;
    /** The library's revision in the newest STATUS or SNAPSHOT_END (the mirror follows it). */
    uint32_t library_revision;

    /* The program Start's proposal (M21-7a). */
    furnace_hmi_controller_start_proposal_t start_proposal;
    /**
     * The controller's start transaction as the newest STATUS shows it, codes
     * as received: also one whose proposal this client never received, so it
     * can be shown and cancelled (review M2).
     */
    uint32_t start_transaction_id;
    uint32_t start_proposal_revision;
    uint8_t start_state;
    uint8_t start_invalidation_reason;

    /* FAULT_LIST of the newest complete snapshot. */
    bool faults_valid;
    /** A fault changed, or a snapshot was lost or incomplete: the list is being asked for again. */
    bool faults_outdated;
    uint8_t fault_count;
    furnace_hmi_controller_fault_t faults[FURNACE_HMI_CONTROLLER_MAX_FAULTS];

    /* Event sequences: the newest applied RUN_EVENT and FAULT_EVENT. */
    uint32_t run_event_sequence;
    uint32_t fault_event_sequence;

    /* The snapshot request. */
    furnace_hmi_request_state_t snapshot_request;
    uint32_t snapshot_request_id;
    uint8_t snapshot_reject_reason;

    /* Operator commands (M21-5): the latest ordinary command, and the latest Stop. */
    furnace_hmi_command_outcome_t command;
    furnace_hmi_command_outcome_t stop;
    /* The latest local refusal of each slot. */
    furnace_hmi_command_refusal_t command_refusal;
    furnace_hmi_command_refusal_t stop_refusal;

    /* Link counters; saturating. */
    uint32_t frames_received;
    uint32_t frames_dropped;
    uint32_t frames_ignored;
    uint32_t snapshots_requested;
    uint32_t event_gaps;
    /** After a reconnect, a STATUS or snapshot older than the status held: a repeated session ID. */
    uint32_t status_regressions;
    /** Snapshots whose FAULT_LIST pages were missing or inconsistent: not applied. */
    uint32_t snapshots_incomplete;
    /** CAPABILITIES with link intervals outside the HMI's bounds: refused. */
    uint32_t capabilities_rejected;
    uint32_t write_shortfalls;
} furnace_hmi_controller_observation_t;

/**
 * Validity of the measured temperature for presentation (REQ-NFR-006): CURRENT
 * only when the controller marks it valid and the link is current; STALE when
 * the controller marks it stale, or a valid value is kept while the link is
 * stale; otherwise UNAVAILABLE.
 */
furnace_hmi_value_validity_t furnace_hmi_controller_temperature_validity(
    const furnace_hmi_controller_observation_t *observation
);

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_CONTROLLER_OBSERVATION_H */
