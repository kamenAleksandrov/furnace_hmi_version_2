/* SPDX-License-Identifier: Apache-2.0 */

/*
 * SIMULATION ONLY (WI-A06). The labs' answer to PROGRAM_CHECK, as the furnace controller gives it
 * at furnace 8523867: core/program furnace_program_validate (the order of its checks),
 * furnace_program_assess_duration from the first stage, furnace_program_plan and
 * furnace_program_fill_rate, put together as app/api/src/program_check.c does. An empty name
 * stands for one that is valid (not checked). The screens never use this: they show the
 * controller's answer. tests/host/simulated_program_check_tests.c holds the firmware's cases.
 */

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <furnace_hmi/simulated_program_check.h>

#define NAME_MAX_CODE_POINTS 31U
#define UNICODE_MAX_SCALAR 0x10FFFFU
#define SECONDS_PER_MINUTE 60U

typedef struct {
    uint8_t reason;
    uint8_t field;
    uint8_t stage;
} sim_error_t;

static bool fail(sim_error_t *e, uint8_t reason, uint8_t field, uint8_t stage)
{
    e->reason = reason;
    e->field = field;
    e->stage = stage;
    return false;
}

/* One UTF-8 scalar value, as core/program decodes it. */
static bool decode_utf8(const unsigned char *bytes, size_t length, size_t *pos, uint32_t *value)
{
    const uint32_t lead = bytes[*pos];
    uint32_t decoded;
    uint32_t minimum;
    size_t continuation;

    if (lead < 0x80U) {
        *value = lead;
        *pos += 1U;
        return true;
    }
    if (lead >= 0xC2U && lead <= 0xDFU) {
        continuation = 1U;
        decoded = lead & 0x1FU;
        minimum = 0x80U;
    } else if (lead >= 0xE0U && lead <= 0xEFU) {
        continuation = 2U;
        decoded = lead & 0x0FU;
        minimum = 0x800U;
    } else if (lead >= 0xF0U && lead <= 0xF4U) {
        continuation = 3U;
        decoded = lead & 0x07U;
        minimum = 0x10000U;
    } else {
        return false;
    }
    if ((length - *pos) <= continuation) {
        return false;
    }
    for (size_t i = 1U; i <= continuation; i++) {
        const uint32_t byte = bytes[*pos + i];

        if ((byte & 0xC0U) != 0x80U) {
            return false;
        }
        decoded = (decoded << 6) | (byte & 0x3FU);
    }
    if (decoded < minimum || decoded > UNICODE_MAX_SCALAR ||
        (decoded >= 0xD800U && decoded <= 0xDFFFU)) {
        return false;
    }
    *value = decoded;
    *pos += 1U + continuation;
    return true;
}

static bool is_prohibited(uint32_t cp)
{
    return cp <= 0x1FU || (cp >= 0x7FU && cp <= 0x9FU) || cp == 0x2028U || cp == 0x2029U ||
           (cp >= 0xFDD0U && cp <= 0xFDEFU) || (cp & 0xFFFEU) == 0xFFFEU;
}

static bool is_whitespace(uint32_t cp)
{
    return cp == 0x20U || cp == 0xA0U || cp == 0x1680U || (cp >= 0x2000U && cp <= 0x200AU) ||
           cp == 0x202FU || cp == 0x205FU || cp == 0x3000U;
}

