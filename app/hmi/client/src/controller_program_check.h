/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Internal to the controller client: the checks of the editor's unsaved drafts (WI-A06,
 * PROGRAM_CHECK). The client owns the link; this module says when a check is due and takes the
 * answers. Single-threaded, nothing blocks.
 */

#ifndef FURNACE_HMI_CONTROLLER_PROGRAM_CHECK_INTERNAL_H
#define FURNACE_HMI_CONTROLLER_PROGRAM_CHECK_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <furnace/wire_messages.h>
#include <furnace_hmi/controller_program_check.h>

/* The client zeroes the checker at init: nothing asked. */

/** Another controller session: its answer goes; the newest draft is checked again in the new one. */
void furnace_hmi_program_check_discard(furnace_hmi_controller_checker_t *k);

/** Check this draft; it supersedes any draft not yet sent. Returns the check's number (never 0). */
uint32_t furnace_hmi_program_check_request(furnace_hmi_controller_checker_t *k,
                                           const furnace_hmi_program_draft_t *draft);

/**
 * Called at every poll. A link that is not current ends the check in flight. While connected,
 * gives the check that is due: out's type and body, without the envelope. After sending, the
 * client calls furnace_hmi_program_check_sent.
 */
bool furnace_hmi_program_check_due(furnace_hmi_controller_checker_t *k, uint32_t now_ms,
                                   bool connected, struct furnace_wire_message *out);

void furnace_hmi_program_check_sent(furnace_hmi_controller_checker_t *k, uint32_t request_id,
                                    uint32_t now_ms);

/** The draft due cannot be encoded: it is REFUSED as FURNACE_HMI_PROGRAM_CHECK_UNSENDABLE. */
void furnace_hmi_program_check_unsendable(furnace_hmi_controller_checker_t *k);

void furnace_hmi_program_check_on_result(furnace_hmi_controller_checker_t *k,
                                         const struct furnace_wire_program_check_result *r);

/** COMMAND_REJECTED of request_id with reason: true when it was the check in flight. */
bool furnace_hmi_program_check_on_rejected(furnace_hmi_controller_checker_t *k,
                                           uint32_t request_id, uint8_t reason, uint32_t now_ms);

#endif /* FURNACE_HMI_CONTROLLER_PROGRAM_CHECK_INTERNAL_H */
