/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_CONTROLLER_DIAGNOSTICS_H
#define FURNACE_HMI_CONTROLLER_DIAGNOSTICS_H

#include <stdbool.h>
#include <stdint.h>

#include <furnace_hmi/diagnostics_model.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The client's reading of the controller's diagnostics (Phase 21 M21-7c). */

/** Health is asked for this often while the link is current; provisional HMI value. */
#define FURNACE_HMI_CLIENT_HEALTH_INTERVAL_MS 5000U
/** A history page refused as BUSY is asked again after this long; provisional HMI value. */
#define FURNACE_HMI_CLIENT_HISTORY_BUSY_MS 1000U
/*
 * A history page is asked again only after the controller's own read deadline
 * (10 s, interface "Diagnostics"), so a slow answer is never superseded by its
 * own repeat; after this many unanswered or BUSY attempts the log is given up as
 * failed. Provisional HMI values (review, M21-7c).
 */
#define FURNACE_HMI_CLIENT_HISTORY_TIMEOUT_MS 12000U
#define FURNACE_HMI_CLIENT_HISTORY_ATTEMPTS 5U
/** Entries the controller puts in one EVENT_HISTORY_PAGE. */
#define FURNACE_HMI_CONTROLLER_HISTORY_PAGE 12U
/**
 * A filtered read searches this many of the newest entries of each log at most (WI-H13-c);
 * provisional HMI value until the log capacities (furnace SD-22, PCB-25) are known.
 */
#define FURNACE_HMI_CLIENT_HISTORY_FILTER_SPAN 480U

/* The reading state the client keeps (internal; see controller_diagnostics.c). */
typedef struct {
    furnace_hmi_controller_health_t health;
    uint32_t health_request_id;
    uint32_t health_sent_ms;
    uint32_t health_received_ms;
    bool health_pending;
    bool health_asked;

    furnace_hmi_controller_history_t history;
    furnace_hmi_controller_history_t reading;
    uint8_t history_step;
    uint8_t history_log;
    uint8_t history_pages;
    uint8_t history_attempts;
    uint16_t history_log_start;
    uint32_t history_cursor;
    uint32_t history_request_id;
    uint32_t history_sent_ms;
    bool history_wait_busy;
    /** The next page is due at once (not after a timeout). */
    bool history_ready;
    bool history_wanted;
    /** The filter last asked for (WI-H13-c); the read in progress has its own in reading.filter. */
    furnace_hmi_history_filter_t history_filter;

    /*
     * WI-H13: the recording settings (DIAG_CONFIG), read on request, one read at a time. A
     * stream's RECORDING_RESULT is held over a DIAG_CONFIG asked for before result_ms plus the
     * hold the client gives (DIAG_CONFIG can be one status period old).
     */
    furnace_hmi_controller_recording_t recording;
    uint32_t config_request_id;
    uint32_t config_sent_ms;
    bool config_pending;
    bool config_wanted;
    bool result_held[FURNACE_HMI_CONTROLLER_RECORDING_STREAMS];
    uint32_t result_ms[FURNACE_HMI_CONTROLLER_RECORDING_STREAMS];
    bool result_enabled[FURNACE_HMI_CONTROLLER_RECORDING_STREAMS];
    uint32_t result_interval_ms[FURNACE_HMI_CONTROLLER_RECORDING_STREAMS];

    uint32_t generation;
} furnace_hmi_controller_diagnostics_t;

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_CONTROLLER_DIAGNOSTICS_H */