static uint8_t name_reason(const char *name)
{
    const unsigned char *bytes = (const unsigned char *)name;
    const size_t length = strlen(name);
    size_t pos = 0U;
    uint32_t code_points = 0U;
    bool blank = true;

    if (length == 0U) {
        return FURNACE_HMI_PROGRAM_REASON_NONE; /* not checked (the controller's "-") */
    }
    while (pos < length) {
        uint32_t cp;

        if (!decode_utf8(bytes, length, &pos, &cp)) {
            return FURNACE_HMI_PROGRAM_REASON_INVALID_ENCODING;
        }
        if (is_prohibited(cp)) {
            return FURNACE_HMI_PROGRAM_REASON_INVALID_CHARACTER;
        }
        code_points++;
        if (code_points > NAME_MAX_CODE_POINTS) {
            return FURNACE_HMI_PROGRAM_REASON_TOO_LONG;
        }
        if (!is_whitespace(cp)) {
            blank = false;
        }
    }
    return blank ? FURNACE_HMI_PROGRAM_REASON_BLANK : FURNACE_HMI_PROGRAM_REASON_NONE;
}

/* furnace_program_validate: name, stage count, then each stage in order. */
static bool validate(const furnace_hmi_program_draft_t *d, const furnace_hmi_sim_program_limits_t *l,
                     sim_error_t *e)
{
    const uint8_t name = name_reason(d->name);
    bool heated = false;
    int32_t previous = 0;

    if (name != FURNACE_HMI_PROGRAM_REASON_NONE) {
        return fail(e, name, FURNACE_HMI_PROGRAM_FIELD_NAME, FURNACE_HMI_PROGRAM_CHECK_NO_STAGE);
    }
    if (d->stage_count == 0U) {
        return fail(e, FURNACE_HMI_PROGRAM_REASON_EMPTY, FURNACE_HMI_PROGRAM_FIELD_STAGE_COUNT,
                    FURNACE_HMI_PROGRAM_CHECK_NO_STAGE);
    }
    if (d->stage_count > FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES) {
        return fail(e, FURNACE_HMI_PROGRAM_REASON_EXCEEDS_CAPACITY,
                    FURNACE_HMI_PROGRAM_FIELD_STAGE_COUNT, FURNACE_HMI_PROGRAM_CHECK_NO_STAGE);
    }
    if (d->stage_count > l->max_stages) {
        return fail(e, FURNACE_HMI_PROGRAM_REASON_EXCEEDS_LIMIT,
                    FURNACE_HMI_PROGRAM_FIELD_STAGE_COUNT, FURNACE_HMI_PROGRAM_CHECK_NO_STAGE);
    }
    for (uint8_t i = 0U; i < d->stage_count; i++) {
        const furnace_hmi_program_check_stage_t *s = &d->stages[i];

        if (s->kind == FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING) {
            const int32_t t = s->target_decicelsius;
            const int32_t r = s->rate_decicelsius_per_min;

            if (t < l->target_min_decicelsius) {
                return fail(e, FURNACE_HMI_PROGRAM_REASON_BELOW_MINIMUM,
                            FURNACE_HMI_PROGRAM_FIELD_TARGET, i);
            }
            if (t > l->target_max_decicelsius) {
                return fail(e, FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM,
                            FURNACE_HMI_PROGRAM_FIELD_TARGET, i);
            }
            if (heated && t <= previous) {
                return fail(e, FURNACE_HMI_PROGRAM_REASON_NOT_INCREASING,
                            FURNACE_HMI_PROGRAM_FIELD_TARGET, i);
            }
            if (r < l->rate_min_decicelsius_per_min) {
                return fail(e, FURNACE_HMI_PROGRAM_REASON_BELOW_MINIMUM,
                            FURNACE_HMI_PROGRAM_FIELD_RATE, i);
            }
            if (r > l->rate_max_decicelsius_per_min) {
                return fail(e, FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM,
                            FURNACE_HMI_PROGRAM_FIELD_RATE, i);
            }
            heated = true;
            previous = t;
        } else if (s->kind == FURNACE_HMI_PROGRAM_CHECK_STAGE_HOLD) {
            if (!heated) {
                return fail(e, FURNACE_HMI_PROGRAM_REASON_NO_PRECEDING_HEATING,
                            FURNACE_HMI_PROGRAM_FIELD_STAGE_KIND, i);
            }
            if (s->duration_minutes < 1U) {
                return fail(e, FURNACE_HMI_PROGRAM_REASON_BELOW_MINIMUM,
                            FURNACE_HMI_PROGRAM_FIELD_HOLD_DURATION, i);
            }
            if (s->duration_minutes > l->curing_max_minutes) {
                return fail(e, FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM,
                            FURNACE_HMI_PROGRAM_FIELD_HOLD_DURATION, i);
            }
        } else {
            return fail(e, FURNACE_HMI_PROGRAM_REASON_UNKNOWN_KIND,
                        FURNACE_HMI_PROGRAM_FIELD_STAGE_KIND, i);
        }
    }
    return true;
}

