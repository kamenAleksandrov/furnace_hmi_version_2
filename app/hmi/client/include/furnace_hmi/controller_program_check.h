/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_CONTROLLER_PROGRAM_CHECK_H
#define FURNACE_HMI_CONTROLLER_PROGRAM_CHECK_H

#include <stdbool.h>
#include <stdint.h>

#include <furnace_hmi/program_check_model.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The client's checks of unsaved drafts (WI-A06; controller interface "Editing helpers"). The
 * controller holds one check at a time (a second meanwhile is QUEUE_FULL), so the client has one
 * in flight; a draft asked for meanwhile waits and only the newest is sent (an editor's older
 * drafts are of no use). Provisional HMI values (owner 2026-12-02: keep editing, mark stale):
 */

/** A check without an answer for this long is UNANSWERED, and the newest draft is sent again. */
#define FURNACE_HMI_CLIENT_CHECK_TIMEOUT_MS 3000U
/**
 * A check refused as QUEUE_FULL (the controller still holds one) is sent again after this long; one
 * refused for the session (or as a duplicate) after FURNACE_HMI_CLIENT_CHECK_TIMEOUT_MS.
 */
#define FURNACE_HMI_CLIENT_CHECK_BUSY_MS 500U

/* The checking state the client keeps (internal; see controller_program_check.c). */
typedef struct {
    furnace_hmi_program_check_t check;
    /** The newest draft, numbered check.asked. */
    furnace_hmi_program_draft_t draft;
    /** check.asked still needs sending (or sending again). */
    bool wanted;
    /** A check is in flight: its number and request. */
    bool in_flight;
    uint32_t in_flight_number;
    uint32_t request_id;
    uint32_t sent_ms;
    /** A refusal at busy_since_ms that is a wait: nothing sent for wait_ms. */
    bool wait_busy;
    uint32_t busy_since_ms;
    uint32_t wait_ms;
    /** check.asked was first sent at first_sent_ms (its UNANSWERED time counts from there). */
    bool first_sent;
    uint32_t first_sent_ms;

    uint32_t generation;
} furnace_hmi_controller_checker_t;

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_CONTROLLER_PROGRAM_CHECK_H */
