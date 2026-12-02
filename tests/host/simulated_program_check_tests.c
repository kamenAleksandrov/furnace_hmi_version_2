/* SPDX-License-Identifier: Apache-2.0 */

/*
 * SIMULATION ONLY (WI-A06): the labs' simulated PROGRAM_CHECK answers as the furnace controller
 * does. The cases and expected values are the furnace firmware's own (tests/core/program
 * test_editing.c and test_validate.c at furnace 8523867, fixture profile A, which the labs use),
 * so the labs' editor cannot drift from the controller unnoticed.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <furnace_hmi/simulated_program_check.h>

#define C(degrees) ((int32_t)((degrees) * 10))
#define CPM(degrees) ((int32_t)((degrees) * 10))

static int failures;
static const char *scenario;

#define EXPECT(cond, check)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            failures++;                                                                            \
            (void)printf("FAIL %s: %s\n", scenario, check);                                        \
        }                                                                                          \
    } while (0)

/* Fixture profile A (furnace tests/common/program_fixture.c), no advisory duration. */
static const furnace_hmi_sim_program_limits_t profile_a = {
    .max_stages = 18U,
    .target_min_decicelsius = C(20),
    .target_max_decicelsius = C(180),
    .rate_min_decicelsius_per_min = 1,
    .rate_max_decicelsius_per_min = CPM(3),
    .curing_max_minutes = 48U * 60U,
    .recommended_curing_minutes = 0U,
};

static furnace_hmi_program_draft_t draft;
static furnace_hmi_sim_program_limits_t limits;
static furnace_hmi_program_check_answer_t answer;

/* The draft's name, NUL-terminated, cut to its capacity. */
static void set_name(const char *name)
{
    const size_t n = strlen(name) < FURNACE_HMI_PROGRAM_CHECK_NAME_CAPACITY
                         ? strlen(name)
                         : FURNACE_HMI_PROGRAM_CHECK_NAME_CAPACITY;

    (void)memcpy(draft.name, name, n);
    draft.name[n] = '\0';
}

static void init(const char *name)
{
    (void)memset(&draft, 0, sizeof(draft));
    set_name(name);
    draft.fill_stage = FURNACE_HMI_PROGRAM_CHECK_NO_FILL;
    limits = profile_a;
}

static void heating(int32_t target, int32_t rate)
{
    draft.stages[draft.stage_count++] = (furnace_hmi_program_check_stage_t){
        .kind = FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING,
        .target_decicelsius = target,
        .rate_decicelsius_per_min = rate};
}

static void hold(uint32_t minutes)
{
    draft.stages[draft.stage_count++] = (furnace_hmi_program_check_stage_t){
        .kind = FURNACE_HMI_PROGRAM_CHECK_STAGE_HOLD, .duration_minutes = minutes};
}

/* Heat 80 °C at 2.0 °C/min, Hold 30 min, Heat 150 °C at 1.0 °C/min, Hold 60 min. */
static void reference_program(void)
{
    init("Reference");
    heating(C(80), CPM(2));
    hold(30U);
    heating(C(150), CPM(1));
    hold(60U);
}

static void check(int32_t reference)
{
    (void)memset(&answer, 0xA5, sizeof(answer));
    furnace_hmi_simulator_check_program(&draft, &limits, reference, 42U, &answer);
}

static bool error_is(uint8_t reason, uint8_t field, uint8_t stage)
{
    return !answer.valid && answer.error_reason == reason && answer.error_field == field &&
           answer.error_stage == stage;
}

static void fill(int32_t reference, uint8_t stage, uint32_t minutes)
{
    draft.fill_stage = stage;
    draft.fill_minutes = minutes;
    check(reference);
}