/* The one Heating duration formula (PROF-06): the ramp rounded up to seconds; none without a rise. */
static uint64_t heating_seconds(int64_t from, int64_t target, int64_t rate)
{
    if (target <= from) {
        return 0U;
    }
    return (((uint64_t)(target - from) * SECONDS_PER_MINUTE) + (uint64_t)rate - 1U) /
           (uint64_t)rate;
}

static uint32_t saturated_s(uint64_t seconds)
{
    return (seconds > UINT32_MAX) ? UINT32_MAX : (uint32_t)seconds;
}

/* furnace_program_plan: false when the structure cannot be planned. */
static bool plan(const furnace_hmi_program_draft_t *d, int32_t start,
                 uint64_t ends[FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES],
                 int32_t temps[FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES])
{
    int64_t from = start;
    bool heated = false;
    uint64_t elapsed = 0U;

    if (d->stage_count == 0U || d->stage_count > FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES) {
        return false;
    }
    for (uint8_t i = 0U; i < d->stage_count; i++) {
        const furnace_hmi_program_check_stage_t *s = &d->stages[i];

        if (s->kind == FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING) {
            if (s->rate_decicelsius_per_min < 1) {
                return false;
            }
            elapsed += heating_seconds(from, s->target_decicelsius, s->rate_decicelsius_per_min);
            from = s->target_decicelsius;
            heated = true;
        } else if (s->kind == FURNACE_HMI_PROGRAM_CHECK_STAGE_HOLD) {
            if (!heated) {
                return false;
            }
            elapsed += (uint64_t)s->duration_minutes * SECONDS_PER_MINUTE;
        } else {
            return false;
        }
        ends[i] = elapsed;
        temps[i] = (int32_t)from;
    }
    return true;
}

static void offer(furnace_hmi_program_check_answer_t *a, const furnace_hmi_sim_program_limits_t *l,
                  int64_t from, int64_t target, int64_t rate)
{
    if (rate < l->rate_min_decicelsius_per_min || rate > l->rate_max_decicelsius_per_min) {
        return;
    }
    a->fill_options[a->fill_option_count].rate_decicelsius_per_min = (int32_t)rate;
    a->fill_options[a->fill_option_count].stage_s = saturated_s(heating_seconds(from, target, rate));
    a->fill_option_count++;
}

