/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_PROGRAM_CHECK_MODEL_H
#define FURNACE_HMI_PROGRAM_CHECK_MODEL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The controller's check of an unsaved program draft (WI-A06; furnace controller interface
 * "Editing helpers", PROGRAM_CHECK and PROGRAM_CHECK_RESULT; owner decisions 2026-12-02, furnace
 * prompts/53). The editor sends its draft; the controller answers with the first error as Save
 * would report it, the curing estimate and its flags, the preview curve and, when asked, the rate
 * that gives one Heating stage a wanted duration. Plain data (ADR-0003) shared by the client,
 * which fills it, the labs' simulated controller, which answers like the controller, and the
 * presentation, which shows it. Codes and units as received: temperatures in 0.1 °C, rates in
 * 0.1 °C/min, durations in seconds.
 */

/** Stages of one draft (the controller's limit on the wire). */
#define FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES 18U
/** Name bytes of one draft, UTF-8, without the terminator (wire format). */
#define FURNACE_HMI_PROGRAM_CHECK_NAME_CAPACITY 124U
/** fill_stage when no rate is to be filled (FURNACE_WIRE_PROGRAM_CHECK_NO_FILL). */
#define FURNACE_HMI_PROGRAM_CHECK_NO_FILL 0xFFU
/**
 * refusal of a draft the client cannot send: the wire refuses it (a stage kind other than Heating
 * or Hold, a name that is not strict UTF-8). The editor never makes one; it is not sent.
 */
#define FURNACE_HMI_PROGRAM_CHECK_UNSENDABLE 0xFFU
/** error_stage when the error is not a stage's. */
#define FURNACE_HMI_PROGRAM_CHECK_NO_STAGE 0xFFU

/* Validation error fields and reasons: furnace core/program codes, as on the wire. */
typedef enum {
    FURNACE_HMI_PROGRAM_FIELD_NONE = 0,
    FURNACE_HMI_PROGRAM_FIELD_ARGUMENTS = 1,
    FURNACE_HMI_PROGRAM_FIELD_LIMITS = 2,
    FURNACE_HMI_PROGRAM_FIELD_NAME = 3,
    FURNACE_HMI_PROGRAM_FIELD_STAGE_COUNT = 4,
    FURNACE_HMI_PROGRAM_FIELD_STAGE_KIND = 5,
    FURNACE_HMI_PROGRAM_FIELD_TARGET = 6,
    FURNACE_HMI_PROGRAM_FIELD_RATE = 7,
    FURNACE_HMI_PROGRAM_FIELD_HOLD_DURATION = 8,
    FURNACE_HMI_PROGRAM_FIELD_CURING_DURATION = 9,
    FURNACE_HMI_PROGRAM_FIELD_START_STAGE = 10,
} furnace_hmi_program_field_t;

typedef enum {
    FURNACE_HMI_PROGRAM_REASON_NONE = 0,
    FURNACE_HMI_PROGRAM_REASON_NULL_ARGUMENT = 1,
    FURNACE_HMI_PROGRAM_REASON_INVALID_LIMITS = 2,
    FURNACE_HMI_PROGRAM_REASON_EMPTY = 3,
    FURNACE_HMI_PROGRAM_REASON_BLANK = 4,
    FURNACE_HMI_PROGRAM_REASON_NOT_TERMINATED = 5,
    FURNACE_HMI_PROGRAM_REASON_INVALID_CHARACTER = 6,
    FURNACE_HMI_PROGRAM_REASON_EXCEEDS_CAPACITY = 7,
    FURNACE_HMI_PROGRAM_REASON_EXCEEDS_LIMIT = 8,
    FURNACE_HMI_PROGRAM_REASON_UNKNOWN_KIND = 9,
    FURNACE_HMI_PROGRAM_REASON_NO_PRECEDING_HEATING = 10,
    FURNACE_HMI_PROGRAM_REASON_NOT_INCREASING = 11,
    FURNACE_HMI_PROGRAM_REASON_BELOW_MINIMUM = 12,
    FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM = 13,
    FURNACE_HMI_PROGRAM_REASON_INVALID_ENCODING = 14,
    FURNACE_HMI_PROGRAM_REASON_TOO_LONG = 15,
    FURNACE_HMI_PROGRAM_REASON_INVALID_ADVISORY = 16,
    FURNACE_HMI_PROGRAM_REASON_ACKNOWLEDGMENT_REQUIRED = 17,
} furnace_hmi_program_reason_t;

/** Stage kinds (controller interface: Program library). */
#define FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING 1U
#define FURNACE_HMI_PROGRAM_CHECK_STAGE_HOLD 2U

/**
 * One draft stage (PROGRAM_SAVE layout): Heating has a target and a rate, Hold a duration; the
 * client sends the other fields as 0, whatever the editor holds in them.
 */
typedef struct {
    uint8_t kind;
    int32_t target_decicelsius;
    int32_t rate_decicelsius_per_min;
    uint32_t duration_minutes;
} furnace_hmi_program_check_stage_t;

