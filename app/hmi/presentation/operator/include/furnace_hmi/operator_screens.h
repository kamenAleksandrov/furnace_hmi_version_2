/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_OPERATOR_SCREENS_H
#define FURNACE_HMI_OPERATOR_SCREENS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <furnace_hmi/dashboard_model.h>
#include <furnace_hmi/diagnostics_model.h>
#include <furnace_hmi/program_check_model.h>
#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FURNACE_HMI_OPERATOR_PAGE_HOME = 0,
    FURNACE_HMI_OPERATOR_PAGE_MANUAL,
    FURNACE_HMI_OPERATOR_PAGE_PROGRAM_LOADING,
    FURNACE_HMI_OPERATOR_PAGE_RUNNING,
    FURNACE_HMI_OPERATOR_PAGE_PROGRAMS,
    FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL,
    FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES,
    FURNACE_HMI_OPERATOR_PAGE_PROGRAM_EDITOR,
    FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR,
    FURNACE_HMI_OPERATOR_PAGE_DEVICE,
    FURNACE_HMI_OPERATOR_PAGE_SETTINGS,
    /* WI-H13 (owner 2026-11-30): Programs > Run history, and one stored run record. */
    FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY,
    FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD,
    FURNACE_HMI_OPERATOR_PAGE_COUNT,
} furnace_hmi_operator_page_t;

#define FURNACE_HMI_OPERATOR_MAX_PROGRAMS 12U
/* The controller's program stage limit (wire 0.16, PROGRAM_SAVE: 18). */
#define FURNACE_HMI_OPERATOR_MAX_STAGES 18U
/* The editors' bounds: whole degrees, tenths of a degree per minute, minutes. */
#define FURNACE_HMI_OPERATOR_PROGRAM_MAX_TEMPERATURE_C 180
#define FURNACE_HMI_OPERATOR_PROGRAM_MAX_RATE_TENTHS 30
#define FURNACE_HMI_OPERATOR_PROGRAM_MAX_STAGE_MINUTES 59999
#define FURNACE_HMI_OPERATOR_MAX_QUICK_LAUNCH_ITEMS 3U
#define FURNACE_HMI_OPERATOR_MAX_RECENT_PROGRAMS 6U
#define FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_HORIZONTAL_COUNT 5U
#define FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_VERTICAL_COUNT 7U
#define FURNACE_HMI_OPERATOR_TRAJECTORY_STAGE_NODE_COUNT FURNACE_HMI_OPERATOR_MAX_STAGES
#define FURNACE_HMI_OPERATOR_DEVICE_MAX_COMPONENTS 12U
#define FURNACE_HMI_OPERATOR_DEVICE_MAX_TASKS 4U
#define FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY 192U
/* Full-width top accent/light-request strip. It equals the 12 px side and
 * bottom borders, so content starts 12 px below the top edge. */
#define FURNACE_HMI_OPERATOR_LIGHT_TARGET_HEIGHT 12
/* Running reading line: label/value pairs between the run visual and actions. */
#define FURNACE_HMI_OPERATOR_RUNNING_READING_COUNT 5U
#define FURNACE_HMI_OPERATOR_DEVICE_ID_CAPACITY 40U
#define FURNACE_HMI_OPERATOR_NAME_CAPACITY 33U
/* A program name as the controller holds it: UTF-8, at most 124 bytes, and a terminator. */
#define FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY 125U
/* A program name of 31 characters may take 124 bytes (the controller's capacity). */
#define FURNACE_HMI_OPERATOR_KEYBOARD_VALUE_CAPACITY FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY
#define FURNACE_HMI_OPERATOR_KEYBOARD_BUTTON_COUNT 64U
#define FURNACE_HMI_OPERATOR_SERVICE_RECORDS 8U
#define FURNACE_HMI_OPERATOR_LOG_CAPACITY 160U

typedef enum {
    FURNACE_HMI_OPERATOR_DEVICE_TASK_UP_TO_DATE = 0,
    FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE_SOON,
    FURNACE_HMI_OPERATOR_DEVICE_TASK_DUE,
    FURNACE_HMI_OPERATOR_DEVICE_TASK_CONDITION,
    FURNACE_HMI_OPERATOR_DEVICE_TASK_UNKNOWN,
} furnace_hmi_operator_device_task_state_t;