static void plan_gives_each_stage_end_time_and_temperature(void)
{
    scenario = "plan: each stage's end time and temperature";
    reference_program();
    check(C(20));
    EXPECT(answer.number == 42U && answer.valid && answer.error_stage == 0xFFU,
           "valid, numbered");
    EXPECT(answer.planning_reference_decicelsius == C(20), "from the reference");
    EXPECT(answer.plan_count == 4U, "a point per stage");
    EXPECT(answer.plan[0].end_s == 30U * 60U && answer.plan[0].end_decicelsius == C(80), "ramp 1");
    EXPECT(answer.plan[1].end_s == 60U * 60U && answer.plan[1].end_decicelsius == C(80), "hold 1");
    EXPECT(answer.plan[2].end_s == 130U * 60U && answer.plan[2].end_decicelsius == C(150),
           "ramp 2");
    EXPECT(answer.plan[3].end_s == 190U * 60U && answer.plan[3].end_decicelsius == C(150),
           "hold 2");
    EXPECT(answer.curing_estimate_s == 190U * 60U, "the estimate is the last point");
    EXPECT(!answer.exceeds_recommended && !answer.above_maximum, "within the limits");
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_NOT_ASKED &&
               answer.fill_option_count == 0U,
           "no fill asked");
}

static void plan_rounds_each_ramp_up(void)
{
    scenario = "plan: each ramp rounded up to seconds";
    init("Round");
    heating(C(20) + 1, 7);
    heating(C(20) + 2, 3);
    check(C(20));
    EXPECT(answer.plan[0].end_s == 9U && answer.plan[1].end_s == 29U, "9 s then 20 s");
}

static void plan_from_above_first_target(void)
{
    scenario = "plan: from above the first target";
    reference_program();
    check(C(95));
    EXPECT(answer.plan[0].end_s == 0U && answer.plan[0].end_decicelsius == C(80), "no ramp time");
    EXPECT(answer.plan[2].end_s == (30U + 70U) * 60U, "the next ramp from the preceding target");
}

static void plan_follows_out_of_range_values(void)
{
    scenario = "plan: present with a value out of range";
    reference_program();
    draft.stages[2].target_decicelsius = C(190); /* above the maximum */
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM, FURNACE_HMI_PROGRAM_FIELD_TARGET, 2U),
           "the target's error");
    EXPECT(answer.plan_count == 4U && answer.plan[2].end_s == 170U * 60U, /* 80 -> 190 °C */
           "the preview follows the edit");
    EXPECT(!answer.exceeds_recommended && !answer.above_maximum, "no flags after another error");
}

static void plan_absent_when_unplannable(void)
{
    scenario = "plan: none without a plannable structure";
    reference_program();
    draft.stages[2].rate_decicelsius_per_min = 0;
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_BELOW_MINIMUM, FURNACE_HMI_PROGRAM_FIELD_RATE, 2U),
           "rate 0 below the minimum");
    EXPECT(answer.plan_count == 0U && answer.curing_estimate_s == 0U, "no plan, no estimate");

    init("Hold first");
    hold(10U);
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_NO_PRECEDING_HEATING,
                    FURNACE_HMI_PROGRAM_FIELD_STAGE_KIND, 0U),
           "a Hold first");
    EXPECT(answer.plan_count == 0U, "no plan");

    init("Empty");
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_EMPTY, FURNACE_HMI_PROGRAM_FIELD_STAGE_COUNT, 0xFFU),
           "no stages");
    EXPECT(answer.plan_count == 0U, "no plan");

    reference_program();
    draft.stages[1].kind = 7U;
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_UNKNOWN_KIND, FURNACE_HMI_PROGRAM_FIELD_STAGE_KIND,
                    1U),
           "an unknown kind");
    EXPECT(answer.plan_count == 0U, "no plan");
}