/** The draft to check, and optionally the Heating stage whose rate is to be filled. */
typedef struct {
    /** NUL-terminated; empty: the name is not checked. */
    char name[FURNACE_HMI_PROGRAM_CHECK_NAME_CAPACITY + 1U];
    uint8_t stage_count;
    furnace_hmi_program_check_stage_t stages[FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES];
    /** 0-based Heating stage to fill, or FURNACE_HMI_PROGRAM_CHECK_NO_FILL. */
    uint8_t fill_stage;
    /** The wanted ramp duration of fill_stage, in minutes. */
    uint32_t fill_minutes;
} furnace_hmi_program_draft_t;

/** PROGRAM_CHECK_RESULT fill_result. */
typedef enum {
    FURNACE_HMI_PROGRAM_FILL_NOT_ASKED = 0,
    FURNACE_HMI_PROGRAM_FILL_EXACT = 1,
    FURNACE_HMI_PROGRAM_FILL_NEAREST = 2,
    FURNACE_HMI_PROGRAM_FILL_INVALID_STAGE = 3,
    FURNACE_HMI_PROGRAM_FILL_NO_RISE = 4,
    FURNACE_HMI_PROGRAM_FILL_OUT_OF_LIMITS = 5,
    FURNACE_HMI_PROGRAM_FILL_INVALID_DURATION = 6,
} furnace_hmi_program_fill_result_t;

/** A rate the controller offers for the wanted duration, and the ramp it gives. */
typedef struct {
    int32_t rate_decicelsius_per_min;
    uint32_t stage_s;
} furnace_hmi_program_rate_option_t;

/** One stage's planned end in the preview: cumulative curing seconds and the stage's end temperature. */
typedef struct {
    uint32_t end_s;
    int32_t end_decicelsius;
} furnace_hmi_program_plan_point_t;

/** The controller's answer to one check, as received (PROGRAM_CHECK_RESULT). */
typedef struct {
    /** The check it answers (furnace_hmi_program_check_t.asked when it was sent). */
    uint32_t number;
    /** VALID: no error (a duration above the recommended one is VALID with exceeds_recommended). */
    bool valid;
    /** furnace core/program reason and field codes, as PROGRAM_SAVE_RESULT reports them. */
    uint8_t error_reason;
    uint8_t error_field;
    /** 0-based, or FURNACE_HMI_PROGRAM_CHECK_NO_STAGE. */
    uint8_t error_stage;
    /** The planning reference the plan and the fill start from (PROG-13). */
    int32_t planning_reference_decicelsius;
    uint32_t curing_estimate_s;
    bool exceeds_recommended;
    bool above_maximum;
    /** furnace_hmi_program_fill_result_t. */
    uint8_t fill_result;
    /** The filled stage's planned start. */
    int32_t fill_from_decicelsius;
    /** EXACT: one; NEAREST: the faster rate first, then the slower, those within the limits. */
    uint8_t fill_option_count;
    furnace_hmi_program_rate_option_t fill_options[2];
    /** One per stage, or none when the draft's structure cannot be planned; starts at (0, reference). */
    uint8_t plan_count;
    furnace_hmi_program_plan_point_t plan[FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES];
} furnace_hmi_program_check_answer_t;

/** Where the newest check asked for stands. */
typedef enum {
    /** No check asked in this controller session. */
    FURNACE_HMI_PROGRAM_CHECK_IDLE = 0,
    /** Asked, not yet answered (waiting to be sent, or sent). */
    FURNACE_HMI_PROGRAM_CHECK_PENDING,
    /** answer is the newest check's. */
    FURNACE_HMI_PROGRAM_CHECK_ANSWERED,
    /** No answer in time: the controller is not answering; the check is asked again meanwhile. */
    FURNACE_HMI_PROGRAM_CHECK_UNANSWERED,
    /** The controller refused the check (refusal: the COMMAND_REJECTED reason); not asked again. */
    FURNACE_HMI_PROGRAM_CHECK_REFUSED,
} furnace_hmi_program_check_state_t;

/**
 * The editor's view of the checks: the newest one asked and where it stands, and the newest answer
 * received. While a newer check is pending or unanswered, `answer` is an older draft's: the
 * presentation shows it as stale (owner 2026-12-02: keep editing, mark stale).
 */
typedef struct {
    /** The newest check asked (never 0 once asked). */
    uint32_t asked;
    /** furnace_hmi_program_check_state_t of `asked`. */
    uint8_t state;
    /** REFUSED: the COMMAND_REJECTED reason, or FURNACE_HMI_PROGRAM_CHECK_UNSENDABLE. */
    uint8_t refusal;
    /** An answer was received in this controller session. */
    bool answer_known;
    furnace_hmi_program_check_answer_t answer;
} furnace_hmi_program_check_t;

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_PROGRAM_CHECK_MODEL_H */