/* furnace_program_fill_rate. */
static void fill_rate(const furnace_hmi_program_draft_t *d, const furnace_hmi_sim_program_limits_t *l,
                      int32_t start, furnace_hmi_program_check_answer_t *a)
{
    const uint8_t index = d->fill_stage;
    int64_t from = start;
    int64_t target;
    int64_t rise;
    int64_t quotient;

    if (index >= d->stage_count || index >= FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES ||
        d->stages[index].kind != FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING) {
        a->fill_result = FURNACE_HMI_PROGRAM_FILL_INVALID_STAGE;
        return;
    }
    for (uint8_t i = 0U; i < index; i++) {
        if (d->stages[i].kind == FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING) {
            from = d->stages[i].target_decicelsius;
        }
    }
    a->fill_from_decicelsius = (int32_t)from;
    target = d->stages[index].target_decicelsius;
    if (d->fill_minutes == 0U) {
        a->fill_result = FURNACE_HMI_PROGRAM_FILL_INVALID_DURATION;
        return;
    }
    if (target <= from) {
        a->fill_result = FURNACE_HMI_PROGRAM_FILL_NO_RISE;
        return;
    }
    rise = target - from;
    quotient = rise / (int64_t)d->fill_minutes;
    if (rise % (int64_t)d->fill_minutes == 0) {
        offer(a, l, from, target, quotient);
        a->fill_result = (a->fill_option_count > 0U) ? FURNACE_HMI_PROGRAM_FILL_EXACT
                                                     : FURNACE_HMI_PROGRAM_FILL_OUT_OF_LIMITS;
        return;
    }
    offer(a, l, from, target, quotient + 1); /* faster first */
    if (quotient >= 1) {
        offer(a, l, from, target, quotient);
    }
    a->fill_result = (a->fill_option_count > 0U) ? FURNACE_HMI_PROGRAM_FILL_NEAREST
                                                 : FURNACE_HMI_PROGRAM_FILL_OUT_OF_LIMITS;
}

void furnace_hmi_simulator_check_program(const furnace_hmi_program_draft_t *draft,
                                         const furnace_hmi_sim_program_limits_t *limits,
                                         int32_t planning_reference_decicelsius, uint32_t number,
                                         furnace_hmi_program_check_answer_t *answer)
{
    sim_error_t error = {FURNACE_HMI_PROGRAM_REASON_NONE, FURNACE_HMI_PROGRAM_FIELD_NONE,
                         FURNACE_HMI_PROGRAM_CHECK_NO_STAGE};
    uint64_t ends[FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES];
    int32_t temps[FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES];
    const bool plannable = plan(draft, planning_reference_decicelsius, ends, temps);

    (void)memset(answer, 0, sizeof(*answer));
    answer->number = number;
    answer->planning_reference_decicelsius = planning_reference_decicelsius;

    /* furnace_program_assess_duration from the first stage, without an acknowledgement. */
    if (validate(draft, limits, &error)) {
        const uint64_t total = ends[draft->stage_count - 1U]; /* a valid draft is plannable */
        const uint64_t maximum = (uint64_t)limits->curing_max_minutes * SECONDS_PER_MINUTE;
        const uint64_t recommended =
            (limits->recommended_curing_minutes == 0U)
                ? maximum
                : (uint64_t)limits->recommended_curing_minutes * SECONDS_PER_MINUTE;

        if (limits->recommended_curing_minutes > limits->curing_max_minutes) {
            (void)fail(&error, FURNACE_HMI_PROGRAM_REASON_INVALID_ADVISORY,
                       FURNACE_HMI_PROGRAM_FIELD_LIMITS, FURNACE_HMI_PROGRAM_CHECK_NO_STAGE);
        } else {
            answer->exceeds_recommended = total > recommended;
            if (total > maximum) {
                (void)fail(&error, FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM,
                           FURNACE_HMI_PROGRAM_FIELD_CURING_DURATION,
                           FURNACE_HMI_PROGRAM_CHECK_NO_STAGE);
                answer->above_maximum = true;
            }
        }
    }
    answer->valid = (error.reason == FURNACE_HMI_PROGRAM_REASON_NONE);
    answer->error_reason = error.reason;
    answer->error_field = error.field;
    answer->error_stage = error.stage;

    if (plannable) {
        answer->plan_count = draft->stage_count;
        for (uint8_t i = 0U; i < draft->stage_count; i++) {
            answer->plan[i].end_s = saturated_s(ends[i]);
            answer->plan[i].end_decicelsius = temps[i];
        }
        answer->curing_estimate_s = answer->plan[draft->stage_count - 1U].end_s;
    }
    if (draft->fill_stage != FURNACE_HMI_PROGRAM_CHECK_NO_FILL) {
        fill_rate(draft, limits, planning_reference_decicelsius, answer);
    }
}
