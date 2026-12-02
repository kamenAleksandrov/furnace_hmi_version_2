/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_SIMULATED_PROGRAM_CHECK_H
#define FURNACE_HMI_SIMULATED_PROGRAM_CHECK_H

#include <stdint.h>

#include <furnace_hmi/program_check_model.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * SIMULATION ONLY (WI-A06). The labs' simulated controller answers PROGRAM_CHECK as the furnace
 * controller does (furnace core/program validation, assessment, plan and rate fill, and
 * app/api/src/program_check.c), so the labs' editor behaves as against the controller. The
 * operator screens never compute any of this: they show the answer, from the controller on a
 * link or from this simulation in the labs. tests/host/simulated_program_check_tests.c pins it to
 * the firmware's own test cases.
 */

/** The controller's program limits and advisory duration (CAPABILITIES; fixture profile A). */
typedef struct {
    uint8_t max_stages;
    int32_t target_min_decicelsius;
    int32_t target_max_decicelsius;
    int32_t rate_min_decicelsius_per_min;
    int32_t rate_max_decicelsius_per_min;
    uint32_t curing_max_minutes;
    /** 0: no separate advisory duration (the maximum). */
    uint32_t recommended_curing_minutes;
} furnace_hmi_sim_program_limits_t;

/** Answer check `number` of draft as the controller would, from the planning reference. */
void furnace_hmi_simulator_check_program(const furnace_hmi_program_draft_t *draft,
                                         const furnace_hmi_sim_program_limits_t *limits,
                                         int32_t planning_reference_decicelsius, uint32_t number,
                                         furnace_hmi_program_check_answer_t *answer);

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_SIMULATED_PROGRAM_CHECK_H */
