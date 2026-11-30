/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_CONTROLLER_RUN_RECORDS_H
#define FURNACE_HMI_CONTROLLER_RUN_RECORDS_H

#include <stdbool.h>
#include <stdint.h>

#include <furnace_hmi/diagnostics_model.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The client's reading of the controller's run records (WI-H13; controller interface "Run
 * records"). The waits and attempts are the history's (controller_diagnostics.h): the controller
 * answers both kinds of read from its persistence thread within the same 10 s deadline.
 */

/** Stages in one RUN_STAGES and points in one RUN_TRACE (controller interface). */
#define FURNACE_HMI_CONTROLLER_RUN_STAGES_PAGE 12U
#define FURNACE_HMI_CONTROLLER_RUN_TRACE_PAGE 128U
/*
 * A listing whose indexes shifted (a session started while it was read), or a trace that merged
 * its points between pages, is read again from its start at most this often; then it fails.
 * Provisional HMI value.
 */
#define FURNACE_HMI_CLIENT_RUN_READ_RESTARTS 3U

/* The reading state the client keeps (internal; see controller_run_records.c). */
typedef struct {
    /** The listing shown, and the one being read. */
    furnace_hmi_controller_run_records_t records;
    furnace_hmi_controller_run_records_t listing;
    furnace_hmi_controller_run_record_t record;

    uint8_t step;
    bool list_wanted;
    bool open_wanted;
    furnace_hmi_controller_run_summary_t open_summary;
    uint8_t index;
    uint8_t next_stage;
    uint16_t next_point;
    uint8_t restarts;
    uint8_t attempts;
    uint32_t request_id;
    uint32_t sent_ms;
    bool wait_busy;
    /** The next request is due at once (not after a timeout). */
    bool ready;

    uint32_t generation;
} furnace_hmi_controller_run_reader_t;

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_CONTROLLER_RUN_RECORDS_H */
