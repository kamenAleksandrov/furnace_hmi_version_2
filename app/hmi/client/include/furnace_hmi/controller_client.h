/* SPDX-License-Identifier: Apache-2.0 */

#ifndef FURNACE_HMI_CONTROLLER_CLIENT_H
#define FURNACE_HMI_CONTROLLER_CLIENT_H

#include <stdbool.h>
#include <stdint.h>

#include <furnace/wire.h>
#include <furnace/wire_messages.h>
#include <furnace_hmi/byte_port.h>
#include <furnace_hmi/controller_command.h>
#include <furnace_hmi/controller_diagnostics.h>
#include <furnace_hmi/controller_library.h>
#include <furnace_hmi/controller_observation.h>
#include <furnace_hmi/controller_program_check.h>
#include <furnace_hmi/controller_run_records.h>

#ifdef __cplusplus
extern "C" {
#endif

/** HELLO repetition while no answer arrives. A provisional HMI value (Phase 21 plan, M21-3). */
#define FURNACE_HMI_CLIENT_HELLO_RETRY_MS 1000U
/** A synchronization without SNAPSHOT_END for this long asks for the snapshot itself. */
#define FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS 3000U
/** Bytes one poll reads at most, so that a poll is bounded work. */
#define FURNACE_HMI_CLIENT_POLL_BYTES 512U
/*
 * Bounds on the controller's link intervals (CAPABILITIES), provisional HMI
 * values: outside them the capabilities are refused and the link never becomes
 * current. link_silence_ms must also exceed status_interval_ms.
 */
#define FURNACE_HMI_CLIENT_MAX_STATUS_INTERVAL_MS 60000U
#define FURNACE_HMI_CLIENT_MAX_HEARTBEAT_INTERVAL_MS 60000U
#define FURNACE_HMI_CLIENT_MAX_LINK_SILENCE_MS 600000U
/*
 * An unanswered command is sent again under the same request_id after this
 * long, up to the attempts below; provisional HMI values (plan, M21-5 design).
 */
#define FURNACE_HMI_CLIENT_COMMAND_RETRY_MS 1000U
#define FURNACE_HMI_CLIENT_COMMAND_ATTEMPTS 3U
#define FURNACE_HMI_CLIENT_STOP_ATTEMPTS 10U
/* A Stop that could not be sent again for this long (the link not usable) is unresolved. */
#define FURNACE_HMI_CLIENT_STOP_PATIENCE_MS 10000U
/*
 * A library change (save, delete) is answered once its write ended, or UNRESOLVED
 * after the controller's deadline (not in the interface; the firmware's is two
 * control periods plus 10 s, about 10.2 s); it is sent again only after
 * this long, up to the attempts below. Provisional HMI values (plan, M21-7 design).
 */
#define FURNACE_HMI_CLIENT_LIBRARY_RETRY_MS 12000U
#define FURNACE_HMI_CLIENT_LIBRARY_ATTEMPTS 2U
/** Programs asked for per PROGRAM_LIST page (the controller's page holds at most six). */
#define FURNACE_HMI_CLIENT_LIBRARY_PAGE 6U

typedef struct {
    furnace_hmi_byte_port_t port;
    /**
     * A new client session ID, never 0, different at each HMI boot (controller
     * interface, client_session_id). Called at init and when the controller
     * shows that an ID was reused.
     */
    uint32_t (*new_client_session_id)(void *context);
    void *id_context;
} furnace_hmi_controller_client_config_t;

/* A command being delivered: what is resent under the same request_id. */
typedef struct {
    furnace_hmi_command_t command;
    uint32_t last_sent_ms;
} furnace_hmi_controller_client_delivery_t;

/**
 * The HMI's client of the controller link (WI-H06): session, synchronization,
 * freshness and the snapshot request; since M21-5 the operator's commands,
 * which it sends only when submitted; since M21-7a a copy of the controller's
 * library, which it lists and reads by itself, and the program Start
 * transaction with its proposal. Portable and single-threaded: one
 * execution context calls poll and submit; nothing blocks. A caller-owned,
 * statically allocated object.
 */
typedef struct {
    furnace_hmi_controller_client_config_t config;
    furnace_hmi_controller_observation_t observation;
    uint32_t generation;

    struct furnace_wire_rx rx;
    struct furnace_wire_tx tx;
    /* The message being handled, and the one being sent: separate, so a handler can answer. */
    struct furnace_wire_message message;
    struct furnace_wire_message out;

    uint32_t now_ms;
    uint32_t last_status_ms;
    uint32_t last_hello_ms;
    uint32_t last_send_ms;
    uint32_t sync_started_ms;
    uint32_t snapshot_requested_ms;
    bool hello_sent;
    uint32_t next_request_id;
    uint32_t capabilities_request_id;
    /*
     * SETTINGS_REQUEST (M21-7d review): wanted when a snapshot ended without
     * SETTINGS or a setting change ended unresolved; one at a time, asked again
     * after FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS without an answer.
     */
    bool settings_wanted;
    uint32_t settings_request_id;
    uint32_t settings_requested_ms;
    /*
     * M21-7e: after a CLOCK_RESULT the STATUS clock is taken again only from a STATUS with a
     * sequence above clock_hold_sequence: one captured before the set can still arrive after
     * the result (7e-1 review).
     */
    bool clock_hold;
    uint32_t clock_hold_sequence;
    /** The controller answered a request of this client session: its ID is not a reused one. */
    bool client_session_confirmed;

    /*
     * The status_sequence held when the link fell silent. After reconnecting to
     * the same session ID, nothing of that session can be older: something older
     * is another session that drew the same ID.
     */
    bool reconnect_baseline_active;
    uint32_t reconnect_baseline;

    /* The snapshot being received, and its FAULT_LIST pages. */
    bool snapshot_active;
    /* Session-local equality tokens. Valid with status_valid and faults_valid respectively. */
    uint32_t status_fault_revision;
    uint32_t applied_fault_revision;
    bool pending_fault_pages_ok;
    bool pending_fault_pages_seen;
    uint8_t pending_fault_total;
    uint32_t pending_fault_sequence;
    uint32_t pending_fault_request_id;
    uint8_t pending_fault_count;
    furnace_hmi_controller_fault_t pending_faults[FURNACE_HMI_CONTROLLER_MAX_FAULTS];
    /** The newest FAULT_EVENT since the snapshot was asked for. */
    uint32_t newest_fault_event_seen;
    bool event_sequences_known;

    /* The commands being delivered, one per slot (observation.command and .stop). */
    furnace_hmi_controller_client_delivery_t command_delivery;
    furnace_hmi_controller_client_delivery_t stop_delivery;

    /*
     * The library mirror (M21-7a): the listing shown, the one being read, and
     * where the reading stands (listing pages or reading programs).
     */
    furnace_hmi_controller_library_t library;
    uint32_t library_generation;
    furnace_hmi_controller_library_t library_reading;
    uint8_t library_step;
    uint8_t library_total;
    uint8_t library_next;
    uint32_t library_request_id;
    uint32_t library_sent_ms;
    /** A change's result came: list again once, also at the same revision (review M3). */
    bool library_relist;

    /** The controller's health and event history (M21-7c) and recording settings (WI-H13). */
    furnace_hmi_controller_diagnostics_t diagnostics;
    /** The controller's run records (WI-H13). */
    furnace_hmi_controller_run_reader_t run_records;
    /** The checks of the editor's unsaved drafts (WI-A06). */
    furnace_hmi_controller_checker_t checker;
} furnace_hmi_controller_client_t;

/** Start a client: a new client session, no controller known, HELLO due at once. */
void furnace_hmi_controller_client_init(
    furnace_hmi_controller_client_t *client,
    const furnace_hmi_controller_client_config_t *config,
    uint32_t now_ms
);

/**
 * Read what has arrived (at most FURNACE_HMI_CLIENT_POLL_BYTES), handle each
 * frame, and send what is due. now_ms is a monotonic millisecond clock; it may
 * wrap.
 */
void furnace_hmi_controller_client_poll(furnace_hmi_controller_client_t *client, uint32_t now_ms);

/**
 * Send an operator command now, in its slot (Stop or ordinary), and report it
 * as that slot's outcome with the caller's submission number. Refused before
 * sending, as observation.command_refusal, when the link is not current, the
 * slot's previous command is pending, or the kind is not a command; the slot is
 * then unchanged. Returns FURNACE_HMI_COMMAND_LOCAL_NONE when sent.
 */
furnace_hmi_command_local_t furnace_hmi_controller_client_submit(
    furnace_hmi_controller_client_t *client,
    const furnace_hmi_command_t *command,
    uint32_t submission
);

/**
 * Report a command as refused before sending, without sending it: for a
 * submitter that drops it (a Stop handed over after it). Leaves the slot's outcome.
 */
void furnace_hmi_controller_client_refuse(
    furnace_hmi_controller_client_t *client,
    const furnace_hmi_command_t *command,
    uint32_t submission,
    furnace_hmi_command_local_t reason
);

/** The current observation; valid until the next poll. */
const furnace_hmi_controller_observation_t *furnace_hmi_controller_client_observation(
    const furnace_hmi_controller_client_t *client
);

/** Changes whenever the observation changes, except status_age_ms alone. */
uint32_t furnace_hmi_controller_client_generation(const furnace_hmi_controller_client_t *client);

/** The HMI's copy of the controller's library (M21-7a); valid until the next poll. */
const furnace_hmi_controller_library_t *furnace_hmi_controller_client_library(
    const furnace_hmi_controller_client_t *client
);

/** Changes whenever the library copy changes. */
uint32_t furnace_hmi_controller_client_library_generation(
    const furnace_hmi_controller_client_t *client
);

/**
 * Read the controller's event history (M21-7c): the newest entries of each log,
 * merged when the read ends. A read in progress goes on. Returns false when the
 * link is not current: the read then starts once it is.
 */
bool furnace_hmi_controller_client_read_history(furnace_hmi_controller_client_t *client);

/**
 * Read the controller's event history with a filter (WI-H13-c): the controller searches the newest
 * FURNACE_HMI_CLIENT_HISTORY_FILTER_SPAN entries of each log and the newest matches are kept. A
 * read in progress with the same filter goes on; with another, this one is read after it. A
 * monotonic range without a controller start is not asked. NULL is the whole history.
 */
bool furnace_hmi_controller_client_read_history_filtered(furnace_hmi_controller_client_t *client,
                                                         const furnace_hmi_history_filter_t *filter);

/** The controller's newest health report (M21-7c); valid until the next poll. */
const furnace_hmi_controller_health_t *furnace_hmi_controller_client_health(
    const furnace_hmi_controller_client_t *client
);

/** The newest complete history read (M21-7c); valid until the next poll. */
const furnace_hmi_controller_history_t *furnace_hmi_controller_client_history(
    const furnace_hmi_controller_client_t *client
);

/** Changes whenever the health, the history or the recording settings change. */
uint32_t furnace_hmi_controller_client_diagnostics_generation(
    const furnace_hmi_controller_client_t *client
);

/**
 * Read the controller's recording settings (WI-H13, DIAG_CONFIG). A read in progress goes on.
 * Returns false when the link is not current: the read then starts once it is.
 */
bool furnace_hmi_controller_client_read_diag_config(furnace_hmi_controller_client_t *client);

/**
 * The recording settings as last read, with each stream's change result applied at once
 * (WI-H13); valid until the next poll.
 */
const furnace_hmi_controller_recording_t *furnace_hmi_controller_client_recording(
    const furnace_hmi_controller_client_t *client
);

/**
 * List the controller's run records (WI-H13): every stored summary, newest first, replacing the
 * listing when the read ends. A read in progress goes on. Returns false when the link is not
 * current: the read then starts once it is.
 */
bool furnace_hmi_controller_client_read_run_records(furnace_hmi_controller_client_t *client);

/**
 * Open a listed run record by its sequence (WI-H13): its stages and trace are read, after any
 * listing in progress. Returns false, and does nothing, when the listing does not hold it.
 */
bool furnace_hmi_controller_client_open_run_record(furnace_hmi_controller_client_t *client,
                                                   uint32_t sequence);

/** The newest complete listing (WI-H13); valid until the next poll. */
const furnace_hmi_controller_run_records_t *furnace_hmi_controller_client_run_records(
    const furnace_hmi_controller_client_t *client
);

/** The opened run record (WI-H13); valid until the next poll. */
const furnace_hmi_controller_run_record_t *furnace_hmi_controller_client_run_record(
    const furnace_hmi_controller_client_t *client
);

/** Changes whenever the listing or the opened record changes. */
uint32_t furnace_hmi_controller_client_run_records_generation(
    const furnace_hmi_controller_client_t *client
);

/**
 * Ask the controller to check an unsaved draft (WI-A06, PROGRAM_CHECK): validation as at Save, the
 * curing estimate, the preview plan and, with draft->fill_stage, the rate for a wanted duration.
 * Nothing is stored. The draft supersedes any not yet sent; it is sent once the link is current
 * and the check in flight, if any, has ended. Returns the check's number (never 0), which the
 * answer carries.
 */
uint32_t furnace_hmi_controller_client_check_program(furnace_hmi_controller_client_t *client,
                                                     const furnace_hmi_program_draft_t *draft);

/** The newest check asked and the newest answer (WI-A06); valid until the next poll. */
const furnace_hmi_program_check_t *furnace_hmi_controller_client_program_check(
    const furnace_hmi_controller_client_t *client
);

/** Changes whenever the check's state or answer changes. */
uint32_t furnace_hmi_controller_client_program_check_generation(
    const furnace_hmi_controller_client_t *client
);

#ifdef __cplusplus
}
#endif

#endif /* FURNACE_HMI_CONTROLLER_CLIENT_H */