typedef struct {
    char id[FURNACE_HMI_OPERATOR_DEVICE_ID_CAPACITY];
    char name[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char basis[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char interval[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char remaining[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char state[FURNACE_HMI_OPERATOR_DEVICE_ID_CAPACITY];
    char last[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char procedure[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    furnace_hmi_operator_device_task_state_t task_state;
} furnace_hmi_operator_device_task_t;

typedef struct {
    char id[FURNACE_HMI_OPERATOR_DEVICE_ID_CAPACITY];
    char name[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char part[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char location[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char usage[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char source[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char instance[FURNACE_HMI_OPERATOR_DEVICE_ID_CAPACITY];
    uint8_t task_count;
    furnace_hmi_operator_device_task_t tasks[FURNACE_HMI_OPERATOR_DEVICE_MAX_TASKS];
} furnace_hmi_operator_device_component_t;

typedef struct {
    char revision[FURNACE_HMI_OPERATOR_DEVICE_ID_CAPACITY];
    uint8_t component_count;
    furnace_hmi_operator_device_component_t components[FURNACE_HMI_OPERATOR_DEVICE_MAX_COMPONENTS];
} furnace_hmi_operator_device_catalogue_t;

/* One copy of a stage-editor session's stages (see the explorer's stage
 * session helpers): the raw staged arrays plus bookkeeping. */
typedef struct {
    int32_t targets[FURNACE_HMI_OPERATOR_MAX_STAGES];
    int32_t rates[FURNACE_HMI_OPERATOR_MAX_STAGES];
    int32_t durations[FURNACE_HMI_OPERATOR_MAX_STAGES];
    uint8_t kinds[FURNACE_HMI_OPERATOR_MAX_STAGES];
    bool cooling_rate_enabled[FURNACE_HMI_OPERATOR_MAX_STAGES];
    bool valid[FURNACE_HMI_OPERATOR_MAX_STAGES];
    bool name_valid[FURNACE_HMI_OPERATOR_MAX_STAGES];
    char names[FURNACE_HMI_OPERATOR_MAX_STAGES][FURNACE_HMI_OPERATOR_NAME_CAPACITY];
    uint8_t program;
    uint8_t count;
    bool active;
} furnace_hmi_operator_stage_set_t;

/* One authored stage: Heating ramps to `target_c` at `rate_tenths_c_per_minute`;
 * Hold keeps the previous target for `minutes`. Cooling is controller-owned
 * and never authored. */
typedef enum {
    FURNACE_HMI_OPERATOR_STAGE_HEATING = 0,
    FURNACE_HMI_OPERATOR_STAGE_HOLD = 1,
} furnace_hmi_operator_stage_kind_t;

typedef struct {
    uint8_t kind;
    int32_t target_c;
    int32_t rate_tenths_c_per_minute;
    int32_t minutes;
} furnace_hmi_operator_program_stage_t;

/* A program as the controller's library holds it for this session. The UI
 * lab's delivered programs take their name from the string catalogue
 * (`name_string`); a program the operator created or renamed there carries its
 * own name in `program_name_overrides`. A controller's program (M21-7b) carries
 * the controller's name in `name` and its identity in `id` and `revision`.
 * Nothing here persists. */
typedef struct {
    bool present;
    bool library;
    uint16_t name_string;
    uint8_t stage_count;
    furnace_hmi_operator_program_stage_t stages[FURNACE_HMI_OPERATOR_MAX_STAGES];
    /* The controller's program: its ID and revision (0 for the UI lab's programs). */
    uint32_t id;
    uint32_t revision;
    /* The controller could not read it: listed, never opened, started or edited. */
    bool damaged;
    /* A value the screens cannot show exactly (a target in tenths of a degree, a
     * rate or duration outside the editors' range): shown, startable, not editable. */
    bool inexact;
    /* The controller's planning estimate of the curing (0: none). When present it is the
     * duration shown, never one derived from an assumed start temperature (PROG-14). */
    uint32_t curing_estimate_s;
    char name[FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY];
} furnace_hmi_operator_program_t;

/* Where the controller's library stands (M21-7b). */
typedef enum {
    FURNACE_HMI_OPERATOR_LIBRARY_LOADING = 0,
    FURNACE_HMI_OPERATOR_LIBRARY_CURRENT,
    FURNACE_HMI_OPERATOR_LIBRARY_UNAVAILABLE,
    FURNACE_HMI_OPERATOR_LIBRARY_TOO_LARGE,
} furnace_hmi_operator_library_state_t;

/* The controller's library as the host gives it to the screens: only a complete
 * listing (CURRENT) has programs; `updating` while a newer one is being read. */
typedef struct {
    furnace_hmi_operator_library_state_t state;
    bool updating;
    uint8_t count;
    furnace_hmi_operator_program_t programs[FURNACE_HMI_OPERATOR_MAX_PROGRAMS];
} furnace_hmi_operator_library_t;

/* An operator request for the controller. The explorer only asks; the host
 * hands the request to the controller (here the simulator) and the result
 * arrives as a new observation through furnace_hmi_operator_screens_update(). */
typedef enum {
    FURNACE_HMI_OPERATOR_REQUEST_NONE = 0,
    FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM,
    FURNACE_HMI_OPERATOR_REQUEST_PAUSE,
    FURNACE_HMI_OPERATOR_REQUEST_RESUME,
    FURNACE_HMI_OPERATOR_REQUEST_STOP,
    /* Close a stopped, cooling or completed run (Return Home). */
    FURNACE_HMI_OPERATOR_REQUEST_CLOSE_RUN,
    /* Phase 21 M21-5b, raised only without simulated answers: start readiness
     * when Manual opens, a Manual Start and a live Manual retarget. */
    FURNACE_HMI_OPERATOR_REQUEST_START_PREPARE,
    FURNACE_HMI_OPERATOR_REQUEST_MANUAL_START,
    FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET,
    /* M21-5c: a fault entry's acknowledgement and recovery, and the decision's Continue. */
    FURNACE_HMI_OPERATOR_REQUEST_FAULT_ACKNOWLEDGE,
    FURNACE_HMI_OPERATOR_REQUEST_FAULT_RECOVERY,
    FURNACE_HMI_OPERATOR_REQUEST_CONTINUE,
    /* M21-7b, raised only without simulated answers: the controller's library. */
    FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE,
    FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE,
    /* M21-7b: Confirm or Cancel of the controller's start transaction (START_PROGRAM opens it). */
    FURNACE_HMI_OPERATOR_REQUEST_START_CONFIRM,
    FURNACE_HMI_OPERATOR_REQUEST_START_CANCEL,
    /* M21-7d, raised only without simulated answers: the planning reference's change. */
    FURNACE_HMI_OPERATOR_REQUEST_PLANNING_REFERENCE,
    /* M21-7e, raised only without simulated answers: set the controller's clock (CLOCK_SET). */
    FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET,
    /* WI-H09, raised only without simulated answers: "Restart furnace" (CONTROLLER_RESTART). */
    FURNACE_HMI_OPERATOR_REQUEST_CONTROLLER_RESTART,
    /* WI-H13, raised only without simulated answers: a stream's recording (RECORDING_CHANGE). */
    FURNACE_HMI_OPERATOR_REQUEST_RECORDING_CHANGE,
} furnace_hmi_operator_request_kind_t;

typedef struct {
    furnace_hmi_operator_request_kind_t kind;
    /* START_PROGRAM only: the program as the operator confirmed it. */
    char program_name[FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY];
    furnace_hmi_operator_program_t program;
    /* MANUAL_START and MANUAL_RETARGET: whole degrees and tenths of a degree
     * per minute. MANUAL_START: the session length, the controller's longest
     * (owner 2026-11-11: no length choice). The host adds the run. */
    int32_t target_c;
    int32_t rate_tenths_c_per_minute;
    int32_t session_minutes;
    /* Without simulated answers: the controller's run shown when the operator acted. */
    uint32_t run_id;
    /* FAULT_ACKNOWLEDGE and FAULT_RECOVERY: the controller's entry. */
    uint8_t fault_id;
    uint8_t source;
    /* PROGRAM_SAVE (with `program_name` and `program`) and PROGRAM_DELETE: the
     * controller's program (0 creates) and the revision the operator edited or
     * saw; a save's acknowledged curing estimate (0 none). */
    uint32_t program_id;
    uint32_t program_revision;
    uint32_t acknowledged_duration_s;
    /* Without simulated answers, START_PROGRAM names `program_id` and `program_revision`.
     * START_CONFIRM: exactly the proposal shown (transaction, revision, stage, program) and,
     * when it requires one, the accepted duration. START_CANCEL: the transaction. */
    uint32_t transaction_id;
    uint32_t proposal_revision;
    uint8_t proposed_stage;
    uint32_t accepted_duration_s;
    /* PLANNING_REFERENCE: the value asked for, 0.1 °C. */
    int32_t planning_reference_decicelsius;
    /* CLOCK_SET: the date and time asked for, Unix ms, UTC. */
    int64_t clock_wall_ms;
    /* RECORDING_CHANGE: the stream, its enable and its interval, changed together (WI-H13). */
    uint8_t recording_stream;
    bool recording_enabled;
    uint32_t recording_interval_ms;
} furnace_hmi_operator_request_t;

/* A service record the controller confirmed in this session (Maintenance done). */
typedef struct {
    char title[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
    char detail[FURNACE_HMI_OPERATOR_DEVICE_TEXT_CAPACITY];
} furnace_hmi_operator_service_record_t;

/** The kinds of event-log entry (furnace_hmi_operator_log_event_t.type). */
typedef enum {
    FURNACE_HMI_OPERATOR_LOG_PROGRAM_STARTED = 0,
    FURNACE_HMI_OPERATOR_LOG_PROGRAM_COMPLETED,
    FURNACE_HMI_OPERATOR_LOG_PROGRAM_STOPPED,
    FURNACE_HMI_OPERATOR_LOG_PROGRAM_PAUSED,
    FURNACE_HMI_OPERATOR_LOG_PROGRAM_RESUMED,
    FURNACE_HMI_OPERATOR_LOG_PROGRAM_SAVED,
    FURNACE_HMI_OPERATOR_LOG_PROGRAM_DELETED,
    FURNACE_HMI_OPERATOR_LOG_MANUAL_STARTED,
    FURNACE_HMI_OPERATOR_LOG_MANUAL_STOPPED,
    FURNACE_HMI_OPERATOR_LOG_ALARM,
    FURNACE_HMI_OPERATOR_LOG_MAINTENANCE_DONE,
    FURNACE_HMI_OPERATOR_LOG_SERVICE_DUE,
    FURNACE_HMI_OPERATOR_LOG_DISPLAY_STARTED,
    FURNACE_HMI_OPERATOR_LOG_SETTINGS_SAVED,
    FURNACE_HMI_OPERATOR_LOG_LINK_LOST,
    FURNACE_HMI_OPERATOR_LOG_LINK_RESTORED,
    FURNACE_HMI_OPERATOR_LOG_TYPE_COUNT,
} furnace_hmi_operator_log_type_t;

/* One Device log event (the controller's event log). */
typedef struct {
    int32_t minute;     /**< Wall-clock minutes since 1970-01-01 on the controller clock. */
    uint8_t type;       /**< furnace_hmi_operator_log_type_t. */
    uint8_t program;    /**< Delivered library program, or UINT8_MAX when `name` holds the program. */
    uint8_t fault;      /**< furnace_hmi_fault_kind_t of an alarm. */
    uint8_t component;  /**< Maintenance events: catalogue component and task. */
    uint8_t task;
    char name[FURNACE_HMI_OPERATOR_NAME_CAPACITY];
} furnace_hmi_operator_log_event_t;

/** Controller starts and runs the Device log's Filters offer besides "all" (WI-H13-c). */
#define FURNACE_HMI_OPERATOR_LOG_CHOICES 3U

/**
 * The Device log's filters (WI-H13-c), besides its groups. Severity, start and run are asked of
 * the controller; the period is judged on the controller's clock. 0 is "all" in each.
 */
typedef struct {
    /** Severity at least: 1 warning, 2 error, 3 critical. */
    uint8_t min_severity;
    /** 1 the last 24 hours, 2 the last 7 days, 3 the last 30 days. */
    uint8_t period;
    /** A controller start (boot identity). */
    uint32_t boot_id;
    /** A run: its ID, start and monotonic range (until the next run starts, or open). */
    uint32_t run_id;
    uint32_t run_boot;
    uint64_t run_from_ms;
    uint64_t run_to_ms;
} furnace_hmi_operator_log_filters_t;

/** A run the Filters offer: its first entry read, in its controller start. */
typedef struct {
    uint32_t run_id;
    uint32_t boot_id;
    uint64_t from_ms;
} furnace_hmi_operator_log_run_t;

/**
 * The controller's clock as the screens show it (M21-7e; controller interface "Clock"): it is
 * universal time, shown as UTC. `reported`: a controller session reports one; `set`: it is not
 * UNKNOWN; `wall_ms`: the controller's time now, Unix ms (the host advances it between reports).
 */
typedef struct {
    bool reported;
    bool set;
    int64_t wall_ms;
} furnace_hmi_operator_controller_clock_t;

/** Calendar date and wall-clock time on the controller's clock. */
typedef struct {
    uint16_t year;
    uint8_t month;  /**< 1-12 */
    uint8_t day;    /**< 1-31 */
    uint8_t hour;   /**< 0-23 */
    uint8_t minute; /**< 0-59 */
} furnace_hmi_operator_clock_t;

/**
 * The controller's program limits as the editors use them (M21-7d; controller
 * interface, Capabilities). Targets are whole degrees within the controller's
 * range (its minimum rounded up, its maximum down), so the editors never offer
 * a value the controller refuses; rates are tenths of a degree per minute. The
 * editors and Manual are offered only when `known`; the controller validates
 * every request anyway. The UI lab simulates them.
 */
typedef struct {
    bool known;
    uint8_t max_stages;
    /** Hold stages may be authored (stage_kinds bit 2); a program starts with Heating. */
    bool hold_allowed;
    int32_t target_min_c;
    int32_t target_max_c;
    int32_t rate_min_tenths;
    int32_t rate_max_tenths;
    /** The longest curing (Heating and Hold) from the planning reference. */
    int32_t curing_max_minutes;
    /**
     * The advisory duration (PROG-11; 0 none, then the maximum): a longer estimate needs the
     * operator's acknowledgement at a save and a Start. The controller asks for it; the labs'
     * simulated controller uses it to ask the same (M21-7d-2).
     */
    int32_t recommended_curing_minutes;
    uint8_t name_max_code_points;
} furnace_hmi_operator_program_limits_t;

/**
 * The planning reference (M21-7d; furnace PROG-12): the assumed start
 * temperature of a program's estimate, an operator setting on the controller.
 */
typedef struct {
    bool known;
    int32_t decicelsius;
    /** The settable range (0.1 °C); known with the limits. */
    int32_t min_decicelsius;
    int32_t max_decicelsius;
    /** False while execution is active: the controller refuses a change. */
    bool change_permitted;
    /** The controller has a settings store (state not NONE): an applied value survives a restart. */
    bool storable;
} furnace_hmi_operator_planning_reference_t;

/** Field by field (no padding compared); true when both say the same. */
bool furnace_hmi_operator_program_limits_equal(const furnace_hmi_operator_program_limits_t *a,
                                               const furnace_hmi_operator_program_limits_t *b);
bool furnace_hmi_operator_planning_reference_equal(const furnace_hmi_operator_planning_reference_t *a,
                                                   const furnace_hmi_operator_planning_reference_t *b);

/**
 * WI-A06: answer check `number` of `draft` at once, as the controller would with these limits
 * and this planning reference (the labs' simulated controller; SIMULATION ONLY).
 */
typedef void (*furnace_hmi_operator_program_checker_t)(void *context, const furnace_hmi_program_draft_t *draft,
                                                       const furnace_hmi_operator_program_limits_t *limits,
                                                       const furnace_hmi_operator_planning_reference_t *reference,
                                                       uint32_t number, furnace_hmi_program_check_answer_t *answer);

/** The planning-reference change the operator asked for, and the controller's answer. */
typedef enum {
    FURNACE_HMI_OPERATOR_SETTING_IDLE = 0,
    FURNACE_HMI_OPERATOR_SETTING_PENDING,
    FURNACE_HMI_OPERATOR_SETTING_APPLIED,
    FURNACE_HMI_OPERATOR_SETTING_OUT_OF_RANGE,
    FURNACE_HMI_OPERATOR_SETTING_SESSION_ACTIVE,
    FURNACE_HMI_OPERATOR_SETTING_BUSY,
    /** Refused before the controller, or not sent: the value in effect is the one shown. */
    FURNACE_HMI_OPERATOR_SETTING_NOT_APPLIED,
    /** No result: it may have been applied; the controller's value is read again. */
    FURNACE_HMI_OPERATOR_SETTING_UNKNOWN,
    /** WI-H13 recording: refused, the stream is engineering-only. */
    FURNACE_HMI_OPERATOR_SETTING_ENGINEERING_ONLY,
} furnace_hmi_operator_setting_outcome_t;

/**
 * Controller-owned content the screens show besides the status observation:
 * the program library and the recently run programs, the controller's clock,
 * its event log, its program limits and the Device catalogue. The host
 * supplies it at creation. Content whose flag is false is presented as
 * unavailable, never as empty or as a default, and the screens add nothing to
 * it themselves. The UI lab fills it from its simulation
 * (simulator/ui_lab/src/operator_fixtures.c); the Zephyr application has none
 * until the controller provides it (Phase 21: the 20d messages).
 */
typedef struct {
    bool library_known;
    /** Delivered programs, listed first, then programs the operator created. */
    uint8_t library_count;
    furnace_hmi_operator_program_t programs[FURNACE_HMI_OPERATOR_MAX_PROGRAMS];
    /** The programs run most recently, newest first (indices into programs). */
    uint8_t recent_count;
    uint8_t recent[FURNACE_HMI_OPERATOR_MAX_RECENT_PROGRAMS];
    bool clock_known;
    furnace_hmi_operator_clock_t clock;
    bool log_known;
    uint16_t log_count;
    furnace_hmi_operator_log_event_t log_events[FURNACE_HMI_OPERATOR_LOG_CAPACITY];
    bool device_catalogue_known;
    furnace_hmi_operator_device_catalogue_t device_catalogue;
    /**
     * The program limits and the planning reference the editors use (M21-7d):
     * the UI lab's simulated controller; the Zephyr application sets the
     * controller's with furnace_hmi_operator_screens_set_program_limits().
     */
    furnace_hmi_operator_program_limits_t program_limits;
    furnace_hmi_operator_planning_reference_t planning_reference;
    /**
     * The host answers controller actions itself (the UI lab's simulation).
     * When false, an action that would change controller state (starting,
     * pausing or stopping a run, Manual, the light, saving or deleting
     * programs, maintenance, acknowledgements, the clock, resets, restarts)
     * sends nothing and shows that it is not connected yet: those actions
     * belong to later integration milestones (Phase 21 M21-5, M21-7).
     */
    bool simulated_responses;
    /**
     * WI-A06: a host that answers the controller's check of a draft at once (the labs' simulated
     * controller, SIMULATION ONLY) sets this; the editors then never wait. Without it the host
     * takes each draft with furnace_hmi_operator_screens_take_program_check() and gives the
     * controller's answer with furnace_hmi_operator_screens_set_program_check().
     */
    furnace_hmi_operator_program_checker_t program_checker;
    void *program_checker_context;
} furnace_hmi_operator_content_t;

/** Curing minutes of a program: the sum of its stages. */
int32_t furnace_hmi_operator_program_curing_minutes(const furnace_hmi_operator_program_t *program);

/** The screens' estimate of a program's automatic cooling, in minutes. */
int32_t furnace_hmi_operator_program_cooling_minutes(const furnace_hmi_operator_program_t *program);

/** Wall-clock minutes since 1970-01-01 of a clock value. */
int32_t furnace_hmi_operator_clock_minute(const furnace_hmi_operator_clock_t *clock);

typedef struct furnace_hmi_operator_screens furnace_hmi_operator_screens_t;

typedef struct {
    furnace_hmi_operator_screens_t *explorer;
    int action;
    int value;
} furnace_hmi_operator_action_slot_t;

typedef struct {
    furnace_hmi_operator_screens_t *explorer;
    uint8_t action;
    char text[16];
} furnace_hmi_operator_keyboard_button_t;

/** Create the operator screens under the LVGL owner context, with the host's content. */
bool furnace_hmi_operator_screens_create(
    furnace_hmi_operator_screens_t *explorer,
    lv_obj_t *parent,
    const furnace_hmi_dashboard_state_t *state,
    const furnace_hmi_operator_content_t *content
);

/** Refresh controller-observation labels without treating simulation as truth. */
bool furnace_hmi_operator_screens_update(
    furnace_hmi_operator_screens_t *explorer,
    const furnace_hmi_dashboard_state_t *state
);

/** Change the visible lab page. Detail pages are also available to smoke tests. */
/** Re-apply the active theme (operator_theme_select) and language to
 * everything on screen: the chrome built at creation, then the current page.
 * Open dialogs and keyboards close; the page and its state are kept. Call only
 * from the GUI context, after changing the theme or language. */
bool furnace_hmi_operator_screens_refresh_presentation(furnace_hmi_operator_screens_t *explorer);

bool furnace_hmi_operator_screens_navigate(
    furnace_hmi_operator_screens_t *explorer,
    furnace_hmi_operator_page_t page
);

/** Present the controller-owned service acknowledgement preview. */
bool furnace_hmi_operator_screens_show_service_warning(
    furnace_hmi_operator_screens_t *explorer
);

/**
 * Replace the program library with the controller's (M21-7b; the Zephyr
 * application). Favourites, recent programs and the open program follow their
 * controller IDs; a program that is gone closes its pages. Call only from the
 * GUI context.
 */
bool furnace_hmi_operator_screens_set_library(furnace_hmi_operator_screens_t *explorer,
                                              const furnace_hmi_operator_library_t *library);

/**
 * Show the controller's health and event history (M21-7c): the Device log and
 * Health take them from now on. The data stays the caller's and must outlive
 * the screens; call again whenever it changes. Call only from the GUI context.
 */
bool furnace_hmi_operator_screens_set_diagnostics(furnace_hmi_operator_screens_t *explorer,
                                                  const furnace_hmi_controller_health_t *health,
                                                  const furnace_hmi_controller_history_t *history);

/**
 * What the health dashboard shows beside HEALTH (WI-H13-c2): the controller's measurement and
 * storage, and this display's link. The data stays the caller's and must outlive the screens;
 * call again whenever it changes; Health is drawn again only when it differs from what is shown.
 * Only from the GUI context; the labs simulate it and do not call it.
 */
bool furnace_hmi_operator_screens_set_conditions(furnace_hmi_operator_screens_t *explorer,
                                                 const furnace_hmi_controller_conditions_t *conditions);

/**
 * The controller's program limits and planning reference (M21-7d): the
 * editors, Manual, the estimates and Settings take them from now on. Call
 * whenever they change; only from the GUI context.
 */
bool furnace_hmi_operator_screens_set_program_limits(
    furnace_hmi_operator_screens_t *explorer, const furnace_hmi_operator_program_limits_t *limits,
    const furnace_hmi_operator_planning_reference_t *reference);

/**
 * The controller's clock (M21-7e): Settings' Date & time and the Device log show it, to the
 * minute; a page is redrawn only when the minute or the state changes. Only from the GUI
 * context; the labs keep their simulated clock and do not call it.
 */
bool furnace_hmi_operator_screens_set_clock(furnace_hmi_operator_screens_t *explorer,
                                            const furnace_hmi_operator_controller_clock_t *clock);

/**
 * The controller's recording settings (WI-H13): Settings > Recording shows them and offers the
 * operator-adjustable streams within their bounds. The data stays the caller's and must outlive
 * the screens; call again whenever it changes. Only from the GUI context; the labs keep their
 * simulated settings and do not call it.
 */
bool furnace_hmi_operator_screens_set_recording(furnace_hmi_operator_screens_t *explorer,
                                                const furnace_hmi_controller_recording_t *recording);

/** True once after Settings > Recording opened; the host then reads the settings (WI-H13). */
bool furnace_hmi_operator_screens_take_recording_read(furnace_hmi_operator_screens_t *explorer);

/**
 * The controller's run records (WI-H13): Programs > Run history shows the listing, and the record
 * page the opened record. The data stays the caller's and must outlive the screens; call again
 * whenever it changes. Only from the GUI context; the labs simulate them and do not call it.
 */
bool furnace_hmi_operator_screens_set_run_records(furnace_hmi_operator_screens_t *explorer,
                                                  const furnace_hmi_controller_run_records_t *records,
                                                  const furnace_hmi_controller_run_record_t *record);

/**
 * WI-A06: true once after the editors' draft changed, with that draft; the host hands it to the
 * controller's check (furnace_hmi_controller_client_check_program, or the Zephyr link). Not used
 * when the content has a program_checker.
 */
bool furnace_hmi_operator_screens_take_program_check(furnace_hmi_operator_screens_t *explorer,
                                                     furnace_hmi_program_draft_t *draft);

/**
 * WI-A06: the controller's check of the newest draft the host took. `current` is false while the
 * host has not yet handed that draft over (its state and answer are then an older draft's). The
 * editors show the answer's first error, estimate and Heating durations, and apply a rate fill;
 * a pending or unanswered check keeps the editors usable and marks what they show as not yet
 * checked. Only from the GUI context.
 */
bool furnace_hmi_operator_screens_set_program_check(furnace_hmi_operator_screens_t *explorer,
                                                    const furnace_hmi_program_check_t *check, bool current);

/** True once after Run history opened or Refresh; the host then lists the records (WI-H13). */
bool furnace_hmi_operator_screens_take_run_records_read(furnace_hmi_operator_screens_t *explorer);

/** True once after the operator opened a record, with its sequence; the host then opens it. */
bool furnace_hmi_operator_screens_take_run_record_open(furnace_hmi_operator_screens_t *explorer,
                                                       uint32_t *sequence);

/**
 * True once after the operator asked for the controller's history (the Device
 * log opened, Refresh, or filters applied or cleared); the host then reads it
 * (M21-7c) with *filter, the part of the Device log's filters the controller
 * searches by (WI-H13-c). filter may be NULL.
 */
bool furnace_hmi_operator_screens_take_history_read(furnace_hmi_operator_screens_t *explorer,
                                                    furnace_hmi_history_filter_t *filter);

/** Delete the lab tree and reset the supplied storage. */
void furnace_hmi_operator_screens_destroy(furnace_hmi_operator_screens_t *explorer);

/**
 * Take the operator's pending controller request, if any; false when none.
 * An ordinary request comes before a Stop taken in the same pass, so a host
 * that hands both over at once lets the Stop drop the other (M21-5a mailbox).
 */
bool furnace_hmi_operator_screens_take_request(
    furnace_hmi_operator_screens_t *explorer,
    furnace_hmi_operator_request_t *request
);

/**
 * Without simulated answers: the number the host gave a request it took, which
 * the command feedback in later observations carries; 0 when it could not hand
 * it over (nothing sent). The screens wait for that feedback before they offer
 * the next command of the same slot.
 */
void furnace_hmi_operator_screens_request_submitted(
    furnace_hmi_operator_screens_t *explorer,
    furnace_hmi_operator_request_kind_t kind,
    uint32_t submission
);

/* The opaque storage is intentionally fixed-size so the host laboratory does
 * not need a separate allocator policy. Its fields remain private to the lab.
 */

struct furnace_hmi_operator_screens {
    lv_obj_t *root;
    lv_obj_t *sensor_status;
    lv_obj_t *state_strip;
    lv_obj_t *state_strip_line;
    lv_obj_t *state_strip_glow;
    lv_obj_t *header_title;
    lv_obj_t *state_badge;
    lv_obj_t *service_badge;
    lv_obj_t *content;
    lv_obj_t *nav;
    lv_obj_t *modal;
    /* Which controller alert the open modal shows (0 when it is not an alert). */
    uint8_t alert_open;
    furnace_hmi_dashboard_state_t observation;
    lv_obj_t *device_values[4];
    lv_obj_t *live_door;
    lv_obj_t *live_fan;
    lv_obj_t *home_temperature;
    lv_obj_t *home_target;
    lv_obj_t *home_stage;
    lv_obj_t *home_remaining;
    lv_obj_t *home_state_detail;
    lv_obj_t *trajectory;
    lv_obj_t *planned_line;
    lv_obj_t *cooling_overlay;
    lv_obj_t *trajectory_minimum_label;
    lv_obj_t *trajectory_maximum_label;
    lv_obj_t *trajectory_time_axis_label;
    lv_obj_t *trajectory_end_time_label;
    lv_obj_t *trajectory_middle_temperature_label;
    lv_obj_t *trajectory_middle_time_label;
    lv_obj_t *manual_prediction_label;
    lv_obj_t *manual_target_value;
    lv_obj_t *manual_rate_value;
    lv_obj_t *manual_status_label;
    lv_obj_t *manual_context_label;
    lv_obj_t *manual_start_button;
    lv_obj_t *manual_pause_button;
    lv_obj_t *manual_stop_button;
    /* After Stop the controller cools automatically: Exit and Start new replace
     * Pause and Stop, and the steppers are off (web leaveManualCooling). */
    lv_obj_t *manual_exit_button;
    lv_obj_t *manual_new_button;
    lv_obj_t *manual_steppers;
    lv_obj_t *grid_lines[FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_HORIZONTAL_COUNT +
                         FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_VERTICAL_COUNT];
    lv_obj_t *trajectory_stage_nodes[FURNACE_HMI_OPERATOR_TRAJECTORY_STAGE_NODE_COUNT];
    lv_obj_t *measured_segments[FURNACE_HMI_DASHBOARD_MAX_GRAPH_POINTS - 1U];
    lv_point_precise_t planned_points[FURNACE_HMI_DASHBOARD_MAX_GRAPH_POINTS];
    lv_point_precise_t cooling_points[FURNACE_HMI_DASHBOARD_MAX_GRAPH_POINTS];
    uint32_t cooling_point_count;
    /* Measured readings after curing ended: drawn blue and dashed. */
    lv_point_precise_t measured_cooling_points[FURNACE_HMI_DASHBOARD_MAX_GRAPH_POINTS];
    uint32_t measured_cooling_point_count;
    /* 0, or the end of the visible time window (Running shows only the start
     * of automatic cooling unless the operator shows all of it). */
    int64_t trajectory_time_limit_seconds;
    lv_obj_t *trajectory_legend_label;
    lv_obj_t *cooling_toggle;
    /* WI-E15, WI-F03 (wire 0.17): the paused run's assistance countdown and a finished run's covered repeats. */
    lv_obj_t *pause_notice;
    lv_obj_t *covered_notice;
    bool running_cooling_full;
    lv_obj_t *manual_readings;
    lv_obj_t *manual_marker;
    int32_t manual_marker_index;
    lv_point_precise_t measured_segment_points[FURNACE_HMI_DASHBOARD_MAX_GRAPH_POINTS - 1U][2];
    lv_point_precise_t grid_line_points[FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_HORIZONTAL_COUNT +
                                        FURNACE_HMI_OPERATOR_TRAJECTORY_GRID_VERTICAL_COUNT][2];
    const furnace_hmi_dashboard_state_t *state;
    furnace_hmi_dashboard_state_t preview_graph_state;
    furnace_hmi_operator_page_t page;
    uint8_t library_count;
    uint8_t program_page;
    uint8_t program_stage_page;
    uint8_t selected_program;
    uint8_t selected_stage;
    uint8_t running_view_mode;
    lv_obj_t *ramp_title;
    lv_obj_t *program_clocks[5];
    lv_obj_t *program_overrun;
    lv_obj_t *running_reading_names[FURNACE_HMI_OPERATOR_RUNNING_READING_COUNT];
    lv_obj_t *running_reading_values[FURNACE_HMI_OPERATOR_RUNNING_READING_COUNT];
    uint8_t quick_launch_favourites[FURNACE_HMI_OPERATOR_MAX_QUICK_LAUNCH_ITEMS];
    uint8_t quick_launch_recent[FURNACE_HMI_OPERATOR_MAX_RECENT_PROGRAMS];
    uint8_t favourite_count;
    uint8_t recent_count;
    int32_t draft_target_c;
    /* Tenths of a degree Celsius per minute; keeps the host control precise
     * without making this presentation-only unit a wire-format choice. */
    int32_t draft_rate_tenths_c_per_minute;
    int32_t draft_duration_minutes;
    int32_t manual_target_c;
    int32_t manual_rate_tenths_c_per_minute;
    bool manual_running;
    bool manual_cooling;
    uint32_t manual_cooling_seconds;
    bool manual_paused;
    bool manual_light_on;
    uint8_t draft_stage_kind;
    bool draft_cooling_rate_enabled;
    /* A bounded, HMI-local edit session. These values are never sent to the
     * simulator/controller and are discarded unless the user explicitly saves
     * the whole session. */
    int32_t staged_targets[FURNACE_HMI_OPERATOR_MAX_STAGES];
    int32_t staged_rates[FURNACE_HMI_OPERATOR_MAX_STAGES];
    int32_t staged_durations[FURNACE_HMI_OPERATOR_MAX_STAGES];
    uint8_t staged_kinds[FURNACE_HMI_OPERATOR_MAX_STAGES];
    bool staged_cooling_rate_enabled[FURNACE_HMI_OPERATOR_MAX_STAGES];
    bool staged_valid[FURNACE_HMI_OPERATOR_MAX_STAGES];
    uint8_t staged_program;
    uint8_t staged_stage_count;
    bool staged_session_active;
    bool program_editor_active;
    bool program_editor_new;
    /* The open program draft differs from what was loaded (name or stages). */
    bool program_editor_dirty;
    furnace_hmi_operator_page_t program_editor_return_page;
    /* Stage editor dialog: drawn over the page it was opened from. The
     * session copies every stage; Discard restores `stage_backup`, Save
     * compares against `stage_baseline` to decide whether the draft changed. */
    lv_obj_t *stage_dialog;
    furnace_hmi_operator_page_t stage_editor_origin;
    bool stage_session_open;
    /*
     * WI-A06: the controller's check of the editors' draft. A Heating stage's duration is the
     * controller's plan (OPERATOR_MINUTES_UNKNOWN until one came); a typed one asks for a rate
     * fill (fill_stage, FURNACE_HMI_PROGRAM_CHECK_NO_FILL for none) and the note says what came
     * of it. `check_untaken` holds a draft the host has not taken yet; `check_current` says the
     * check is of the newest draft.
     */
    furnace_hmi_operator_program_checker_t program_checker;
    void *program_checker_context;
    furnace_hmi_program_draft_t check_draft;
    bool check_draft_valid;
    bool check_untaken;
    bool check_current;
    uint32_t check_number;
    furnace_hmi_program_check_t check;
    uint8_t fill_stage;
    uint32_t fill_minutes;
    char fill_note[112];
    furnace_hmi_operator_stage_set_t stage_backup;
    furnace_hmi_operator_stage_set_t stage_baseline;
    char program_editor_name[FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY];
    int pending_action;
    int pending_action_value;
    bool action_pending;
    bool trajectory_uses_program_preview;
    bool trajectory_domain_initialized;
    int64_t trajectory_domain_maximum_seconds;
    int32_t trajectory_domain_minimum_temperature_c;
    int32_t trajectory_domain_maximum_temperature_c;
    furnace_hmi_operator_action_slot_t header_actions[2];
    furnace_hmi_operator_action_slot_t nav_actions[4];
    furnace_hmi_operator_action_slot_t page_actions[64];
    furnace_hmi_operator_action_slot_t modal_actions[32];
    size_t page_action_count;
    size_t modal_action_count;
    lv_obj_t *keyboard_input;
    lv_obj_t *keyboard_hint;
    lv_obj_t *keyboard_count;
    lv_obj_t *keyboard_apply;
    lv_obj_t *keyboard_layout;
    furnace_hmi_operator_keyboard_button_t keyboard_buttons[FURNACE_HMI_OPERATOR_KEYBOARD_BUTTON_COUNT];
    size_t keyboard_button_count;
    uint8_t keyboard_mode;
    uint8_t keyboard_target;
    uint8_t keyboard_stage;
    uint8_t keyboard_shift;
    /* WI-H10: the Cyrillic (BDS) layout is a build or commissioning configuration
     * (CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD), not an operator setting. `enabled` is set once by
     * create from the build; checks may set it. `cyrillic` is the layout now shown, Latin on open. */
    bool keyboard_cyrillic_enabled;
    uint8_t keyboard_cyrillic;
    uint8_t keyboard_selected;
    uint8_t keyboard_rate_tenths;
    int32_t keyboard_minimum;
    int32_t keyboard_maximum;
    int32_t keyboard_step;
    char keyboard_value[FURNACE_HMI_OPERATOR_KEYBOARD_VALUE_CAPACITY];
    size_t keyboard_length;
    size_t keyboard_cursor;
    size_t keyboard_anchor;
    char program_name_overrides[FURNACE_HMI_OPERATOR_MAX_PROGRAMS][FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY];
    char staged_names[FURNACE_HMI_OPERATOR_MAX_STAGES][FURNACE_HMI_OPERATOR_NAME_CAPACITY];
    bool staged_name_valid[FURNACE_HMI_OPERATOR_MAX_STAGES];
    uint8_t settings_tab;
    uint8_t settings_pending_tab;
    uint8_t settings_pending_scope;
    uint8_t settings_choice_kind;
    /* Server/Bluetooth enabled by the controller; Connections is listed only then. */
    bool settings_connections_enabled;
    uint8_t settings_restart_assessment;
    uint8_t settings_restart_result;
    /* Brightness and idle dim (the display's own settings). */
    int32_t settings_saved_numeric[2];
    int32_t settings_candidate_numeric[2];
    bool settings_saved_reduced_motion;
    bool settings_candidate_reduced_motion;
    uint8_t settings_saved_running_view;
    uint8_t settings_candidate_running_view;
    /* Date format preference (0 "6 Oct 2026", 1 dots, 2 slashes, 3 month first, 4 ISO). */
    uint8_t settings_saved_date_format;
    uint8_t settings_candidate_date_format;
    /* Settings > Delete programs: the programs the confirmation named. */
    uint16_t settings_delete_pending;
    /* M21-7b, the controller's library: the library change being answered (a
     * save is sent again with the acknowledged estimate), and Settings > Delete
     * programs deleting one program at a time, by controller ID (the library can
     * change meanwhile): those still to send, and how many the controller deleted. */
    furnace_hmi_operator_request_t library_request;
    bool settings_deleting;
    uint8_t settings_deleted;
    uint8_t settings_delete_count;
    uint32_t settings_delete_ids[FURNACE_HMI_OPERATOR_MAX_PROGRAMS];
    /* M21-7b, a program Start on a controller (`library_request` holds the latest
     * Start, Confirm or Cancel too): the proposal panel is the open modal, with the
     * transaction and revision it shows; the notice of a controller transaction this
     * display has no proposal for, shown once per transaction. */
    /* M21-7b review: the program the open editor was made from, frozen (its stages, ID and base
     * revision; a listing that changes meanwhile changes nothing in the draft); the editor
     * session a save belongs to; the last complete listing, which favourites, recent programs
     * and the selection are followed from; the name of the latest Start. */
    furnace_hmi_operator_program_t editor_base;
    bool editor_base_valid;
    uint32_t editor_session;
    uint32_t save_editor_session;
    furnace_hmi_operator_program_t library_last[FURNACE_HMI_OPERATOR_MAX_PROGRAMS];
    char start_name[FURNACE_HMI_OPERATOR_PROGRAM_NAME_CAPACITY];
    bool proposal_open;
    uint32_t proposal_shown_transaction;
    uint32_t proposal_shown_revision;
    bool proposal_shown_live;
    bool proposal_shown_valid;
    bool proposal_shown_superseded;
    /* M21-7d-2 review: the curing estimate the panel drew, which a Confirm accepts, and the
     * program a Start names, which becomes the running program only when its run starts. */
    uint32_t proposal_shown_remaining_s;
    uint8_t start_program_slot;
    bool start_waiting_open;
    uint32_t start_waiting_shown;
    bool settings_saved_24_hour;
    bool settings_candidate_24_hour;
    /* Display preferences: furnace_hmi_theme_id_t and furnace_hmi_ui_language_t. */
    uint8_t settings_saved_theme;
    uint8_t settings_candidate_theme;
    uint8_t settings_saved_language;
    uint8_t settings_candidate_language;
    /* Simulated controller clock and the Set date & time dialog draft. */
    furnace_hmi_operator_clock_t clock;
    furnace_hmi_operator_clock_t clock_draft;
    furnace_hmi_operator_device_catalogue_t device_catalogue;
    /* Which controller-owned content the host supplied (furnace_hmi_operator_content_t). */
    bool library_known;
    /* Set by furnace_hmi_operator_screens_set_library: the controller's library. */
    bool library_from_controller;
    furnace_hmi_operator_library_state_t library_state;
    bool library_updating;
    bool clock_known;
    /* M21-7e: the controller reports its clock unknown (not set since its start). */
    bool clock_unset;
    /* M21-7e review: the picker's draft was changed since it opened (an unknown clock's
     * placeholder date is never sent unchanged). */
    bool clock_draft_touched;
    bool log_known;
    bool device_catalogue_known;
    bool simulated_responses;
    /* M21-7d: the limits and planning reference in effect (content's, or the controller's). */
    furnace_hmi_operator_program_limits_t program_limits;
    furnace_hmi_operator_planning_reference_t planning_reference;
    furnace_hmi_operator_setting_outcome_t setting_outcome;
    uint8_t device_tab;
    uint8_t device_filter;
    uint8_t device_page;
    uint8_t device_selected_component;
    uint8_t device_selected_task;
    bool device_component_selected;
    /* Program library for this session: the delivered library programs, then
     * programs the operator created. `library_count` is how many delivered
     * programs are listed (all of them, or none). */
    furnace_hmi_operator_program_t programs[FURNACE_HMI_OPERATOR_MAX_PROGRAMS];
    /* The program the run belongs to, from the start the controller accepted. */
    uint8_t running_program;
    /* The operator stopped the run with this controller program id: it cools
     * on Running with Start again and Return Home. */
    bool run_stopped;
    uint32_t stopped_program_id;
    furnace_hmi_operator_request_t request;
    /* Commands to a controller (no simulated answers, M21-5b). Stop has its own
     * slot. Each slot awaits the feedback for the number its last request was
     * handed over as; until then it offers no other command. */
    bool stop_requested;
    uint32_t stop_run_id;
    bool command_awaiting;
    furnace_hmi_operator_request_kind_t command_kind;
    uint32_t command_submission;
    bool stop_awaiting;
    uint32_t stop_submission;
    /* A Manual target or rate the operator changed that is not sent yet. */
    bool manual_retarget_wanted;
    /* The ended Manual session the operator left (Exit or Start new). */
    bool manual_left;
    uint32_t manual_left_run_id;
    /* M21-5c: the Faults dialog or the decision panel is the open modal; a
     * command's answer shown in it; what it showed when built; the entry a
     * fault command names; the decision countdown label. */
    bool faults_open;
    bool decision_open;
    char modal_note[112];
    uint32_t faults_signature;
    uint8_t fault_target_id;
    uint8_t fault_target_source;
    lv_obj_t *decision_time_label;
    /* The decision panel's buttons follow every observation (review H1); the fault it names. */
    lv_obj_t *decision_continue_button;
    lv_obj_t *decision_stop_button;
    uint8_t decision_shown_fault;
    /* An alert that arrived while the decision panel was open, shown when it closes (review M1). */
    uint8_t pending_alert;
    /* Manual's Faults button, made once with the page (review M2). */
    lv_obj_t *manual_faults_button;
    /* Service records confirmed this session, newest first, before the
     * controller's earlier records in Service history. */
    furnace_hmi_operator_service_record_t service_records[FURNACE_HMI_OPERATOR_SERVICE_RECORDS];
    uint8_t service_record_count;
    /* Device log: one month of history and this session's events, newest first. */
    furnace_hmi_operator_log_event_t log_events[FURNACE_HMI_OPERATOR_LOG_CAPACITY];
    uint16_t log_count;
    uint8_t log_filter;
    /* M21-7c: the controller's health and history (set_diagnostics), and a read asked for. */
    const furnace_hmi_controller_health_t *health;
    const furnace_hmi_controller_history_t *history;
    bool history_read_wanted;
    /*
     * WI-H13-c: the Device log's filters in use and the Filters dialog's draft; the List or
     * Summary view; the summarized event whose entries are listed (an entry of it); the starts
     * and runs offered, from the entries read (runs: their start and first entry, newest first).
     */
    furnace_hmi_operator_log_filters_t log_filters;
    furnace_hmi_operator_log_filters_t log_filters_draft;
    bool log_summary;
    bool log_kind_set;
    furnace_hmi_controller_history_entry_t log_kind;
    furnace_hmi_controller_history_entry_t log_kind_pending;
    uint8_t log_start_count;
    uint32_t log_starts[FURNACE_HMI_OPERATOR_LOG_CHOICES];
    uint8_t log_run_count;
    furnace_hmi_operator_log_run_t log_runs[FURNACE_HMI_OPERATOR_LOG_CHOICES];
    /*
     * WI-H13: the controller's recording settings (set_recording, or the labs' simulation), the
     * read asked for when the Recording tab opens, and the latest change and its answer.
     */
    const furnace_hmi_controller_recording_t *recording;
    furnace_hmi_controller_recording_t simulated_recording;
    bool recording_read_wanted;
    bool recording_tab_shown;
    uint8_t recording_page; /* furnace WI-J12-b: two streams per page */
    uint8_t recording_edit_stream;
    uint8_t recording_outcome_stream;
    furnace_hmi_operator_setting_outcome_t recording_outcome;
    /*
     * WI-H13: the controller's run records (set_run_records, or the labs' simulation); the listing
     * read asked for when Run history opens or is refreshed, the record asked to be opened, and
     * which part of the open record is shown (trace or stages).
     */
    const furnace_hmi_controller_run_records_t *run_records;
    const furnace_hmi_controller_run_record_t *run_record;
    furnace_hmi_controller_run_records_t simulated_run_records;
    furnace_hmi_controller_run_record_t simulated_run_record;
    bool run_records_read_wanted;
    bool run_history_shown;
    bool run_record_open_wanted;
    uint32_t run_record_open_sequence;
    bool run_record_stages_view;
    /*
     * WI-H13-c2: what the health dashboard shows beside HEALTH (set_conditions, or the labs'
     * simulation), the copy last drawn, and the open section (0 the dashboard, else section + 1).
     */
    const furnace_hmi_controller_conditions_t *conditions;
    furnace_hmi_controller_conditions_t conditions_shown;
    uint8_t health_section;
    /* With simulated answers (the lab): the log above and a health report in the controller's form. */
    furnace_hmi_controller_health_t simulated_health;
    furnace_hmi_controller_history_t simulated_history;
    furnace_hmi_controller_conditions_t simulated_conditions;
};

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_OPERATOR_SCREENS_H */
