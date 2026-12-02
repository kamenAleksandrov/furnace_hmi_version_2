/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_ZEPHYR_CONTROLLER_LINK_H
#define FURNACE_HMI_ZEPHYR_CONTROLLER_LINK_H

#include <stdbool.h>
#include <stdint.h>

#include <furnace_hmi/controller_library.h>
#include <furnace_hmi/controller_observation.h>
#include <furnace_hmi/diagnostics_model.h>
#include <furnace_hmi/program_check_model.h>

/**
 * Start the link thread: the controller client on the controller-link UART.
 * Returns 0, or a negative error when the UART is not ready.
 */
int furnace_hmi_controller_link_start(void);

/**
 * Copy the newest published observation into out when it is newer than
 * *seen, and update *seen. Never waits (ADR-0005): it returns false when
 * nothing new was published or the link thread is publishing at that moment.
 */
bool furnace_hmi_controller_link_take(furnace_hmi_controller_observation_t *out, uint32_t *seen);

/**
 * Copy the newest published library copy (M21-7a) into out when it is newer
 * than *seen, and update *seen. Never waits, as furnace_hmi_controller_link_take().
 */
bool furnace_hmi_controller_link_take_library(furnace_hmi_controller_library_t *out,
                                              uint32_t *seen);

/**
 * Copy the newest published health and history (M21-7c) and recording settings (WI-H13) into
 * the outputs when they are newer than *seen, and update *seen. Never waits, as
 * furnace_hmi_controller_link_take().
 */
bool furnace_hmi_controller_link_take_diagnostics(furnace_hmi_controller_health_t *health,
                                                  furnace_hmi_controller_history_t *history,
                                                  furnace_hmi_controller_recording_t *recording,
                                                  uint32_t *seen);

/**
 * Ask the link thread to read the controller's event history (M21-7c) with the filter the
 * controller searches by (WI-H13-c; NULL: the whole history). Never waits.
 */
void furnace_hmi_controller_link_read_history(const furnace_hmi_history_filter_t *filter);

/** Ask the link thread to read the controller's recording settings (WI-H13). Never waits. */
void furnace_hmi_controller_link_read_recording(void);

/**
 * Copy the newest published run-record listing and opened record (WI-H13) when they are newer
 * than *seen, and update *seen. Never waits, as furnace_hmi_controller_link_take().
 */
bool furnace_hmi_controller_link_take_run_records(furnace_hmi_controller_run_records_t *records,
                                                  furnace_hmi_controller_run_record_t *record,
                                                  uint32_t *seen);

/** Ask the link thread to list the controller's run records (WI-H13). Never waits. */
void furnace_hmi_controller_link_read_run_records(void);

/**
 * Ask the link thread to open a listed run record by its sequence (never 0; WI-H13). A newer
 * request replaces one not yet taken. Never waits.
 */
void furnace_hmi_controller_link_open_run_record(uint32_t sequence);

/**
 * Hand the editor's draft to the link thread for the controller's check (WI-A06, PROGRAM_CHECK).
 * A newer draft replaces one not yet taken. Waits only while the link thread copies a draft:
 * returns the draft's number (never 0),
 * which furnace_hmi_controller_link_take_program_check() reports once the client has it.
 */
uint32_t furnace_hmi_controller_link_check_program(const furnace_hmi_program_draft_t *draft);

/**
 * Copy the newest published check (WI-A06) when newer than *seen, and update *seen. *draft is the
 * number of the newest draft the client has: check->state, and a check->answer whose
 * answer.number equals check->asked, are that draft's (an older draft's answer is stale). Never
 * waits, as furnace_hmi_controller_link_take().
 */
bool furnace_hmi_controller_link_take_program_check(furnace_hmi_program_check_t *check,
                                                    uint32_t *draft, uint32_t *seen);

/**
 * Hand an operator command to the link thread, which submits it at its next
 * poll (M21-5). Two slots, ordinary and Stop, so a waiting command never holds
 * up a Stop. Never waits: returns the submission number (never 0) that the
 * observation's command outcome or refusal will carry, or 0 when the slot still
 * holds a command the link thread has not taken.
 */
uint32_t furnace_hmi_controller_link_submit(const furnace_hmi_command_t *command);

#endif /* FURNACE_HMI_ZEPHYR_CONTROLLER_LINK_H */
