/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Internal to the controller client: the reading of the controller's run records (WI-H13). The
 * client owns the link; this module says which read is due and takes the answers. One read at a
 * time, as the controller allows. Single-threaded, nothing blocks.
 */

#ifndef FURNACE_HMI_CONTROLLER_RUN_RECORDS_INTERNAL_H
#define FURNACE_HMI_CONTROLLER_RUN_RECORDS_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <furnace/wire_messages.h>
#include <furnace_hmi/controller_run_records.h>

/** Nothing read; no read in progress. */
void furnace_hmi_run_records_init(furnace_hmi_controller_run_reader_t *r);

/** Another controller session: the listing and the opened record go. */
void furnace_hmi_run_records_discard(furnace_hmi_controller_run_reader_t *r);

/** Ask for a listing; one in progress goes on. */
void furnace_hmi_run_records_request_list(furnace_hmi_controller_run_reader_t *r);

/** Ask to open a listed record; false, and nothing asked, when the listing does not hold it. */
bool furnace_hmi_run_records_request_open(furnace_hmi_controller_run_reader_t *r, uint32_t sequence);

/**
 * Called at every poll. A link that is not current stops a read. While connected, gives the next
 * read that is due: out's type and body, without the envelope. After sending, the client calls
 * furnace_hmi_run_records_sent.
 */
bool furnace_hmi_run_records_due(furnace_hmi_controller_run_reader_t *r, uint32_t now_ms,
                                 bool connected, struct furnace_wire_message *out);

void furnace_hmi_run_records_sent(furnace_hmi_controller_run_reader_t *r, uint32_t request_id,
                                  uint32_t now_ms);

void furnace_hmi_run_records_on_record(furnace_hmi_controller_run_reader_t *r,
                                       const struct furnace_wire_run_record *m);

void furnace_hmi_run_records_on_stages(furnace_hmi_controller_run_reader_t *r,
                                       const struct furnace_wire_run_stages *m);

void furnace_hmi_run_records_on_trace(furnace_hmi_controller_run_reader_t *r,
                                      const struct furnace_wire_run_trace *m);

/** COMMAND_REJECTED of request_id: true when it was a run-record read (asked again later). */
bool furnace_hmi_run_records_on_rejected(const furnace_hmi_controller_run_reader_t *r,
                                         uint32_t request_id);

#endif /* FURNACE_HMI_CONTROLLER_RUN_RECORDS_INTERNAL_H */
