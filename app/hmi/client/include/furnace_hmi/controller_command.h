/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_CONTROLLER_COMMAND_H
#define FURNACE_HMI_CONTROLLER_COMMAND_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The operator commands the HMI sends (Phase 21 M21-5; controller interface, Messages). */
typedef enum {
    FURNACE_HMI_COMMAND_NONE = 0,
    /** Asks for the fault record write that a Start needs; cannot cause heating. */
    FURNACE_HMI_COMMAND_START_PREPARE,
    FURNACE_HMI_COMMAND_MANUAL_START,
    FURNACE_HMI_COMMAND_MANUAL_RETARGET,
    FURNACE_HMI_COMMAND_MANUAL_SET_LENGTH,
    FURNACE_HMI_COMMAND_PAUSE,
    FURNACE_HMI_COMMAND_RESUME,
    FURNACE_HMI_COMMAND_CONTINUE,
    FURNACE_HMI_COMMAND_STOP,
    FURNACE_HMI_COMMAND_FAULT_ACKNOWLEDGE,
    FURNACE_HMI_COMMAND_FAULT_RECOVERY,
    /* M21-7a: library changes (PROGRAM_SAVE, PROGRAM_DELETE) and the program Start transaction. */
    FURNACE_HMI_COMMAND_PROGRAM_SAVE,
    FURNACE_HMI_COMMAND_PROGRAM_DELETE,
    FURNACE_HMI_COMMAND_PROGRAM_START,
    FURNACE_HMI_COMMAND_START_CONFIRM,
    FURNACE_HMI_COMMAND_START_CANCEL,
    /* M21-7d: an operator setting (SETTING_CHANGE). */
    FURNACE_HMI_COMMAND_SETTING_CHANGE,
    /* M21-7e: set the controller's wall clock (CLOCK_SET). */
    FURNACE_HMI_COMMAND_CLOCK_SET,
    /* WI-H09: "Restart furnace" (CONTROLLER_RESTART). */
    FURNACE_HMI_COMMAND_CONTROLLER_RESTART,
    /* WI-H13: a telemetry stream's recording (RECORDING_CHANGE; SD-23). */
    FURNACE_HMI_COMMAND_RECORDING_CHANGE,
    FURNACE_HMI_COMMAND_COUNT,
} furnace_hmi_command_kind_t;

/** The controller's program name: UTF-8, at most 124 bytes (wire format). */
#define FURNACE_HMI_CONTROLLER_PROGRAM_NAME_CAPACITY 124U
/** Stages of one program on the wire (PROGRAM_DATA, PROGRAM_SAVE). */
#define FURNACE_HMI_CONTROLLER_MAX_STAGES 18U
/** The controller's stage kinds (controller interface: Program library). */
#define FURNACE_HMI_CONTROLLER_STAGE_HEATING 1U
#define FURNACE_HMI_CONTROLLER_STAGE_HOLD 2U

/** One program stage as the controller holds it: Heating has a target and rate, Hold a duration. */
typedef struct {
    uint8_t kind;
    int32_t target_decicelsius;
    int32_t rate_decicelsius_per_min;
    uint32_t duration_minutes;
} furnace_hmi_controller_stage_t;

/** One operator command as plain data (ADR-0003); fields beyond the kind's are ignored. */
typedef struct {
    furnace_hmi_command_kind_t kind;
    /** Local only. For Start and Confirm, the connection on which the operator tapped. */
    uint32_t start_generation;
    /** Retarget, length, Pause, Resume, Continue, Stop: the run the operator sees. */
    uint32_t run_id;
    /** Manual Start and retarget, in 0.1 °C and 0.1 °C/min. */
    int32_t target_decicelsius;
    int32_t rate_decicelsius_per_min;
    /** Manual Start and length. */
    uint32_t session_minutes;
    /** Fault acknowledgement and recovery: the entry, as FAULT_LIST names it. */
    uint8_t fault_id;
    uint8_t source;
    /**
     * Save: the program (0 creates) and the revision it was edited from (0 when
     * creating). Delete, program Start and Confirm: the program and the exact
     * revision the operator saw.
     */
    uint32_t program_id;
    uint32_t program_revision;
    /** Save: the controller's estimate the operator acknowledged (0 none). */
    uint32_t acknowledged_duration_s;
    /** Save: the whole program, name NUL-terminated. */
    char name[FURNACE_HMI_CONTROLLER_PROGRAM_NAME_CAPACITY + 1U];
    uint8_t stage_count;
    furnace_hmi_controller_stage_t stages[FURNACE_HMI_CONTROLLER_MAX_STAGES];
    /** Confirm and cancel: the transaction; Confirm: exactly the proposal shown. */
    uint32_t transaction_id;
    uint32_t proposal_revision;
    uint8_t proposed_stage;
    /** Confirm: the duration the operator accepted, when the proposal requires it. */
    uint32_t accepted_duration_s;
    /** Setting change: the setting (PLANNING_REFERENCE 1) and its value (0.1 °C). */
    uint8_t setting;
    int32_t setting_value;
    /** Clock set: Unix time in ms, UTC (M21-7e). */
    int64_t clock_wall_ms;
    /**
     * Recording change (WI-H13): the stream, its enable and its interval, which change together;
     * to change one, send the other as the controller shows it.
     */
    uint8_t recording_stream;
    bool recording_enabled;
    uint32_t recording_interval_ms;
} furnace_hmi_command_t;