static void validation_in_the_controller_order(void)
{
    scenario = "validation: the controller's order";
    reference_program();
    draft.stages[0].target_decicelsius = C(10);
    draft.stages[2].rate_decicelsius_per_min = CPM(4);
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_BELOW_MINIMUM, FURNACE_HMI_PROGRAM_FIELD_TARGET, 0U),
           "the first stage's first error");

    reference_program();
    draft.stages[2].target_decicelsius = C(80);
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_NOT_INCREASING, FURNACE_HMI_PROGRAM_FIELD_TARGET, 2U),
           "not above the preceding target");

    reference_program();
    draft.stages[2].rate_decicelsius_per_min = CPM(3) + 1;
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM, FURNACE_HMI_PROGRAM_FIELD_RATE, 2U),
           "rate above the maximum");

    reference_program();
    draft.stages[1].duration_minutes = 0U;
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_BELOW_MINIMUM,
                    FURNACE_HMI_PROGRAM_FIELD_HOLD_DURATION, 1U),
           "a Hold of 0 minutes");

    reference_program();
    draft.stages[3].duration_minutes = 48U * 60U + 1U;
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM,
                    FURNACE_HMI_PROGRAM_FIELD_HOLD_DURATION, 3U),
           "a Hold above the maximum");

    reference_program();
    limits.max_stages = 3U;
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_EXCEEDS_LIMIT,
                    FURNACE_HMI_PROGRAM_FIELD_STAGE_COUNT, 0xFFU),
           "more stages than the model allows");
}

static void name_rules(void)
{
    scenario = "validation: the name";
    reference_program();
    draft.name[0] = '\0';
    check(C(20));
    EXPECT(answer.valid, "an empty name is not checked");

    reference_program();
    set_name(" \xC2\xA0 ");
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_BLANK, FURNACE_HMI_PROGRAM_FIELD_NAME, 0xFFU),
           "whitespace only");

    reference_program();
    set_name("0123456789012345678901234567890"); /* 31 */
    check(C(20));
    EXPECT(answer.valid, "31 code points");
    set_name("\xD0\x9F\xD1\x80\xD0\xBE\xD0\xB3\xD1\x80\xD0\xB0\xD0\xBC\xD0\xB0");
    check(C(20));
    EXPECT(answer.valid, "Cyrillic");
    set_name("01234567890123456789012345678901"); /* 32 */
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_TOO_LONG, FURNACE_HMI_PROGRAM_FIELD_NAME, 0xFFU),
           "32 code points");
    set_name("A\tB");
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_INVALID_CHARACTER, FURNACE_HMI_PROGRAM_FIELD_NAME,
                    0xFFU),
           "a control character");
    set_name("A\xC0\x80");
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_INVALID_ENCODING, FURNACE_HMI_PROGRAM_FIELD_NAME,
                    0xFFU),
           "an overlong sequence");
    EXPECT(answer.plan_count == 4U, "the plan still follows the stages");
}

static void duration_assessment(void)
{
    scenario = "assessment: recommended and maximum";
    reference_program(); /* 190 min from 20 °C */
    limits.recommended_curing_minutes = 190U;
    check(C(20));
    EXPECT(answer.valid && !answer.exceeds_recommended, "at the advisory duration");
    limits.recommended_curing_minutes = 189U;
    check(C(20));
    EXPECT(answer.valid && answer.exceeds_recommended && !answer.above_maximum,
           "above it: VALID, the acknowledgement needed");

    limits.recommended_curing_minutes = 0U;
    limits.curing_max_minutes = 189U;
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_ABOVE_MAXIMUM,
                    FURNACE_HMI_PROGRAM_FIELD_CURING_DURATION, 0xFFU),
           "above the maximum: INVALID");
    EXPECT(answer.above_maximum && answer.exceeds_recommended, "both flags");
    EXPECT(answer.curing_estimate_s == 190U * 60U && answer.plan_count == 4U, "estimate and plan");

    limits.curing_max_minutes = 48U * 60U;
    limits.recommended_curing_minutes = 48U * 60U + 1U; /* configuration above the maximum */
    check(C(20));
    EXPECT(error_is(FURNACE_HMI_PROGRAM_REASON_INVALID_ADVISORY, FURNACE_HMI_PROGRAM_FIELD_LIMITS,
                    0xFFU) &&
               !answer.exceeds_recommended && !answer.above_maximum && answer.plan_count == 4U,
           "an advisory above the maximum: the controller's configuration error, no flags");
    limits.recommended_curing_minutes = 0U;
    check(C(100)); /* the first ramp takes nothing; 30 + 70 + 60 min */
    EXPECT(answer.curing_estimate_s == 160U * 60U, "from another planning reference");
}