/** SETTING_RESULT results (controller interface, Settings). */
#define FURNACE_HMI_SETTING_RESULT_APPLIED 0U
#define FURNACE_HMI_SETTING_RESULT_OUT_OF_RANGE 1U
#define FURNACE_HMI_SETTING_RESULT_SESSION_ACTIVE 2U
#define FURNACE_HMI_SETTING_RESULT_BUSY 3U

/** CLOCK_RESULT results (controller interface, Clock; M21-7e). */
#define FURNACE_HMI_CLOCK_RESULT_APPLIED 0U
#define FURNACE_HMI_CLOCK_RESULT_OUT_OF_RANGE 1U
#define FURNACE_HMI_CLOCK_RESULT_SESSION_ACTIVE 2U

/** CONTROLLER_RESTART_RESULT results (controller interface, Restart; WI-H09). */
#define FURNACE_HMI_RESTART_RESULT_RESTARTING 0U
#define FURNACE_HMI_RESTART_RESULT_SESSION_ACTIVE 1U
#define FURNACE_HMI_RESTART_RESULT_COOLING_ACTIVE 2U
#define FURNACE_HMI_RESTART_RESULT_BUSY 3U
#define FURNACE_HMI_RESTART_RESULT_HEATER_NOT_OFF 4U
#define FURNACE_HMI_RESTART_RESULT_RECORDS_PENDING 5U
#define FURNACE_HMI_RESTART_RESULT_UNSUPPORTED 6U

/** RECORDING_RESULT results (controller interface, Recording configuration; WI-H13). */
#define FURNACE_HMI_RECORDING_RESULT_APPLIED 0U
#define FURNACE_HMI_RECORDING_RESULT_OUT_OF_RANGE 1U
#define FURNACE_HMI_RECORDING_RESULT_SESSION_ACTIVE 2U
#define FURNACE_HMI_RECORDING_RESULT_BUSY 3U
#define FURNACE_HMI_RECORDING_RESULT_ENGINEERING_ONLY 4U

/**
 * The times the controller accepts (interface, Clock; owner O3, a PROVISIONAL firmware fixture):
 * 2025-01-01T00:00:00Z to 2099-12-31T23:59:59.999Z, Unix ms. A clock outside it is not shown.
 */
#define FURNACE_HMI_CLOCK_MIN_MS 1735689600000LL
#define FURNACE_HMI_CLOCK_MAX_MS 4102444799999LL

/** The controller clock's state (interface, Clock): unknown, set once, set again. */
#define FURNACE_HMI_WALL_UNKNOWN 0U
#define FURNACE_HMI_WALL_VALID 1U
#define FURNACE_HMI_WALL_ADJUSTED 2U

/** Where a command stands. Only the controller's result makes it accepted or rejected (API-03). */
typedef enum {
    FURNACE_HMI_COMMAND_IDLE = 0,
    /** Sent, or being sent again under the same request_id; no result yet. */
    FURNACE_HMI_COMMAND_PENDING,
    /** The controller applied it: its result message said so. */
    FURNACE_HMI_COMMAND_ACCEPTED,
    /** The controller's result refused it; reason holds the controller's code. */
    FURNACE_HMI_COMMAND_REJECTED,
    /** COMMAND_REJECTED: the controller's service refused it before the core; no effect. */
    FURNACE_HMI_COMMAND_REFUSED,
    /** The outcome is not known: the state comes from STATUS. unresolved_cause says why. */
    FURNACE_HMI_COMMAND_UNRESOLVED,
    /**
     * Program Start only: the controller answered with a proposal for the
     * operator's Confirm or Cancel. Nothing heats. The slot keeps this state
     * until the next command; where the proposal stands is
     * observation.start_proposal.state.
     */
    FURNACE_HMI_COMMAND_PROPOSED,
    FURNACE_HMI_COMMAND_STATE_COUNT,
} furnace_hmi_command_state_t;

typedef enum {
    FURNACE_HMI_COMMAND_UNRESOLVED_NONE = 0,
    /** No answer after every attempt. */
    FURNACE_HMI_COMMAND_UNRESOLVED_NO_ANSWER,
    /** The link fell silent while it was pending. */
    FURNACE_HMI_COMMAND_UNRESOLVED_LINK_LOST,
    /** Another controller session: a restart, which ends every run. */
    FURNACE_HMI_COMMAND_UNRESOLVED_SESSION_CHANGED,
    /** The controller reported DUPLICATE_REQUEST on a retry: it may or may not have run. */
    FURNACE_HMI_COMMAND_UNRESOLVED_DUPLICATE,
    /** STOP_UNRESOLVED: heater-off and fan-on asserted, the Stop's own outcome unknown. */
    FURNACE_HMI_COMMAND_UNRESOLVED_STOP,
    /** The HMI opened a new client session; a result goes only to the one that sent it. */
    FURNACE_HMI_COMMAND_UNRESOLVED_CLIENT_SESSION_CHANGED,
    /** A library change answered UNRESOLVED: it may still take effect (listed again if the revision rises). */
    FURNACE_HMI_COMMAND_UNRESOLVED_BY_CONTROLLER,
    FURNACE_HMI_COMMAND_UNRESOLVED_COUNT,
} furnace_hmi_command_unresolved_t;

/** Why the HMI refused a command before sending it; nothing was sent. */
typedef enum {
    /** Not refused: sent. */
    FURNACE_HMI_COMMAND_LOCAL_NONE = 0,
    /** The link is not current (CONNECTED and synchronized). */
    FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT,
    /** A command of the same slot is still pending. */
    FURNACE_HMI_COMMAND_LOCAL_BUSY,
    /** Not a command kind the client sends. */
    FURNACE_HMI_COMMAND_LOCAL_INVALID,
    /** A Stop handed over before it was sent: the earlier command is dropped, never sent after it. */
    FURNACE_HMI_COMMAND_LOCAL_SUPERSEDED_BY_STOP,
    FURNACE_HMI_COMMAND_LOCAL_COUNT,
} furnace_hmi_command_local_t;

/** The latest command of one slot and its outcome, with controller codes as received. */
typedef struct {
    /** The submitter's number for it (0: none); a screen matches its own command by it. */
    uint32_t submission;
    furnace_hmi_command_kind_t kind;
    furnace_hmi_command_state_t state;
    uint32_t request_id;
    /** Sends so far, the first included. */
    uint8_t attempts;
    furnace_hmi_command_unresolved_t unresolved_cause;
    /**
     * The controller's reason: RUN_COMMAND_* reason, COMMAND_REJECTED reason,
     * FAULT_ACKNOWLEDGE_RESULT result, FAULT_RECOVERY_RESULT reply,
     * PROGRAM_SAVE_RESULT or PROGRAM_DELETE_RESULT result, START_REJECTED reason, or
     * SETTING_RESULT result (APPLIED 0, OUT_OF_RANGE 1, SESSION_ACTIVE 2, BUSY 3), or
     * CLOCK_RESULT result (APPLIED 0, OUT_OF_RANGE 1, SESSION_ACTIVE 2), or
     * CONTROLLER_RESTART_RESULT result (FURNACE_HMI_RESTART_RESULT_*), or
     * RECORDING_RESULT result (FURNACE_HMI_RECORDING_RESULT_*).
     */
    uint8_t reason;
    /** RUN_COMMAND_*: pause-reason codes that block a Resume or Continue. */
    uint32_t blocking_conditions;
    /** RUN_COMMAND_*: the run it applied to; for Manual Start the new session's ID. */
    uint32_t run_id;
    /** FAULT_RECOVERY_RESULT: the entry was found. */
    bool fault_found;
    /** START_PREPARE_RESULT: the readiness when it was applied. */
    uint8_t store_readiness;
    /** Save and delete results: the program, and a save's new revision when SAVED. */
    uint32_t program_id;
    uint32_t program_revision;
    /** PROGRAM_SAVE_RESULT: the first validation error (core/program codes). */
    uint8_t error_reason;
    uint8_t error_field;
    uint8_t error_stage;
    /** PROGRAM_SAVE_RESULT: the planning estimate and its reference (0.1 °C). */
    uint32_t curing_estimate_s;
    int32_t planning_reference_decicelsius;
    /** Program Start and Confirm: the transaction; START_ACCEPTED: the run is run_id. */
    uint32_t transaction_id;
    /** SETTING_RESULT: the value in effect afterwards, whatever the result. */
    int32_t setting_value;
    /** CLOCK_RESULT: the clock in effect afterwards, whatever the result. */
    uint8_t clock_state;
    int64_t clock_wall_ms;
    /** RECORDING_RESULT: the stream's recording in effect afterwards, whatever the result. */
    uint8_t recording_stream;
    bool recording_enabled;
    uint32_t recording_interval_ms;
} furnace_hmi_command_outcome_t;

/** The latest command the HMI refused before sending; it never replaces a slot's outcome. */
typedef struct {
    uint32_t submission;
    furnace_hmi_command_kind_t kind;
    furnace_hmi_command_local_t reason;
} furnace_hmi_command_refusal_t;

/** True for the kinds that use the Stop slot. */
bool furnace_hmi_command_is_stop(furnace_hmi_command_kind_t kind);

/** Commands that need an explicit tap on the current connection. */
bool furnace_hmi_command_is_start(furnace_hmi_command_kind_t kind);

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_CONTROLLER_COMMAND_H */