static void fill_cases(void)
{
    scenario = "fill: exact";
    reference_program();
    fill(C(20), 0U, 30U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_EXACT && answer.fill_option_count == 1U &&
               answer.fill_from_decicelsius == C(20) &&
               answer.fill_options[0].rate_decicelsius_per_min == CPM(2) &&
               answer.fill_options[0].stage_s == 30U * 60U,
           "2.0 °C/min");

    scenario = "fill: nearest, faster first";
    fill(C(20), 0U, 250U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_NEAREST && answer.fill_option_count == 2U &&
               answer.fill_options[0].rate_decicelsius_per_min == 3 &&
               answer.fill_options[0].stage_s == 200U * 60U &&
               answer.fill_options[1].rate_decicelsius_per_min == 2 &&
               answer.fill_options[1].stage_s == 300U * 60U,
           "0.3 then 0.2");

    scenario = "fill: from the preceding Heating target";
    fill(C(20), 2U, 35U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_EXACT &&
               answer.fill_from_decicelsius == C(80) &&
               answer.fill_options[0].rate_decicelsius_per_min == CPM(2) &&
               answer.fill_options[0].stage_s == 35U * 60U,
           "from 80 °C");

    scenario = "fill: within the limits";
    fill(C(20), 2U, 23U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_NEAREST && answer.fill_option_count == 1U &&
               answer.fill_options[0].rate_decicelsius_per_min == CPM(3) &&
               answer.fill_options[0].stage_s == (700U * 60U + 29U) / 30U,
           "3.1 left out");
    fill(C(20), 2U, 10000U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_NEAREST && answer.fill_option_count == 1U &&
               answer.fill_options[0].rate_decicelsius_per_min == 1 &&
               answer.fill_options[0].stage_s == 700U * 60U,
           "only 0.1");
    fill(C(20), 0U, 19U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_OUT_OF_LIMITS &&
               answer.fill_option_count == 0U,
           "nothing fits");
    limits.rate_min_decicelsius_per_min = 5;
    fill(C(20), 0U, 130U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_NEAREST && answer.fill_option_count == 1U &&
               answer.fill_options[0].rate_decicelsius_per_min == 5,
           "the model's minimum");
    limits.rate_max_decicelsius_per_min = 15;
    fill(C(20), 0U, 30U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_OUT_OF_LIMITS, "an exact rate beyond");

    scenario = "fill: refused";
    reference_program();
    fill(C(20), 1U, 30U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_INVALID_STAGE &&
               answer.fill_from_decicelsius == 0,
           "a Hold");
    fill(C(20), 4U, 30U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_INVALID_STAGE, "past the last stage");
    fill(C(80), 0U, 30U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_NO_RISE &&
               answer.fill_from_decicelsius == C(80),
           "starts at its target");
    fill(C(20), 0U, 0U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_INVALID_DURATION &&
               answer.fill_option_count == 0U,
           "0 minutes");

    scenario = "fill: the stage's own rate and later stages not read";
    reference_program();
    draft.stages[0].rate_decicelsius_per_min = 0;
    draft.stages[2].rate_decicelsius_per_min = 0;
    draft.stages[3].duration_minutes = 0U;
    fill(C(20), 0U, 30U);
    EXPECT(answer.fill_result == FURNACE_HMI_PROGRAM_FILL_EXACT &&
               answer.fill_options[0].rate_decicelsius_per_min == CPM(2),
           "exact");
}

int main(void)
{
    plan_gives_each_stage_end_time_and_temperature();
    plan_rounds_each_ramp_up();
    plan_from_above_first_target();
    plan_follows_out_of_range_values();
    plan_absent_when_unplannable();
    validation_in_the_controller_order();
    name_rules();
    duration_assessment();
    fill_cases();
    if (failures != 0) {
        (void)printf("simulated program check: %d failure(s)\n", failures);
        return 1;
    }
    (void)printf("simulated program check: all passed\n");
    return 0;
}
