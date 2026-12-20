/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Scenarios of the HMI's controller client (Phase 21 M21-3) against a scripted
 * controller on an in-memory loopback. The controller's frames are encoded by
 * the copied controller codec, so the bytes are the controller's own. One
 * portable source: a CTest program on the host and a Ztest suite on Zephyr.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <furnace/crc32.h>
#include <furnace/wire.h>
#include <furnace/wire_messages.h>
#include <furnace_hmi/controller_client.h>
#include <furnace_hmi/loopback_port.h>

#include "controller_client_tests.h"

#define FIRST_CLIENT_ID UINT32_C(0x0A0A0A01)
#define SESSION_A 0xA5U
#define SESSION_B 0x5BU
#define HELLO_OK 0U
#define HELLO_VERSION_UNSUPPORTED 1U
#define REJECT_DUPLICATE_REQUEST 4U
#define REJECT_NOT_CONNECTED 1U
#define REJECT_STALE_SESSION 2U
#define REJECT_MALFORMED 6U
#define SENT_CAPACITY 64U

typedef struct {
    furnace_hmi_loopback_t link;
    furnace_hmi_byte_port_t controller_port;
    furnace_hmi_controller_client_t client;
    struct furnace_wire_rx rx;
    struct furnace_wire_tx tx;
    struct furnace_wire_message out;
    struct furnace_wire_message in;
    struct furnace_wire_hello last_hello;
    struct furnace_wire_heartbeat last_heartbeat;
    struct furnace_wire_snapshot_request last_snapshot_request;
    uint32_t now;
    uint32_t ids_issued;
    uint16_t sent[SENT_CAPACITY];
    size_t sent_count;
    bool forbidden_sent;
    /* Command scenarios (M21-5) allow commands; the newest one the client sent. */
    bool commands_allowed;
    uint16_t last_command_type;
    struct furnace_wire_message last_command;
    /* Library reads (M21-7a), which the client sends by itself: the newest of each. */
    struct furnace_wire_program_list_request last_list;
    struct furnace_wire_program_read_request last_read;
    uint16_t last_read_type;
    size_t reads_sent;
    size_t lists_sent;
    size_t reads_served;
    /* The scripted library: entry n (1-based) is damaged; 0 none. */
    uint8_t damaged_entry;
    /* What the scripted STATUS reports besides its defaults (M21-7a). */
    uint32_t status_library_revision;
    uint32_t list_revision;
    /* M21-7e: the controller clock the fixture's STATUS reports. */
    uint8_t status_wall_state;
    int64_t status_wall_ms;
    struct furnace_wire_start_status status_start;
    uint8_t mode;
    uint8_t restrictions;
    struct furnace_wire_hold_progress hold;
    struct furnace_wire_ramp_progress ramp;
    /* SETTINGS_REQUEST (M21-7d), which the client sends by itself. */
    size_t settings_sent;
    uint32_t last_settings_id;
    /* Diagnostic reads (M21-7c), which the client sends by itself: the newest of each. */
    size_t health_sent;
    uint32_t last_health_id;
    size_t history_sent;
    size_t history_served;
    struct furnace_wire_event_history_request last_history;
    /* The scripted logs (index = log - 1): sequences first..next-1 at mono_base + s * mono_step. */
    struct {
        uint32_t first;
        uint32_t next;
        uint8_t result;
        uint64_t mono_base;
        uint64_t mono_step;
        /* WI-H13-c: entry s has severity s % severity_cycle (0: always 0), in controller start boot. */
        uint8_t severity_cycle;
        uint32_t boot;
    } logs[3];
    /* Pages answered BUSY before the next one is served. */
    uint8_t busy_pages;
    /* The scripted controller serves this many entries before from_sequence again. */
    uint8_t overlap;
    /* WI-H13: DIAG_CONFIG_REQUEST and the run-record reads, which the client sends by itself. */
    size_t config_sent;
    uint32_t last_config_id;
    size_t runs_sent;
    size_t runs_served;
    uint16_t last_run_type;
    struct furnace_wire_run_record_request last_run_record;
    struct furnace_wire_run_stages_request last_run_stages;
    struct furnace_wire_run_trace_request last_run_trace;
    /* The scripted run records, newest first; run_result other than OK answers every read so. */
    struct {
        uint32_t sequence;
        uint8_t stage_count;
        uint32_t interval_ms;
        uint16_t count;
    } recs[10];
    uint8_t rec_count;
    uint8_t run_result;
    uint8_t busy_runs;
    /* WI-A06: PROGRAM_CHECK, which the client sends when the editor asks: the newest. */
    size_t checks_sent;
    struct furnace_wire_program_check last_check;
} fixture_t;

static fixture_t fx;
static int failures;
static const char *scenario;

static void fail(const char *check)
{
    failures++;
    controller_client_tests_report(check, scenario);
}

#define EXPECT(cond, check)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fail(check);                                                                           \
        }                                                                                          \
    } while (0)

static uint32_t issue_client_id(void *context)
{
    fixture_t *f = context;

    f->ids_issued++;
    return FIRST_CLIENT_ID + (f->ids_issued - 1U) * UINT32_C(0x100);
}

static const furnace_hmi_controller_observation_t *obs(void)
{
    return furnace_hmi_controller_client_observation(&fx.client);
}

/* Decode what the client sent, as the controller would receive it. */
static void drain_client(void)
{
    uint8_t bytes[256];
    size_t n;
    struct furnace_wire_frame frame;

    while ((n = fx.controller_port.read(fx.controller_port.context, bytes, sizeof(bytes))) > 0U) {
        for (size_t i = 0U; i < n; i++) {
            if (furnace_wire_rx_feed(&fx.rx, bytes[i], &frame) != FURNACE_WIRE_RX_FRAME) {
                continue;
            }
            if (fx.sent_count < SENT_CAPACITY) {
                fx.sent[fx.sent_count++] = frame.msg_type;
            }
            if (furnace_wire_payload_decode(frame.msg_type, frame.payload, frame.payload_len,
                                            &fx.in) != FURNACE_WIRE_OK) {
                fx.forbidden_sent = true;
                continue;
            }
            switch (frame.msg_type) {
            case FURNACE_WIRE_MSG_HELLO:
            case FURNACE_WIRE_MSG_HEARTBEAT:
            case FURNACE_WIRE_MSG_SNAPSHOT_REQUEST:
            case FURNACE_WIRE_MSG_CAPABILITIES_REQUEST:
                break;
            case FURNACE_WIRE_MSG_PROGRAM_LIST_REQUEST:
                fx.last_list = fx.in.u.program_list_request;
                fx.last_read_type = frame.msg_type;
                fx.reads_sent++;
                fx.lists_sent++;
                break;
            case FURNACE_WIRE_MSG_PROGRAM_READ_REQUEST:
                fx.last_read = fx.in.u.program_read_request;
                fx.last_read_type = frame.msg_type;
                fx.reads_sent++;
                break;
            case FURNACE_WIRE_MSG_SETTINGS_REQUEST:
                fx.last_settings_id = fx.in.u.settings_request.envelope.request_id;
                fx.settings_sent++;
                break;
            case FURNACE_WIRE_MSG_HEALTH_REQUEST:
                fx.last_health_id = fx.in.u.health_request.envelope.request_id;
                fx.health_sent++;
                break;
            case FURNACE_WIRE_MSG_EVENT_HISTORY_REQUEST:
                fx.last_history = fx.in.u.event_history_request;
                fx.history_sent++;
                break;
            case FURNACE_WIRE_MSG_DIAG_CONFIG_REQUEST:
                fx.last_config_id = fx.in.u.diag_config_request.envelope.request_id;
                fx.config_sent++;
                break;
            case FURNACE_WIRE_MSG_RUN_RECORD_REQUEST:
                fx.last_run_record = fx.in.u.run_record_request;
                fx.last_run_type = frame.msg_type;
                fx.runs_sent++;
                break;
            case FURNACE_WIRE_MSG_RUN_STAGES_REQUEST:
                fx.last_run_stages = fx.in.u.run_stages_request;
                fx.last_run_type = frame.msg_type;
                fx.runs_sent++;
                break;
            case FURNACE_WIRE_MSG_RUN_TRACE_REQUEST:
                fx.last_run_trace = fx.in.u.run_trace_request;
                fx.last_run_type = frame.msg_type;
                fx.runs_sent++;
                break;
            case FURNACE_WIRE_MSG_PROGRAM_CHECK:
                fx.last_check = fx.in.u.program_check;
                fx.checks_sent++;
                break;
            default:
                if (!fx.commands_allowed) {
                    fx.forbidden_sent = true;
                }
                fx.last_command_type = frame.msg_type;
                fx.last_command = fx.in;
                break;
            }
            if (frame.msg_type == FURNACE_WIRE_MSG_HELLO) {
                fx.last_hello = fx.in.u.hello;
            } else if (frame.msg_type == FURNACE_WIRE_MSG_HEARTBEAT) {
                fx.last_heartbeat = fx.in.u.heartbeat;
            } else if (frame.msg_type == FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) {
                fx.last_snapshot_request = fx.in.u.snapshot_request;
            }
        }
    }
}

/*
 * Advance the clock by ms in steps 50 ms apart. At each step the client polls
 * until it has read everything waiting (one poll reads a bounded amount), as
 * its link thread does, and the controller side takes what the client sent.
 */
static void advance(uint32_t ms)
{
    do {
        const uint32_t step = (ms > 50U) ? 50U : ms;

        fx.now += step;
        ms -= step;
        do {
            furnace_hmi_controller_client_poll(&fx.client, fx.now);
        } while (fx.link.b_to_a.count > 0U);
        drain_client();
    } while (ms > 0U);
}

static size_t sent_since(size_t mark, uint16_t type)
{
    size_t count = 0U;

    for (size_t i = mark; i < fx.sent_count; i++) {
        count += (fx.sent[i] == type) ? 1U : 0U;
    }
    return count;
}

static void begin(const char *name)
{
    const furnace_hmi_controller_client_config_t config = {
        .port = furnace_hmi_loopback_port_a(&fx.link),
        .new_client_session_id = issue_client_id,
        .id_context = &fx,
    };

    scenario = name;
    (void)memset(&fx, 0, sizeof(fx));
    furnace_hmi_loopback_init(&fx.link);
    fx.controller_port = furnace_hmi_loopback_port_b(&fx.link);
    furnace_wire_rx_init(&fx.rx);
    fx.now = UINT32_C(1000);
    /* config.port was taken before the memset cleared fx; it points into fx.link. */
    furnace_hmi_controller_client_init(&fx.client, &config, fx.now);
    advance(0U);
}

static void end(void)
{
    EXPECT(!fx.forbidden_sent,
           "only HELLO, HEARTBEAT, SNAPSHOT_REQUEST, CAPABILITIES_REQUEST, library, settings "
           "and diagnostic reads");
}

/* ---- the scripted controller ------------------------------------------------------------ */

static void send_out(void)
{
    if (furnace_wire_tx_encode(&fx.tx, &fx.out) != FURNACE_WIRE_OK) {
        fail("fixture: controller message encodes");
        return;
    }
    (void)fx.controller_port.write(fx.controller_port.context, fx.tx.encoded, fx.tx.encoded_len);
}

static void start_out(uint16_t type)
{
    (void)memset(&fx.out, 0, sizeof(fx.out));
    fx.out.type = type;
}

static void send_hello_ack(uint8_t result, uint8_t session)
{
    start_out(FURNACE_WIRE_MSG_HELLO_ACK);
    fx.out.u.hello_ack.result = result;
    (void)memset(fx.out.u.hello_ack.session_id, session, FURNACE_WIRE_SESSION_ID_SIZE);
    fx.out.u.hello_ack.firmware_id = 1U;
    fx.out.u.hello_ack.boot_count = 7U;
    send_out();
}

/* A HELLO_ACK of protocol 0.<minor>: its header and result only are readable to this client. */
static void send_hello_ack_of_version(uint8_t minor, uint8_t result)
{
    uint8_t frame[FURNACE_WIRE_HEADER_SIZE + 13U + FURNACE_WIRE_CRC_SIZE] = {0};
    uint8_t encoded[sizeof(frame) + 2U];
    const size_t payload_len = 13U;
    size_t len = 0U;
    uint32_t crc;

    frame[0] = 0U;
    frame[1] = minor;
    frame[2] = (uint8_t)(FURNACE_WIRE_MSG_HELLO_ACK & 0xFFU);
    frame[3] = (uint8_t)(FURNACE_WIRE_MSG_HELLO_ACK >> 8);
    frame[4] = (uint8_t)payload_len;
    frame[FURNACE_WIRE_HEADER_SIZE] = result;
    crc = furnace_crc32(0U, frame, FURNACE_WIRE_HEADER_SIZE + payload_len);
    for (size_t i = 0U; i < 4U; i++) {
        frame[FURNACE_WIRE_HEADER_SIZE + payload_len + i] = (uint8_t)(crc >> (8U * i));
    }
    if (furnace_wire_cobs_encode(frame, sizeof(frame), encoded, sizeof(encoded) - 1U, &len) !=
        FURNACE_WIRE_OK) {
        fail("fixture: other-version HELLO_ACK encodes");
        return;
    }
    encoded[len++] = 0U;
    (void)fx.controller_port.write(fx.controller_port.context, encoded, len);
}

static void fill_capabilities(uint32_t request_id, uint8_t session)
{
    struct furnace_wire_capabilities *c = &fx.out.u.capabilities;

    start_out(FURNACE_WIRE_MSG_CAPABILITIES);
    c->request_id = request_id;
    (void)memset(c->session_id, session, FURNACE_WIRE_SESSION_ID_SIZE);
    c->proto_major = FURNACE_WIRE_PROTO_MAJOR;
    c->proto_minor = FURNACE_WIRE_PROTO_MINOR;
    c->firmware_id = 1U;
    c->configured = true;
    c->config_state = 1U;
    (void)memcpy(c->model_id, (session == SESSION_A) ? "FX-SIM-A" : "FX-SIM-B", sizeof("FX-SIM-A"));
    c->config_revision = 4U;
    c->profile_revision = 2U;
    c->max_stages = 18U;
    c->max_payload = FURNACE_WIRE_MAX_PAYLOAD;
    c->status_interval_ms = 200U;
    c->heartbeat_interval_ms = 500U;
    c->link_silence_ms = 3000U;
    c->manual_max_minutes = 2880U;
}

static void send_capabilities(uint32_t request_id, uint8_t session)
{
    fill_capabilities(request_id, session);
    send_out();
}

static void send_status(uint32_t sequence, int32_t temperature, uint8_t validity, uint8_t session)
{
    struct furnace_wire_status *s = &fx.out.u.status;

    start_out(FURNACE_WIRE_MSG_STATUS);
    (void)memset(s->session_id, session, FURNACE_WIRE_SESSION_ID_SIZE);
    s->status_sequence = sequence;
    s->library_revision = fx.status_library_revision;
    s->fault_list_revision = fx.list_revision;
    s->wall_state = fx.status_wall_state;
    s->wall_ms = fx.status_wall_ms;
    s->start = fx.status_start;
    s->operating_mode = fx.mode;
    s->restrictions_count = fx.restrictions;
    s->restrictions[0] = 77U; /* Deliberately undefined in 0.18. */
    s->hold_progress_present = fx.hold.hold_phase != 0U;
    s->hold_progress = fx.hold;
    s->ramp_progress_present = fx.ramp.ramp_phase != 0U;
    s->ramp_progress = fx.ramp;
    s->run_status.run_nominal_s = 3600U;
    s->run_status.accepted_s = 3900U;
    s->run_status.running_s = 4012U;
    s->run_status.runtime_limit_s = 5400U;
    s->run_status.process_role = 1U;
    s->run_status.review_flags = 1U << 14;
    s->measured_temperature.value = temperature;
    s->measured_temperature.validity = validity;
    s->measured_temperature.age_ms = 120U;
    s->run_status.process_temperature.value = temperature;
    s->run_status.process_temperature.validity = validity;
    s->run_status.run_state = 2U;
    s->run_status.session_kind = 1U;
    s->run_status.run_id = 41U;
    s->run_status.program_id = 3U;
    s->run_status.program_revision = 2U;
    s->run_status.stage_index = 1U;
    s->run_status.stage_count = 4U;
    s->run_status.setpoint_valid = true;
    s->run_status.setpoint = 1500;
    s->run_status.heating_requested = true;
    s->run_status.measurement_qualified_s = 90U;
    s->run_status.manual_target = 1805;
    s->run_status.manual_rate = 25;
    s->run_status.manual_remaining_s = 3000U;
    s->run_status.decision_remaining_s = 95U;
    s->run_status.assistance_remaining_s = 240U; /* wire 0.17, WI-E15 */
    s->run_status.covered_repeats = 6U;          /* wire 0.17, WI-F03 */
    s->run_status.previous_run.covered_repeats = 4U;
    s->fault_status.resume_allowed = true;
    s->fault_status.continuable_ids = 0x400U;
    s->fault_status.unacknowledged_count = 1U;
    s->fault_status.latched_class = 2U;
    s->fault_status.inhibit_ids = 0x8U;
    s->fault_status.heating_inhibited = true;
    s->controller.configured = true;
    s->controller.config_state = 1U;
    s->controller.session_fresh = true;
    s->controller.store_readiness = 1U;
    s->controller.storage = 3U;
    s->controller.log_persistent = true;
    s->equipment.warning_active = true;
    s->lifecycle.execution_active = true;
    s->lifecycle.heating_authorized = true;
    s->equipment.measurement_state = 2U;
    s->equipment.door_state = 1U;
    send_out();
}

static void send_fault_list(uint32_t request_id, uint32_t status_sequence, uint8_t total,
                            uint8_t first, uint8_t count)
{
    struct furnace_wire_fault_list *l = &fx.out.u.fault_list;

    start_out(FURNACE_WIRE_MSG_FAULT_LIST);
    l->request_id = request_id;
    l->status_sequence = status_sequence;
    l->total = total;
    l->first_index = first;
    l->entries_count = count;
    for (uint8_t i = 0U; i < count; i++) {
        l->entries[i].fault_id = (uint8_t)(first + i + 1U);
        l->entries[i].source = 1U;
        l->entries[i].class = 2U;
        l->entries[i].condition_active = (i == 0U);
        l->entries[i].latched = true;
        l->entries[i].acknowledged = false;
        l->entries[i].occurrences = 1U;
        l->entries[i].recovery = 6U; /* OPERATOR_REQUEST */
        l->entries[i].category = 1U; /* QUALITY */
        l->entries[i].continuable = true;
        l->entries[i].continued = (i == 0U);
        l->entries[i].covered = (i == 0U); /* wire 0.17, WI-F03 */
        l->entries[i].covered_repeats = 3U + i;
        l->entries[i].cover_exhaustions = 1U;
    }
    send_out();
}

static void send_snapshot_end(uint32_t request_id, uint32_t status_sequence, uint32_t fault_seq,
                              uint32_t run_seq)
{
    start_out(FURNACE_WIRE_MSG_SNAPSHOT_END);
    fx.out.u.snapshot_end.request_id = request_id;
    fx.out.u.snapshot_end.fault_list_revision = fx.list_revision;
    fx.out.u.snapshot_end.status_sequence = status_sequence;
    fx.out.u.snapshot_end.fault_sequence = fault_seq;
    fx.out.u.snapshot_end.run_event_sequence = run_seq;
    fx.out.u.snapshot_end.library_revision = fx.status_library_revision;
    send_out();
}

static void send_run_event(uint32_t sequence)
{
    start_out(FURNACE_WIRE_MSG_RUN_EVENT);
    fx.out.u.run_event.sequence = sequence;
    fx.out.u.run_event.run_id = 41U;
    fx.out.u.run_event.event = 1U;
    send_out();
}

static void send_fault_event(uint32_t sequence)
{
    start_out(FURNACE_WIRE_MSG_FAULT_EVENT);
    fx.out.u.fault_event.sequence = sequence;
    fx.out.u.fault_event.fault_id = 3U;
    fx.out.u.fault_event.transition = 1U;
    send_out();
}

static void send_command_rejected(uint32_t request_id, uint8_t reason)
{
    start_out(FURNACE_WIRE_MSG_COMMAND_REJECTED);
    fx.out.u.command_rejected.request_id = request_id;
    fx.out.u.command_rejected.msg_type = FURNACE_WIRE_MSG_SNAPSHOT_REQUEST;
    fx.out.u.command_rejected.reason = reason;
    send_out();
}

/* The snapshot's SETTINGS (request_id 0), state STORED. */
static void send_snapshot_settings(int32_t reference)
{
    start_out(FURNACE_WIRE_MSG_SETTINGS);
    fx.out.u.settings.settings_state = 2U;
    fx.out.u.settings.planning_reference = reference;
    send_out();
}

/* HELLO answered, CAPABILITIES and a complete snapshot: run seq 5, fault seq 3, one fault. */
static void synchronize(uint8_t session, uint32_t status_sequence)
{
    send_hello_ack(HELLO_OK, session);
    send_capabilities(0U, session);
    send_status(status_sequence, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, session);
    send_fault_list(0U, status_sequence, 1U, 0U, 1U);
    send_snapshot_settings(230);
    send_snapshot_end(0U, status_sequence, 3U, 5U);
    advance(10U);
}

/* ---- scenarios -------------------------------------------------------------------------- */

static void hello_at_start(void)
{
    begin("hello at start");
    EXPECT(sent_since(0U, FURNACE_WIRE_MSG_HELLO) == 1U, "one HELLO at once");
    EXPECT(fx.last_hello.client_session_id == FIRST_CLIENT_ID, "HELLO names the client session");
    EXPECT(fx.last_hello.client_kind == 1U, "client kind HMI");
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTING, "connecting");
    EXPECT(obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE, "unavailable");
    EXPECT(furnace_hmi_controller_temperature_validity(obs()) ==
               FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE,
           "no temperature");
    end();
}

static void hello_retry(void)
{
    begin("hello retry");
    advance(FURNACE_HMI_CLIENT_HELLO_RETRY_MS - 50U);
    EXPECT(sent_since(0U, FURNACE_WIRE_MSG_HELLO) == 1U, "no second HELLO early");
    advance(100U);
    EXPECT(sent_since(0U, FURNACE_WIRE_MSG_HELLO) == 2U, "HELLO repeated after the retry time");
    end();
}

static void handshake_to_current(void)
{
    const furnace_hmi_controller_observation_t *o;

    begin("handshake to current");
    synchronize(SESSION_A, 10U);
    o = obs();
    EXPECT(o->link == FURNACE_HMI_LINK_CONNECTED, "connected");
    EXPECT(o->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT, "current");
    EXPECT(o->identity_known && o->session_id[0] == SESSION_A && o->session_id[15] == SESSION_A,
           "controller session");
    EXPECT(o->firmware_id == 1U && o->boot_count == 7U, "firmware and boot count");
    EXPECT(o->controller_proto_major == 0U && o->controller_proto_minor == 20U, "version 0.20");
    EXPECT(o->capabilities_valid && strcmp(o->model_id, "FX-SIM-A") == 0, "model");
    EXPECT(o->status_interval_ms == 200U && o->heartbeat_interval_ms == 500U &&
               o->link_silence_ms == 3000U,
           "intervals from CAPABILITIES");
    EXPECT(o->manual_max_minutes == 2880U, "Manual maximum from CAPABILITIES");
    EXPECT(o->status_valid && o->status_sequence == 10U, "status");
    EXPECT(o->temperature_decicelsius == 1234 &&
               o->temperature_validity == FURNACE_HMI_CONTROLLER_MEASURED_VALID &&
               o->temperature_age_ms == 120U,
           "temperature as sent");
    EXPECT(furnace_hmi_controller_temperature_validity(o) == FURNACE_HMI_VALUE_VALIDITY_CURRENT,
           "temperature current");
    EXPECT(o->measurement_state == 2U && o->measurement_qualified_s == 90U, "measurement");
    EXPECT(o->run_state == 2U && o->run_id == 41U && o->program_id == 3U &&
               o->program_revision == 2U && o->stage_index == 1U && o->stage_count == 4U,
           "run");
    EXPECT(o->setpoint_valid && o->setpoint_decicelsius == 1500 && o->heating_requested,
           "setpoint");
    EXPECT(o->manual_target_decicelsius == 1805 && o->manual_rate_decicelsius_per_min == 25 &&
               o->manual_remaining_s == 3000U,
           "manual values");
    EXPECT(o->heating_inhibited && o->latched_class == 2U && o->inhibit_ids == 0x8U &&
               o->unacknowledged_faults == 1U,
           "fault status");
    EXPECT(o->session_fresh && o->store_readiness == 1U && o->execution_active &&
               o->heating_authorized && o->door_state == 1U,
           "controller, lifecycle, equipment");
    EXPECT(o->storage == 3U && o->log_persistent, "storage and log persistence (WI-H13-c2)");
    EXPECT(o->warning_active, "the measurement warning (WI-H13-c2 review)");
    EXPECT(o->faults_valid && o->fault_count == 1U && o->faults[0].fault_id == 1U &&
               o->faults[0].latched && o->faults[0].condition_active,
           "fault list");
    EXPECT(o->faults[0].recovery == 6U && o->faults[0].category == 1U && o->faults[0].continuable &&
               o->faults[0].continued,
           "fault entry: recovery, category, continuation");
    EXPECT(o->decision_remaining_s == 95U && o->resume_allowed && o->continuable_ids == 0x400U,
           "decision and resume fields");
    EXPECT(o->assistance_remaining_s == 240U, "assistance time left (wire 0.17)");
    EXPECT(o->covered_repeats == 6U && o->previous_covered_repeats == 4U,
           "covered repeats of the run and of the previous session (wire 0.17)");
    EXPECT(o->faults[0].covered && o->faults[0].covered_repeats == 3U && o->faults[0].cover_exhaustions == 1U,
           "fault entry: cover counts (wire 0.17)");
    EXPECT(o->run_event_sequence == 5U && o->fault_event_sequence == 3U, "event sequences");
    EXPECT(sent_since(0U, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 0U,
           "no request: the controller sent the snapshot");
    end();
}

static void incompatible_version(void)
{
    begin("incompatible version");
    send_hello_ack_of_version(15U, HELLO_VERSION_UNSUPPORTED);
    advance(10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_INCOMPATIBLE, "incompatible");
    EXPECT(obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE, "unavailable");
    EXPECT(obs()->controller_version_known && obs()->controller_proto_minor == 15U,
           "controller version from the header");
    EXPECT(obs()->hello_result == HELLO_VERSION_UNSUPPORTED, "result");
    EXPECT(!obs()->identity_known, "no session from a refusal");
    advance(2000U);
    EXPECT(sent_since(0U, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 0U, "nothing but HELLO");
    end();
}

/* Verifies: REQ-FUN-024, TEST-012. A missing group replaces the previous sample. */
static void hold_observation(void)
{
    begin("Hold progress from STATUS");
    fx.hold = (struct furnace_wire_hold_progress){
        .hold_phase = 2U, .hold_condition = 2U, .stage_elapsed_s = 401U,
        .qualification_elapsed_s = 8U, .treatment_credited_s = 121U,
        .treatment_remaining_s = 239U, .interruption_count = 1U};
    synchronize(SESSION_A, 10U);
    EXPECT(obs()->hold.present && obs()->hold.phase == 2U && obs()->hold.condition == 2U &&
               obs()->hold.elapsed_s == 401U && obs()->hold.qualification_s == 8U &&
               obs()->hold.credited_s == 121U && obs()->hold.remaining_s == 239U &&
               obs()->hold.interruptions == 1U, "independent controller clocks");
    fx.hold.hold_phase = 0U;
    send_status(11U, 1200, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    EXPECT(!obs()->hold.present && obs()->hold.remaining_s == 0U, "no retained countdown");
    end();
}

/* Verifies: REQ-FUN-025, REQ-FUN-028, TEST-013, TEST-016. */
static void ramp_observation(void)
{
    begin("program timing and ramp from STATUS");
    fx.ramp = (struct furnace_wire_ramp_progress){.ramp_phase = 2U, .tracking_deviation = -17,
        .stage_elapsed_s = 601U, .ramp_nominal_s = 480U, .ramp_delay_s = 121U,
        .holdback_s = 19U, .target_wait_s = 7U};
    synchronize(SESSION_A, 10U);
    EXPECT(obs()->ramp.present && obs()->ramp.phase == 2U && obs()->ramp.deviation == -17 &&
               obs()->ramp.elapsed_s == 601U && obs()->ramp.nominal_s == 480U &&
               obs()->ramp.delay_s == 121U && obs()->ramp.holdback_s == 19U &&
               obs()->ramp.target_wait_s == 7U, "signed deviation and independent ramp clocks");
    EXPECT(obs()->timing.nominal_s == 3600U && obs()->timing.accepted_s == 3900U &&
               obs()->timing.running_s == 4012U && obs()->timing.limit_s == 5400U &&
               obs()->timing.overrun && obs()->timing.chamber && obs()->timing.process == 1234,
           "program clocks and chamber");
    fx.ramp.ramp_phase = 0U;
    send_status(11U, 1200, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    EXPECT(!obs()->ramp.present && obs()->ramp.delay_s == 0U, "no retained ramp");
    end();
}

/* Verifies: REQ-FUN-022, TEST-011. Never infer degraded operation from a warning. */
static void operating_mode_updates(void)
{
    begin("operating mode follows STATUS");
    fx.mode = 2U;
    fx.restrictions = 1U;
    synchronize(SESSION_A, 10U);
    EXPECT(obs()->operating_mode == 2U && obs()->restrictions_count == 1U, "degraded and restricted");
    fx.mode = 1U;
    fx.restrictions = 0U;
    send_status(11U, 1200, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    EXPECT(obs()->operating_mode == 1U && obs()->restrictions_count == 0U && obs()->warning_active,
           "normal mode can still carry a measurement warning");
    end();
}

static void silence_to_stale(void)
{
    size_t mark;

    begin("silence to stale");
    synchronize(SESSION_A, 10U);
    mark = fx.sent_count;
    advance(2900U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "current within link_silence_ms");
    advance(200U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent after link_silence_ms");
    EXPECT(obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE, "stale");
    EXPECT(obs()->status_valid && obs()->temperature_decicelsius == 1234, "data kept");
    EXPECT(furnace_hmi_controller_temperature_validity(obs()) == FURNACE_HMI_VALUE_VALIDITY_STALE,
           "temperature stale");
    EXPECT(obs()->status_age_ms >= 3000U, "age");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) >= 1U, "HELLO again");
    end();
}

static void reconnect_same_session(void)
{
    size_t mark;

    begin("reconnect, same controller session");
    synchronize(SESSION_A, 10U);
    advance(3200U);
    mark = fx.sent_count;
    send_hello_ack(HELLO_OK, SESSION_A);
    advance(10U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "snapshot requested");
    EXPECT(fx.last_snapshot_request.envelope.session_id[0] == SESSION_A &&
               fx.last_snapshot_request.envelope.client_session_id == FIRST_CLIENT_ID &&
               fx.last_snapshot_request.envelope.request_id == obs()->snapshot_request_id &&
               obs()->snapshot_request_id != 0U,
           "envelope");
    EXPECT(obs()->snapshot_request == FURNACE_HMI_REQUEST_PENDING, "pending");
    EXPECT(obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE, "stale until complete");
    send_status(30U, 1250, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(obs()->snapshot_request_id, 30U, 0U, 0U, 0U);
    send_snapshot_end(obs()->snapshot_request_id, 30U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "connected");
    EXPECT(obs()->snapshot_request == FURNACE_HMI_REQUEST_COMPLETED, "completed");
    EXPECT(obs()->temperature_decicelsius == 1250 && obs()->fault_count == 0U, "rebuilt");
    EXPECT(obs()->controller_session_changes == 0U, "no restart");
    end();
}

static void controller_restart(void)
{
    begin("controller restart");
    synchronize(SESSION_A, 10U);
    advance(3200U);
    send_hello_ack(HELLO_OK, SESSION_B);
    advance(10U);
    EXPECT(obs()->controller_session_changes == 1U, "restart seen");
    EXPECT(obs()->session_id[0] == SESSION_B, "new session");
    EXPECT(!obs()->status_valid && !obs()->capabilities_valid && !obs()->faults_valid,
           "old session's data discarded");
    EXPECT(obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE, "unavailable");
    EXPECT(obs()->link == FURNACE_HMI_LINK_SYNCHRONIZING, "synchronizing");
    send_capabilities(0U, SESSION_B);
    send_status(1U, 200, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_B);
    send_fault_list(0U, 1U, 0U, 0U, 0U);
    send_snapshot_end(0U, 1U, 0U, 0U);
    advance(10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "connected to the new session");
    EXPECT(strcmp(obs()->model_id, "FX-SIM-B") == 0 && obs()->temperature_decicelsius == 200 &&
               obs()->status_sequence == 1U,
           "new session's data");
    end();
}

/*
 * A restarted controller that drew the same session ID (improbable, not
 * impossible): its snapshot reports a status_sequence below one the client
 * already holds, which one session never does. Nothing old may be shown as current.
 */
static void restart_with_repeated_session_id(void)
{
    begin("restart with a repeated session ID");
    synchronize(SESSION_A, 100U);
    advance(3200U);
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    send_status(1U, 205, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(0U, 1U, 0U, 0U, 0U);
    send_snapshot_end(0U, 1U, 0U, 0U);
    advance(10U);
    EXPECT(obs()->controller_session_changes == 1U, "seen as another controller session");
    EXPECT(obs()->status_regressions == 1U, "counted");
    EXPECT(obs()->availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT,
           "the old session's status is never current");
    EXPECT(!obs()->status_valid || obs()->temperature_decicelsius != 1234, "old status discarded");
    EXPECT(obs()->snapshot_request == FURNACE_HMI_REQUEST_PENDING, "a new snapshot asked for");
    EXPECT(!obs()->capabilities_valid, "capabilities asked for again");
    send_capabilities(obs()->snapshot_request_id - 1U, SESSION_A);
    send_status(2U, 210, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(obs()->snapshot_request_id, 2U, 0U, 0U, 0U);
    send_snapshot_end(obs()->snapshot_request_id, 2U, 0U, 0U);
    advance(10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED && obs()->temperature_decicelsius == 210 &&
               obs()->status_sequence == 2U,
           "current with the new controller's data");
    end();
}

static void restart_unresolves_request(void)
{
    begin("restart leaves the request unresolved");
    synchronize(SESSION_A, 10U);
    advance(3200U);
    send_hello_ack(HELLO_OK, SESSION_A);
    advance(10U);
    EXPECT(obs()->snapshot_request == FURNACE_HMI_REQUEST_PENDING, "pending");
    send_hello_ack(HELLO_OK, SESSION_B);
    advance(10U);
    EXPECT(obs()->snapshot_request == FURNACE_HMI_REQUEST_UNRESOLVED, "unresolved, not replayed");
    end();
}

static void older_status_ignored(void)
{
    begin("older status ignored");
    synchronize(SESSION_A, 10U);
    send_status(9U, 999, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    EXPECT(obs()->status_sequence == 10U && obs()->temperature_decicelsius == 1234, "kept newer");
    send_status(12U, 1300, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    EXPECT(obs()->status_sequence == 12U && obs()->temperature_decicelsius == 1300,
           "newer applied; a gap in status is normal");
    end();
}

static void status_of_other_session(void)
{
    size_t mark;

    begin("status of another controller session");
    synchronize(SESSION_A, 10U);
    mark = fx.sent_count;
    send_status(1U, 500, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_B);
    advance(10U);
    EXPECT(obs()->controller_session_changes == 1U, "identity change seen");
    EXPECT(obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE, "unavailable");
    EXPECT(!obs()->capabilities_valid, "capabilities discarded");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) == 1U, "HELLO to resynchronize");
    end();
}

static void event_gap_requests_snapshot(void)
{
    size_t mark;

    begin("event gap requests a snapshot");
    synchronize(SESSION_A, 10U);
    mark = fx.sent_count;
    send_run_event(5U);
    send_run_event(6U);
    advance(10U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 0U, "in sequence: no request");
    EXPECT(obs()->run_event_sequence == 6U && obs()->event_gaps == 0U, "applied");
    send_run_event(8U);
    advance(10U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "gap: snapshot requested");
    EXPECT(obs()->event_gaps == 1U, "gap counted");
    end();
}

static void fault_event_refreshes_list(void)
{
    size_t mark;

    begin("fault event refreshes the fault list");
    synchronize(SESSION_A, 10U);
    mark = fx.sent_count;
    send_fault_event(4U);
    advance(10U);
    EXPECT(obs()->fault_event_sequence == 4U && obs()->event_gaps == 0U, "in sequence");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "list asked again");
    end();
}

static void corrupt_and_garbage(void)
{
    static const uint8_t garbage[] = {0x13U, 0x37U, 0xFFU, 0x00U, 0x02U, 0x00U, 0x41U};

    begin("corruption and garbage");
    synchronize(SESSION_A, 10U);
    (void)fx.controller_port.write(fx.controller_port.context, garbage, sizeof(garbage));
    start_out(FURNACE_WIRE_MSG_STATUS);
    send_status(11U, 777, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    /* The same status again, one byte flipped on the wire: the CRC fails. */
    fx.tx.encoded[8] ^= 0x10U;
    (void)fx.controller_port.write(fx.controller_port.context, fx.tx.encoded, fx.tx.encoded_len);
    send_status(12U, 888, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    EXPECT(obs()->frames_dropped >= 2U, "invalid frames dropped and counted");
    EXPECT(obs()->status_sequence == 12U && obs()->temperature_decicelsius == 888,
           "valid frames still applied");
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "link unaffected");
    end();
}

static void heartbeat_when_idle(void)
{
    size_t mark;

    begin("heartbeat when idle");
    synchronize(SESSION_A, 10U);
    mark = fx.sent_count;
    for (uint32_t i = 0U; i < 4U; i++) {
        send_status(11U + i, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
        advance(200U);
    }
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HEARTBEAT) >= 1U, "HEARTBEAT within the interval");
    EXPECT(fx.last_heartbeat.client_session_id == FIRST_CLIENT_ID, "names the client session");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) == 0U, "no HELLO while current");
    end();
}

static void duplicate_on_first_request(void)
{
    size_t mark;

    begin("duplicate on the first request: a new client session");
    synchronize(SESSION_A, 10U);
    advance(3200U);
    send_hello_ack(HELLO_OK, SESSION_A);
    advance(10U);
    mark = fx.sent_count;
    send_command_rejected(obs()->snapshot_request_id, REJECT_DUPLICATE_REQUEST);
    advance(10U);
    EXPECT(obs()->snapshot_request == FURNACE_HMI_REQUEST_REJECTED &&
               obs()->snapshot_reject_reason == REJECT_DUPLICATE_REQUEST,
           "rejected with its reason");
    EXPECT(obs()->client_session_id != FIRST_CLIENT_ID && obs()->client_session_id != 0U,
           "new client session");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) == 1U &&
               fx.last_hello.client_session_id == obs()->client_session_id,
           "HELLO with the new client session");
    end();
}

static void rejected_request(void)
{
    size_t mark;

    begin("rejected request");
    synchronize(SESSION_A, 10U);
    advance(3200U);
    send_hello_ack(HELLO_OK, SESSION_A);
    advance(10U);
    mark = fx.sent_count;
    send_command_rejected(obs()->snapshot_request_id, REJECT_MALFORMED);
    advance(10U);
    EXPECT(obs()->snapshot_request == FURNACE_HMI_REQUEST_REJECTED &&
               obs()->snapshot_reject_reason == REJECT_MALFORMED,
           "rejected");
    EXPECT(obs()->client_session_id == FIRST_CLIENT_ID, "same client session");
    EXPECT(obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_STALE, "still stale");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 0U, "no retry at once");
    advance(FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS + 100U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "asked again after the timeout");
    end();
}

static void sync_timeout_requests(void)
{
    size_t mark;

    begin("synchronization timeout asks for the snapshot");
    send_hello_ack(HELLO_OK, SESSION_A);
    advance(10U);
    mark = fx.sent_count;
    advance(FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS + 100U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_CAPABILITIES_REQUEST) == 1U, "capabilities asked");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "snapshot asked");
    EXPECT(obs()->link == FURNACE_HMI_LINK_SYNCHRONIZING, "still synchronizing");
    end();
}

static void fault_list_paged(void)
{
    begin("fault list in two frames");
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    send_status(10U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(0U, 10U, 20U, 0U, 16U);
    send_fault_list(0U, 10U, 20U, 16U, 4U);
    send_snapshot_end(0U, 10U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->faults_valid && obs()->fault_count == 20U, "20 entries");
    EXPECT(obs()->faults[0].fault_id == 1U && obs()->faults[19].fault_id == 20U, "in order");
    end();
}

static void client_messages_ignored(void)
{
    begin("client-direction messages ignored");
    synchronize(SESSION_A, 10U);
    start_out(FURNACE_WIRE_MSG_HELLO);
    fx.out.u.hello.client_session_id = 99U;
    fx.out.u.hello.client_kind = 1U;
    send_out();
    advance(10U);
    EXPECT(obs()->frames_ignored == 1U, "counted");
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "no effect");
    end();
}

static void bounded_poll(void)
{
    static uint8_t noise[2000];

    begin("bounded poll");
    (void)memset(noise, 0x55, sizeof(noise));
    (void)fx.controller_port.write(fx.controller_port.context, noise, sizeof(noise));
    fx.now += 10U;
    furnace_hmi_controller_client_poll(&fx.client, fx.now);
    EXPECT(fx.link.b_to_a.count >= sizeof(noise) - FURNACE_HMI_CLIENT_POLL_BYTES,
           "one poll reads at most FURNACE_HMI_CLIENT_POLL_BYTES");
    end();
}

static void stale_temperature_from_controller(void)
{
    begin("temperature validity as the controller marks it");
    synchronize(SESSION_A, 10U);
    send_status(11U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_STALE, SESSION_A);
    advance(10U);
    EXPECT(furnace_hmi_controller_temperature_validity(obs()) == FURNACE_HMI_VALUE_VALIDITY_STALE,
           "controller STALE");
    send_status(12U, 0, FURNACE_HMI_CONTROLLER_MEASURED_UNAVAILABLE, SESSION_A);
    advance(10U);
    EXPECT(furnace_hmi_controller_temperature_validity(obs()) ==
               FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE,
           "controller UNAVAILABLE");
    end();
}

static void clock_wrap(void)
{
    const furnace_hmi_controller_client_config_t config = {
        .port = furnace_hmi_loopback_port_a(&fx.link),
        .new_client_session_id = issue_client_id,
        .id_context = &fx,
    };

    begin("clock wrap");
    fx.now = UINT32_C(0xFFFFFE00);
    furnace_hmi_controller_client_init(&fx.client, &config, fx.now);
    synchronize(SESSION_A, 10U);
    advance(1000U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "current across the wrap");
    advance(2500U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent across the wrap");
    end();
}

/* ---- scenarios from the M21-3 protocol review -------------------------------------------- */

/* A periodic STATUS newer than the snapshot arrives before its end: normal (spec: Snapshot). */
static void periodic_status_within_snapshot(void)
{
    begin("periodic status within a snapshot");
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    send_status(10U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_status(11U, 1240, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(0U, 10U, 1U, 0U, 1U);
    send_snapshot_end(0U, 10U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "connected");
    EXPECT(obs()->controller_session_changes == 0U && obs()->status_regressions == 0U,
           "no session change");
    EXPECT(obs()->status_sequence == 11U && obs()->temperature_decicelsius == 1240,
           "the newer status kept");
    end();
}

/* A refresh while connected whose end is lost: asked again; the list is marked outdated. */
static void lost_end_while_connected(void)
{
    size_t mark;

    begin("lost snapshot end while connected");
    synchronize(SESSION_A, 10U);
    send_fault_event(4U);
    advance(10U);
    EXPECT(obs()->faults_outdated, "list outdated while refreshed");
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "status still current");
    mark = fx.sent_count;
    for (uint32_t i = 0U; i < 16U; i++) {
        send_status(11U + i, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
        advance(200U);
    }
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "asked again after the timeout");
    send_status(30U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(obs()->snapshot_request_id, 30U, 2U, 0U, 2U);
    send_snapshot_end(obs()->snapshot_request_id, 30U, 4U, 5U);
    advance(10U);
    EXPECT(!obs()->faults_outdated && obs()->fault_count == 2U, "list refreshed");
    end();
}

static void lost_fault_page(void)
{
    begin("lost fault list page");
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    send_status(10U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(0U, 10U, 20U, 16U, 4U); /* page 0 lost */
    send_snapshot_end(0U, 10U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->snapshots_incomplete == 1U, "counted");
    EXPECT(!obs()->faults_valid && obs()->link == FURNACE_HMI_LINK_SYNCHRONIZING,
           "not applied, not current");
    advance(FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS + 100U);
    EXPECT(obs()->snapshot_request == FURNACE_HMI_REQUEST_PENDING, "asked again");
    end();
}

static void missing_only_page(void)
{
    begin("missing only fault list page");
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    send_status(10U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_snapshot_end(0U, 10U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->snapshots_incomplete == 1U && !obs()->faults_valid,
           "no list is not an empty list");
    EXPECT(obs()->availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT, "not current");
    end();
}

static void superseded_snapshot(void)
{
    uint32_t first;

    begin("superseded snapshot");
    synchronize(SESSION_A, 10U);
    send_fault_event(4U);
    advance(10U);
    first = obs()->snapshot_request_id;
    for (uint32_t i = 0U; i < 16U; i++) {
        send_status(11U + i, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
        advance(200U);
    }
    EXPECT(obs()->snapshot_request_id != first, "a newer request");
    send_fault_list(first, 20U, 3U, 0U, 3U);
    send_snapshot_end(first, 20U, 4U, 5U);
    advance(10U);
    EXPECT(obs()->faults_outdated && obs()->fault_count == 1U, "the superseded end ignored");
    send_fault_list(obs()->snapshot_request_id, 27U, 2U, 0U, 2U);
    send_snapshot_end(obs()->snapshot_request_id, 27U, 4U, 5U);
    advance(10U);
    EXPECT(!obs()->faults_outdated && obs()->fault_count == 2U, "the newer end applied");
    end();
}

static void events_during_first_snapshot(void)
{
    size_t mark;

    begin("events during the first snapshot");
    mark = fx.sent_count;
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    send_status(10U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_event(4U); /* after the snapshot's instant: fault sequence 3 */
    send_run_event(5U);   /* already in the snapshot */
    send_fault_list(0U, 10U, 1U, 0U, 1U);
    send_snapshot_end(0U, 10U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "connected");
    EXPECT(obs()->run_event_sequence == 5U && obs()->event_gaps == 0U, "run event in the snapshot");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U && obs()->faults_outdated,
           "the later fault asks for the list again");
    end();
}

static void request_id_exhausted(void)
{
    size_t mark;

    begin("request ID exhausted");
    synchronize(SESSION_A, 10U);
    fx.client.next_request_id = UINT32_MAX;
    mark = fx.sent_count;
    send_fault_event(4U);
    advance(10U);
    EXPECT(obs()->client_session_id != FIRST_CLIENT_ID, "a new client session");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) == 1U, "HELLO with it");
    EXPECT(fx.last_snapshot_request.envelope.request_id != UINT32_MAX, "2^32-1 never sent");
    end();
}

static void absurd_intervals(void)
{
    begin("absurd link intervals");
    send_hello_ack(HELLO_OK, SESSION_A);
    fill_capabilities(0U, SESSION_A);
    fx.out.u.capabilities.link_silence_ms = 0U;
    send_out();
    fill_capabilities(0U, SESSION_A);
    fx.out.u.capabilities.link_silence_ms = UINT32_MAX;
    send_out();
    send_status(10U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(0U, 10U, 0U, 0U, 0U);
    send_snapshot_end(0U, 10U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->capabilities_rejected == 2U, "both refused");
    EXPECT(!obs()->capabilities_valid, "no capabilities accepted");
    EXPECT(obs()->availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT, "never current");
    end();
}

static void rejections_send_hello(void)
{
    size_t mark;

    begin("NOT_CONNECTED and STALE_SESSION send HELLO");
    synchronize(SESSION_A, 10U);
    send_fault_event(4U);
    advance(10U);
    mark = fx.sent_count;
    send_command_rejected(obs()->snapshot_request_id, REJECT_NOT_CONNECTED);
    advance(10U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) == 1U, "HELLO after NOT_CONNECTED");
    send_fault_event(5U);
    advance(10U);
    mark = fx.sent_count;
    send_command_rejected(obs()->snapshot_request_id, REJECT_STALE_SESSION);
    advance(10U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) == 1U, "HELLO after STALE_SESSION");
    end();
}

static void lost_hello_ack(void)
{
    begin("lost HELLO_ACK");
    advance(FURNACE_HMI_CLIENT_HELLO_RETRY_MS + 50U);
    EXPECT(sent_since(0U, FURNACE_WIRE_MSG_HELLO) == 2U, "HELLO again");
    synchronize(SESSION_A, 10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "connected on the second answer");
    end();
}

static void duplicate_on_capabilities_request(void)
{
    size_t mark;

    begin("duplicate on the capabilities request: a new client session");
    synchronize(SESSION_A, 10U);
    send_status(1U, 500, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_B);
    advance(10U);
    send_hello_ack(HELLO_OK, SESSION_B);
    advance(10U);
    mark = fx.sent_count;
    send_command_rejected(fx.client.capabilities_request_id, REJECT_DUPLICATE_REQUEST);
    advance(10U);
    EXPECT(obs()->client_session_id != FIRST_CLIENT_ID, "new client session");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) == 1U, "HELLO with it");
    end();
}

static void older_periodic_status_recovers(void)
{
    size_t mark;

    begin("older periodic status asks for a snapshot");
    synchronize(SESSION_A, 10U);
    send_status(12U, 1300, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    mark = fx.sent_count;
    send_status(11U, 1250, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    EXPECT(obs()->temperature_decicelsius == 1300, "the older one not shown");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "snapshot asked (spec)");
    EXPECT(obs()->controller_session_changes == 0U, "no session change while connected");
    end();
}

/* ---- commands (M21-5) ------------------------------------------------------------------- */

#define RUN_COMMAND_PAUSE 1U
#define RUN_COMMAND_STOP 3U
#define RUN_COMMAND_MANUAL_START 6U
#define REJECT_QUEUE_FULL 5U
#define REJECT_STOP_UNRESOLVED 13U
#define RECOVERY_CONDITION_ACTIVE 2U
#define RECOVERY_RECOVERED 7U

static uint32_t status_sequence;

/* Synchronize with session A, commands allowed. */
static void begin_commands(const char *name)
{
    begin(name);
    fx.commands_allowed = true;
    status_sequence = 10U;
    synchronize(SESSION_A, status_sequence);
}

/* Advance ms with the controller's periodic STATUS, so the link stays current. */
static void keep_current(uint32_t ms)
{
    do {
        const uint32_t step = (ms > 200U) ? 200U : ms;

        status_sequence++;
        send_status(status_sequence, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
        advance(step);
        ms -= step;
    } while (ms > 0U);
}

/* The envelope of the newest command the client sent. */
static const struct furnace_wire_envelope *last_envelope(void)
{
    const struct furnace_wire_message *m = &fx.last_command;

    switch (fx.last_command_type) {
    case FURNACE_WIRE_MSG_START_PREPARE:
        return &m->u.start_prepare.envelope;
    case FURNACE_WIRE_MSG_MANUAL_START:
        return &m->u.manual_start.envelope;
    case FURNACE_WIRE_MSG_MANUAL_RETARGET:
        return &m->u.manual_retarget.envelope;
    case FURNACE_WIRE_MSG_MANUAL_SET_LENGTH:
        return &m->u.manual_set_length.envelope;
    case FURNACE_WIRE_MSG_RUN_PAUSE:
        return &m->u.run_pause.envelope;
    case FURNACE_WIRE_MSG_RESUME_REQUEST:
        return &m->u.resume_request.envelope;
    case FURNACE_WIRE_MSG_RUN_CONTINUE:
        return &m->u.run_continue.envelope;
    case FURNACE_WIRE_MSG_RUN_STOP:
        return &m->u.run_stop.envelope;
    case FURNACE_WIRE_MSG_FAULT_ACKNOWLEDGE:
        return &m->u.fault_acknowledge.envelope;
    case FURNACE_WIRE_MSG_FAULT_RECOVERY_REQUEST:
        return &m->u.fault_recovery_request.envelope;
    case FURNACE_WIRE_MSG_PROGRAM_SAVE:
        return &m->u.program_save.envelope;
    case FURNACE_WIRE_MSG_PROGRAM_DELETE:
        return &m->u.program_delete.envelope;
    case FURNACE_WIRE_MSG_START_REQUEST:
        return &m->u.start_request.envelope;
    case FURNACE_WIRE_MSG_START_CONFIRM:
        return &m->u.start_confirm.envelope;
    case FURNACE_WIRE_MSG_START_CANCEL:
        return &m->u.start_cancel.envelope;
    case FURNACE_WIRE_MSG_SETTING_CHANGE:
        return &m->u.setting_change.envelope;
    case FURNACE_WIRE_MSG_CLOCK_SET:
        return &m->u.clock_set.envelope;
    case FURNACE_WIRE_MSG_CONTROLLER_RESTART:
        return &m->u.controller_restart.envelope;
    case FURNACE_WIRE_MSG_RECORDING_CHANGE:
        return &m->u.recording_change.envelope;
    default:
        return NULL;
    }
}

static uint32_t last_request_id(void)
{
    const struct furnace_wire_envelope *e = last_envelope();

    return (e != NULL) ? e->request_id : 0U;
}

static furnace_hmi_command_local_t submit(furnace_hmi_command_kind_t kind, uint32_t submission)
{
    const furnace_hmi_command_t command = {
        .kind = kind,
        .start_generation = obs()->start_generation,
        .run_id = 77U,
        .target_decicelsius = 600,
        .rate_decicelsius_per_min = 20,
        .session_minutes = 60U,
        .fault_id = 3U,
        .source = 1U,
    };
    const furnace_hmi_command_local_t refusal =
        furnace_hmi_controller_client_submit(&fx.client, &command, submission);

    advance(10U);
    return refusal;
}

static void send_run_result(bool accepted, uint32_t request_id, uint8_t command, uint8_t reason,
                            uint32_t run_id)
{
    start_out(accepted ? FURNACE_WIRE_MSG_RUN_COMMAND_ACCEPTED
                       : FURNACE_WIRE_MSG_RUN_COMMAND_REJECTED);
    if (accepted) {
        fx.out.u.run_command_accepted.request_id = request_id;
        fx.out.u.run_command_accepted.command = command;
        fx.out.u.run_command_accepted.reason = reason;
        fx.out.u.run_command_accepted.run_id = run_id;
    } else {
        fx.out.u.run_command_rejected.request_id = request_id;
        fx.out.u.run_command_rejected.command = command;
        fx.out.u.run_command_rejected.reason = reason;
        fx.out.u.run_command_rejected.blocking_conditions = 0x24U;
        fx.out.u.run_command_rejected.run_id = run_id;
    }
    send_out();
    advance(10U);
}

static void send_rejected_command(uint32_t request_id, uint16_t msg_type, uint8_t reason)
{
    start_out(FURNACE_WIRE_MSG_COMMAND_REJECTED);
    fx.out.u.command_rejected.request_id = request_id;
    fx.out.u.command_rejected.msg_type = msg_type;
    fx.out.u.command_rejected.reason = reason;
    send_out();
    advance(10U);
}

static void command_not_sent_unless_current(void)
{
    size_t mark;

    begin("command not sent unless current");
    fx.commands_allowed = true;
    mark = fx.sent_count;
    EXPECT(submit(FURNACE_HMI_COMMAND_MANUAL_START, 5U) == FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT,
           "refused while connecting");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_MANUAL_START) == 0U, "nothing sent");
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_IDLE, "the slot is unchanged");
    EXPECT(obs()->command_refusal.submission == 5U &&
               obs()->command_refusal.kind == FURNACE_HMI_COMMAND_MANUAL_START &&
               obs()->command_refusal.reason == FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT,
           "the refusal is reported");
    synchronize(SESSION_A, 10U);
    advance(3100U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent");
    EXPECT(submit(FURNACE_HMI_COMMAND_PAUSE, 6U) == FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT,
           "refused while silent");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RUN_PAUSE) == 0U, "nothing sent while silent");
    end();
}

static void manual_start_accepted(void)
{
    const struct furnace_wire_manual_start *m = &fx.last_command.u.manual_start;
    const furnace_hmi_command_outcome_t *c;
    uint32_t id;

    begin_commands("manual start accepted");
    EXPECT(submit(FURNACE_HMI_COMMAND_MANUAL_START, 7U) == FURNACE_HMI_COMMAND_LOCAL_NONE, "sent");
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_MANUAL_START, "MANUAL_START on the wire");
    EXPECT(m->target == 600 && m->rate == 20 && m->session_minutes == 60U, "its fields");
    EXPECT(m->envelope.session_id[0] == SESSION_A && m->envelope.session_id[15] == SESSION_A &&
               m->envelope.client_session_id == FIRST_CLIENT_ID,
           "the envelope names both sessions");
    id = m->envelope.request_id;
    c = &obs()->command;
    EXPECT(c->state == FURNACE_HMI_COMMAND_PENDING && c->submission == 7U &&
               c->kind == FURNACE_HMI_COMMAND_MANUAL_START && c->request_id == id &&
               c->attempts == 1U,
           "pending, never accepted on sending");
    send_run_result(true, id, RUN_COMMAND_MANUAL_START, 0U, 91U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->run_id == 91U, "accepted with its run");
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_IDLE, "the Stop slot is untouched");
    end();
}

static void run_command_rejected(void)
{
    const furnace_hmi_command_outcome_t *c = &obs()->command;

    begin_commands("run command rejected");
    (void)submit(FURNACE_HMI_COMMAND_PAUSE, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_RUN_PAUSE &&
               fx.last_command.u.run_pause.run_id == 77U,
           "RUN_PAUSE names the run");
    send_run_result(false, last_request_id(), RUN_COMMAND_PAUSE, 9U, 77U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == 9U &&
               c->blocking_conditions == 0x24U && c->run_id == 77U,
           "rejected with the controller's reason and conditions");
    end();
}

static void result_of_another_request_ignored(void)
{
    begin_commands("result of another request ignored");
    (void)submit(FURNACE_HMI_COMMAND_RESUME, 1U);
    send_run_result(true, last_request_id() + 5U, 2U, 0U, 77U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_PENDING, "still pending");
    end();
}

static void busy_slot_refused_without_losing_the_pending(void)
{
    uint32_t id;

    begin_commands("busy slot refused");
    (void)submit(FURNACE_HMI_COMMAND_MANUAL_START, 1U);
    id = last_request_id();
    EXPECT(submit(FURNACE_HMI_COMMAND_PAUSE, 2U) == FURNACE_HMI_COMMAND_LOCAL_BUSY,
           "a second ordinary command is refused");
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_MANUAL_START, "nothing else sent");
    EXPECT(obs()->command.submission == 1U && obs()->command.state == FURNACE_HMI_COMMAND_PENDING,
           "the pending command keeps its outcome");
    EXPECT(obs()->command_refusal.submission == 2U &&
               obs()->command_refusal.reason == FURNACE_HMI_COMMAND_LOCAL_BUSY,
           "the refusal is reported apart");
    EXPECT(submit(FURNACE_HMI_COMMAND_STOP, 3U) == FURNACE_HMI_COMMAND_LOCAL_NONE,
           "Stop is never blocked by an ordinary command");
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_RUN_STOP, "RUN_STOP sent");
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_PENDING && obs()->stop.submission == 3U,
           "Stop pending in its slot");
    EXPECT(submit(FURNACE_HMI_COMMAND_STOP, 4U) == FURNACE_HMI_COMMAND_LOCAL_BUSY,
           "a second Stop while one is pending");
    send_run_result(true, id, RUN_COMMAND_MANUAL_START, 0U, 91U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_ACCEPTED, "the first still completes");
    end();
}

static void invalid_kind_refused(void)
{
    begin_commands("invalid kind refused");
    EXPECT(submit(FURNACE_HMI_COMMAND_NONE, 1U) == FURNACE_HMI_COMMAND_LOCAL_INVALID, "NONE");
    EXPECT(submit(FURNACE_HMI_COMMAND_COUNT, 2U) == FURNACE_HMI_COMMAND_LOCAL_INVALID, "COUNT");
    EXPECT(fx.last_command_type == 0U, "nothing sent");
    EXPECT(obs()->command_refusal.submission == 2U &&
               obs()->command_refusal.reason == FURNACE_HMI_COMMAND_LOCAL_INVALID,
           "reported as invalid");
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_IDLE &&
               obs()->stop.state == FURNACE_HMI_COMMAND_IDLE,
           "both slots unchanged");
    end();
}

static void retried_under_the_same_request_id(void)
{
    uint32_t id;
    size_t mark;

    begin_commands("retried under the same request id");
    mark = fx.sent_count;
    (void)submit(FURNACE_HMI_COMMAND_RESUME, 1U);
    id = last_request_id();
    keep_current(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS - 100U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RESUME_REQUEST) == 1U, "not again too early");
    keep_current(200U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RESUME_REQUEST) == 2U, "sent again");
    EXPECT(last_request_id() == id, "under the same request_id");
    EXPECT(obs()->command.attempts == 2U, "two attempts");
    send_run_result(true, id, 2U, 0U, 77U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_ACCEPTED, "the retry's answer");
    end();
}

static void no_answer_is_unresolved(void)
{
    size_t mark;

    begin_commands("no answer is unresolved");
    mark = fx.sent_count;
    (void)submit(FURNACE_HMI_COMMAND_MANUAL_RETARGET, 1U);
    EXPECT(fx.last_command.u.manual_retarget.run_id == 77U &&
               fx.last_command.u.manual_retarget.target == 600 &&
               fx.last_command.u.manual_retarget.rate == 20,
           "MANUAL_RETARGET fields");
    keep_current(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS * (FURNACE_HMI_CLIENT_COMMAND_ATTEMPTS + 1U));
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_MANUAL_RETARGET) == FURNACE_HMI_CLIENT_COMMAND_ATTEMPTS,
           "every attempt and no more");
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->command.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_NO_ANSWER,
           "unresolved, never assumed");
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "the link itself is fine");
    end();
}

static void duplicate_on_retry_is_unresolved(void)
{
    uint32_t id;

    begin_commands("duplicate on retry is unresolved");
    (void)submit(FURNACE_HMI_COMMAND_MANUAL_SET_LENGTH, 1U);
    EXPECT(fx.last_command.u.manual_set_length.run_id == 77U &&
               fx.last_command.u.manual_set_length.session_minutes == 60U,
           "MANUAL_SET_LENGTH fields");
    id = last_request_id();
    keep_current(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS + 100U);
    send_rejected_command(id, FURNACE_WIRE_MSG_MANUAL_SET_LENGTH, REJECT_DUPLICATE_REQUEST);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->command.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_DUPLICATE,
           "the outcome is unresolved");
    end();
}

static void service_refusal(void)
{
    begin_commands("service refusal");
    (void)submit(FURNACE_HMI_COMMAND_CONTINUE, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_RUN_CONTINUE &&
               fx.last_command.u.run_continue.run_id == 77U,
           "RUN_CONTINUE names the run");
    send_rejected_command(last_request_id(), FURNACE_WIRE_MSG_RUN_CONTINUE, REJECT_QUEUE_FULL);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_REFUSED &&
               obs()->command.reason == REJECT_QUEUE_FULL,
           "refused by the service, with its reason");
    keep_current(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS * 2U);
    EXPECT(sent_since(0U, FURNACE_WIRE_MSG_RUN_CONTINUE) == 1U, "never sent again by itself");
    end();
}

static void link_lost_ends_an_ordinary_command(void)
{
    size_t mark;

    begin_commands("link lost ends an ordinary command");
    advance(2000U); /* no STATUS from here: silence comes long before the attempts run out */
    (void)submit(FURNACE_HMI_COMMAND_MANUAL_START, 1U);
    advance(1100U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent");
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->command.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_LINK_LOST,
           "unresolved: the operator's intent ends with the link");
    mark = fx.sent_count;
    status_sequence = 40U;
    synchronize(SESSION_A, status_sequence);
    keep_current(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS * 2U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_MANUAL_START) == 0U,
           "a Start is never sent again after a reconnect");
    end();
}

/* WI-H07, TEST-006. No FAULT_EVENT accompanies these changes. */
static void list_revision_refresh(void)
{
    size_t mark;
    uint32_t first;

    begin_commands("covered clear, repeat, rollover and concurrent Stop");
    mark = fx.sent_count;
    fx.list_revision = UINT32_MAX;
    keep_current(200U);
    first = obs()->snapshot_request_id;
    EXPECT(obs()->faults_outdated && obs()->fault_count == 1U, "retain the last list as outdated");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "revision requests a snapshot");
    (void)submit(FURNACE_HMI_COMMAND_STOP, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_RUN_STOP, "Stop proceeds during refresh");
    fx.list_revision = 0U;
    keep_current(400U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 1U, "coalesce while pending");
    fx.list_revision = UINT32_MAX;
    send_fault_list(first, 11U, 0U, 0U, 0U);
    send_snapshot_end(first, 11U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->faults_outdated && obs()->fault_count == 1U, "no stale empty list applied");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 2U, "one follow-up after wrap");
    fx.list_revision = 0U;
    send_fault_list(obs()->snapshot_request_id, 13U, 2U, 0U, 2U);
    send_snapshot_end(obs()->snapshot_request_id, 13U, 3U, 5U);
    advance(10U);
    keep_current(200U);
    EXPECT(!obs()->faults_outdated && obs()->fault_count == 2U, "complete list despite unchanged event sequence");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_SNAPSHOT_REQUEST) == 2U, "matching status stays quiet");
    end();
}

static void stop_survives_a_reconnect(void)
{
    uint32_t id;
    size_t mark;

    begin_commands("stop survives a reconnect");
    (void)submit(FURNACE_HMI_COMMAND_STOP, 1U);
    EXPECT(fx.last_command.u.run_stop.run_id == 77U, "RUN_STOP names the run");
    id = last_request_id();
    advance(3100U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent");
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_PENDING, "the Stop stays pending");
    mark = fx.sent_count;
    advance(2000U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RUN_STOP) == 0U, "not sent while silent");
    status_sequence = 40U;
    synchronize(SESSION_A, status_sequence);
    keep_current(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS + 100U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RUN_STOP) >= 1U, "sent again after the reconnect");
    EXPECT(last_request_id() == id, "under the same request_id");
    send_run_result(true, id, RUN_COMMAND_STOP, 0U, 77U);
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_ACCEPTED, "its result");
    end();
}

/* WI-H15, REQ-NFR-008. Cold HMI initialization, not a live link retry.
 * Retain the controller session and the transport, with both result slots
 * unanswered. Capture every message emitted by the restarted client.
 */
static void hmi_restart_discards_pending_commands(void)
{
    const furnace_hmi_controller_client_config_t config = {
        .port = furnace_hmi_loopback_port_a(&fx.link),
        .new_client_session_id = issue_client_id,
        .id_context = &fx,
    };
    size_t mark;

    begin_commands("HMI restart with unanswered Pause and Stop");
    (void)submit(FURNACE_HMI_COMMAND_PAUSE, 1U);
    (void)submit(FURNACE_HMI_COMMAND_STOP, 2U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_PENDING &&
               obs()->stop.state == FURNACE_HMI_COMMAND_PENDING, "both pending before restart");
    EXPECT(sent_since(0U, FURNACE_WIRE_MSG_RUN_PAUSE) == 1U &&
               sent_since(0U, FURNACE_WIRE_MSG_RUN_STOP) == 1U, "requests left the HMI");
    mark = fx.sent_count;
    fx.commands_allowed = false;
    furnace_hmi_controller_client_init(&fx.client, &config, fx.now);
    advance(0U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) == 1U &&
               fx.last_hello.client_session_id != FIRST_CLIENT_ID &&
               fx.last_hello.client_session_id != 0U, "fresh client identity");
    EXPECT(!obs()->status_valid && obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE,
           "old observations discarded");
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    send_status(50U, 890, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    EXPECT(obs()->availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT,
           "a status alone cannot complete recovery");
    send_fault_list(0U, 50U, 0U, 0U, 0U);
    send_snapshot_settings(230);
    send_snapshot_end(0U, 50U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT &&
               obs()->temperature_decicelsius == 890 && obs()->fault_count == 0U,
           "rebuilt the new view without prior events");
    status_sequence = 50U;
    keep_current(2U * FURNACE_HMI_CLIENT_COMMAND_RETRY_MS + 100U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_IDLE &&
               obs()->stop.state == FURNACE_HMI_COMMAND_IDLE, "no pending intent recovered");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RUN_PAUSE) == 0U &&
               sent_since(mark, FURNACE_WIRE_MSG_RUN_STOP) == 0U, "no replay after restart");
    end();
}

static void session_change_unresolves_both(void)
{
    begin_commands("session change unresolves both");
    (void)submit(FURNACE_HMI_COMMAND_PAUSE, 1U);
    (void)submit(FURNACE_HMI_COMMAND_STOP, 2U);
    synchronize(SESSION_B, 3U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->command.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_SESSION_CHANGED,
           "ordinary unresolved");
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->stop.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_SESSION_CHANGED,
           "Stop unresolved: the restart ended the run");
    end();
}

static void stop_unresolved_by_the_controller(void)
{
    begin_commands("stop unresolved by the controller");
    (void)submit(FURNACE_HMI_COMMAND_STOP, 1U);
    send_rejected_command(last_request_id(), FURNACE_WIRE_MSG_RUN_STOP, REJECT_STOP_UNRESOLVED);
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->stop.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_STOP,
           "STOP_UNRESOLVED is unresolved, not refused");
    end();
}

static void stop_gives_up_after_its_attempts(void)
{
    size_t mark;

    begin_commands("stop gives up after its attempts");
    mark = fx.sent_count;
    (void)submit(FURNACE_HMI_COMMAND_STOP, 1U);
    keep_current(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS * (FURNACE_HMI_CLIENT_STOP_ATTEMPTS + 1U));
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RUN_STOP) == FURNACE_HMI_CLIENT_STOP_ATTEMPTS,
           "every Stop attempt");
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->stop.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_NO_ANSWER,
           "then unresolved");
    end();
}

static void fault_acknowledgement(void)
{
    const furnace_hmi_command_outcome_t *c = &obs()->command;

    begin_commands("fault acknowledgement");
    (void)submit(FURNACE_HMI_COMMAND_FAULT_ACKNOWLEDGE, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_FAULT_ACKNOWLEDGE &&
               fx.last_command.u.fault_acknowledge.fault_id == 3U &&
               fx.last_command.u.fault_acknowledge.source == 1U,
           "FAULT_ACKNOWLEDGE names the entry");
    start_out(FURNACE_WIRE_MSG_FAULT_ACKNOWLEDGE_RESULT);
    fx.out.u.fault_acknowledge_result.request_id = last_request_id();
    fx.out.u.fault_acknowledge_result.fault_id = 3U;
    fx.out.u.fault_acknowledge_result.source = 1U;
    fx.out.u.fault_acknowledge_result.result = 1U; /* NOT_FOUND */
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == 1U, "NOT_FOUND rejected");

    (void)submit(FURNACE_HMI_COMMAND_FAULT_ACKNOWLEDGE, 2U);
    start_out(FURNACE_WIRE_MSG_FAULT_ACKNOWLEDGE_RESULT);
    fx.out.u.fault_acknowledge_result.request_id = last_request_id();
    fx.out.u.fault_acknowledge_result.fault_id = 3U;
    fx.out.u.fault_acknowledge_result.source = 1U;
    fx.out.u.fault_acknowledge_result.result = 0U; /* DONE */
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->submission == 2U, "DONE accepted");
    end();
}

static void fault_recovery(void)
{
    const furnace_hmi_command_outcome_t *c = &obs()->command;

    begin_commands("fault recovery");
    (void)submit(FURNACE_HMI_COMMAND_FAULT_RECOVERY, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_FAULT_RECOVERY_REQUEST &&
               fx.last_command.u.fault_recovery_request.fault_id == 3U,
           "FAULT_RECOVERY_REQUEST names the entry");
    start_out(FURNACE_WIRE_MSG_FAULT_RECOVERY_RESULT);
    fx.out.u.fault_recovery_result.request_id = last_request_id();
    fx.out.u.fault_recovery_result.fault_id = 3U;
    fx.out.u.fault_recovery_result.source = 1U;
    fx.out.u.fault_recovery_result.found = true;
    fx.out.u.fault_recovery_result.reply = RECOVERY_CONDITION_ACTIVE;
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->fault_found &&
               c->reason == RECOVERY_CONDITION_ACTIVE,
           "a refused recovery keeps its reply");

    (void)submit(FURNACE_HMI_COMMAND_FAULT_RECOVERY, 2U);
    start_out(FURNACE_WIRE_MSG_FAULT_RECOVERY_RESULT);
    fx.out.u.fault_recovery_result.request_id = last_request_id();
    fx.out.u.fault_recovery_result.fault_id = 3U;
    fx.out.u.fault_recovery_result.source = 1U;
    fx.out.u.fault_recovery_result.found = true;
    fx.out.u.fault_recovery_result.reply = RECOVERY_RECOVERED;
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->reason == RECOVERY_RECOVERED,
           "RECOVERED accepted");

    /* Not found: the reply means nothing, so the outcome carries none (M21-5c review). */
    (void)submit(FURNACE_HMI_COMMAND_FAULT_RECOVERY, 3U);
    start_out(FURNACE_WIRE_MSG_FAULT_RECOVERY_RESULT);
    fx.out.u.fault_recovery_result.request_id = last_request_id();
    fx.out.u.fault_recovery_result.fault_id = 3U;
    fx.out.u.fault_recovery_result.source = 1U;
    fx.out.u.fault_recovery_result.found = false;
    fx.out.u.fault_recovery_result.reply = RECOVERY_CONDITION_ACTIVE;
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && !c->fault_found && c->reason == 0U,
           "not found: no reply");
    end();
}

static void start_prepare(void)
{
    begin_commands("start prepare");
    (void)submit(FURNACE_HMI_COMMAND_START_PREPARE, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_START_PREPARE, "START_PREPARE sent");
    start_out(FURNACE_WIRE_MSG_START_PREPARE_RESULT);
    fx.out.u.start_prepare_result.request_id = last_request_id();
    fx.out.u.start_prepare_result.store_readiness = 3U;
    send_out();
    advance(10U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_ACCEPTED &&
               obs()->command.store_readiness == 3U,
           "accepted with the readiness");
    end();
}

/* Review F1: a reconnect the controller saw ends an ordinary command, even before HMI silence. */
static void hello_ack_ends_an_ordinary_command(void)
{
    size_t mark;

    begin_commands("hello ack ends an ordinary command");
    (void)submit(FURNACE_HMI_COMMAND_MANUAL_START, 1U);
    send_hello_ack(HELLO_OK, SESSION_A); /* same session: the controller had dropped the client */
    advance(10U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->command.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_LINK_LOST,
           "unresolved at once");
    mark = fx.sent_count;
    status_sequence = 40U;
    synchronize(SESSION_A, status_sequence);
    keep_current(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS * 3U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_MANUAL_START) == 0U, "the Start is never sent again");
    end();
}

/*
 * Review F3: a Stop the service refused as not connected is kept and sent again
 * after HELLO; review F1: the HELLO ends a pending ordinary command.
 */
static void stop_kept_through_not_connected(void)
{
    uint32_t id;
    size_t mark;

    begin_commands("stop kept through not connected");
    (void)submit(FURNACE_HMI_COMMAND_RESUME, 2U);
    (void)submit(FURNACE_HMI_COMMAND_STOP, 1U);
    id = last_request_id();
    mark = fx.sent_count;
    send_rejected_command(id, FURNACE_WIRE_MSG_RUN_STOP, REJECT_NOT_CONNECTED);
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_PENDING, "the Stop stays pending");
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->command.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_LINK_LOST,
           "the Resume ends with the reconnect");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) >= 1U, "HELLO sent");
    send_hello_ack(HELLO_OK, SESSION_A);
    advance(FURNACE_HMI_CLIENT_COMMAND_RETRY_MS + 100U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RUN_STOP) >= 1U,
           "sent again while synchronizing (review F4)");
    EXPECT(last_request_id() == id, "under the same request_id");
    send_run_result(true, id, RUN_COMMAND_STOP, 0U, 77U);
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_ACCEPTED, "its result");
    end();
}

/* Review F4: a Stop that cannot be sent again is unresolved after its patience. */
static void stop_patience_while_silent(void)
{
    begin_commands("stop patience while silent");
    (void)submit(FURNACE_HMI_COMMAND_STOP, 1U);
    advance(3100U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent");
    advance(FURNACE_HMI_CLIENT_STOP_PATIENCE_MS - 2000U);
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_PENDING, "pending within its patience");
    advance(2100U);
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->stop.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_LINK_LOST,
           "unresolved after it");
    end();
}

/* Review F5: each slot has its own refusal. */
static void refusals_per_slot(void)
{
    begin("refusals per slot");
    fx.commands_allowed = true;
    (void)submit(FURNACE_HMI_COMMAND_STOP, 1U);
    (void)submit(FURNACE_HMI_COMMAND_PAUSE, 2U);
    EXPECT(obs()->stop_refusal.submission == 1U &&
               obs()->stop_refusal.reason == FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT,
           "the Stop's refusal is kept");
    EXPECT(obs()->command_refusal.submission == 2U, "the ordinary refusal apart");
    end();
}

/* Review F2: a dropped command is reported, and the slot keeps its outcome. */
static void refused_by_the_submitter(void)
{
    const furnace_hmi_command_t start = {.kind = FURNACE_HMI_COMMAND_MANUAL_START};
    size_t mark;

    begin_commands("refused by the submitter");
    mark = fx.sent_count;
    furnace_hmi_controller_client_refuse(&fx.client, &start, 4U,
                                         FURNACE_HMI_COMMAND_LOCAL_SUPERSEDED_BY_STOP);
    advance(10U);
    EXPECT(obs()->command_refusal.submission == 4U &&
               obs()->command_refusal.reason == FURNACE_HMI_COMMAND_LOCAL_SUPERSEDED_BY_STOP,
           "reported as superseded");
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_IDLE, "the slot is unchanged");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_MANUAL_START) == 0U, "nothing sent");
    end();
}

/* Review F6: a new client session is its own cause. */
static void client_session_change_cause(void)
{
    begin_commands("client session change cause");
    (void)submit(FURNACE_HMI_COMMAND_STOP, 1U);
    send_hello_ack(2U /* INVALID_CLIENT_SESSION */, SESSION_A);
    advance(10U);
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->stop.unresolved_cause ==
                   FURNACE_HMI_COMMAND_UNRESOLVED_CLIENT_SESSION_CHANGED,
           "client session changed, not a controller restart");
    end();
}

/* Review F7: a result for another kind of command does not complete this one. */
static void result_of_another_kind_ignored(void)
{
    begin_commands("result of another kind ignored");
    (void)submit(FURNACE_HMI_COMMAND_PAUSE, 1U);
    send_run_result(true, last_request_id(), RUN_COMMAND_STOP, 0U, 77U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_PENDING, "a STOP result is not a Pause's");
    start_out(FURNACE_WIRE_MSG_FAULT_ACKNOWLEDGE_RESULT);
    fx.out.u.fault_acknowledge_result.request_id = last_request_id();
    send_out();
    advance(10U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_PENDING, "nor an acknowledgement's");
    send_run_result(true, last_request_id(), RUN_COMMAND_PAUSE, 0U, 77U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_ACCEPTED, "its own result");
    end();
}

/* ---- the library mirror and the program Start (M21-7a) ---------------------------------- */

#define LIST_STORAGE_UNAVAILABLE 1U
#define DATA_OK 0U
#define DATA_NOT_FOUND 2U
#define DATA_DAMAGED 3U
#define SAVE_SAVED 0U
#define SAVE_INVALID 1U
#define SAVE_ACKNOWLEDGMENT_REQUIRED 9U
#define LIBRARY_UNRESOLVED 10U
#define DELETE_DELETED 0U
#define DELETE_REVISION_CONFLICT 3U
#define START_DUPLICATE_REQUEST 5U
#define START_MEASUREMENT_STALE 24U
#define START_MEASUREMENT_INVALID 23U
#define REJECT_STORE_NOT_READY 10U
#define START_STATE_PENDING 2U
#define START_STATE_INVALIDATED 6U
#define LONG_NAME "abcdefghijklmnopqrstuvwxyz012345" /* 32 code points */

static const furnace_hmi_controller_library_t *library(void)
{
    return furnace_hmi_controller_client_library(&fx.client);
}

/* The scripted library's program names: one is UTF-8, one too long to be shown. */
static const char *entry_name(uint8_t index)
{
    static const char *const names[] = {"Cure 120", "H\xC3\xA4rtung 160", LONG_NAME, "Post-cure"};

    return names[index % 4U];
}

static void begin_library(const char *name, uint32_t revision)
{
    begin(name);
    fx.status_library_revision = revision;
    status_sequence = 10U;
    synchronize(SESSION_A, status_sequence);
}

static void send_program_list(uint32_t request_id, uint32_t revision, uint8_t total, uint8_t first,
                              uint8_t count)
{
    struct furnace_wire_program_list *l = &fx.out.u.program_list;

    start_out(FURNACE_WIRE_MSG_PROGRAM_LIST);
    l->request_id = request_id;
    l->library_revision = revision;
    l->total = total;
    l->first_index = first;
    l->entries_count = count;
    for (uint8_t i = 0U; i < count; i++) {
        struct furnace_wire_library_entry *e = &l->entries[i];
        const uint8_t index = (uint8_t)(first + i);
        const char *n = entry_name(index);

        e->program_id = 11U + index;
        e->damaged = (fx.damaged_entry == index + 1U);
        e->program_revision = e->damaged ? 0U : 1U;
        (void)memcpy(e->name, n, strlen(n) + 1U);
        e->stage_count = e->damaged ? 0U : 2U;
        e->max_target = 1200 + 10 * index;
        e->curing_estimate_s = 4000U + index;
        e->planning_reference = 230;
    }
    send_out();
    advance(10U);
}

static void send_program_data(uint32_t request_id, uint8_t result, uint32_t program_id,
                              uint32_t revision)
{
    struct furnace_wire_program_data *d = &fx.out.u.program_data;
    const uint8_t index = (uint8_t)(program_id - 11U);
    const char *n = entry_name(index);

    start_out(FURNACE_WIRE_MSG_PROGRAM_DATA);
    d->request_id = request_id;
    d->result = result;
    d->program_id = program_id;
    d->program_revision = revision;
    if (result == DATA_OK) {
        (void)memcpy(d->name, n, strlen(n) + 1U);
        d->curing_estimate_s = 4000U + index;
        d->planning_reference = 230;
        d->stages_count = 2U;
        d->stages[0].kind = FURNACE_HMI_CONTROLLER_STAGE_HEATING;
        d->stages[0].target = 1200 + 10 * index;
        d->stages[0].rate = 20;
        d->stages[1].kind = FURNACE_HMI_CONTROLLER_STAGE_HOLD;
        d->stages[1].duration_minutes = 60U;
    }
    send_out();
    advance(10U);
}

/* Answer each library read the client sends, at this revision and size, until it asks no more. */
static void serve_library(uint32_t revision, uint8_t total)
{
    for (int guard = 0; guard < 64 && fx.reads_served < fx.reads_sent; guard++) {
        fx.reads_served = fx.reads_sent;
        if (fx.last_read_type == FURNACE_WIRE_MSG_PROGRAM_LIST_REQUEST) {
            const uint8_t first = fx.last_list.first_index;
            const uint8_t left = (first < total) ? (uint8_t)(total - first) : 0U;

            send_program_list(fx.last_list.envelope.request_id, revision, total, first,
                              (left < fx.last_list.max_count) ? left : fx.last_list.max_count);
        } else {
            send_program_data(fx.last_read.envelope.request_id, DATA_OK, fx.last_read.program_id,
                              1U);
        }
    }
}

static void names_are_checked(void)
{
    scenario = "names are checked";
    EXPECT(furnace_hmi_controller_name_valid("Cure", 4U, 31U), "ASCII");
    EXPECT(furnace_hmi_controller_name_valid("", 0U, 31U), "empty is well-formed");
    EXPECT(furnace_hmi_controller_name_valid("H\xC3\xA4rtung", 8U, 31U), "two-byte form");
    EXPECT(furnace_hmi_controller_name_valid("\xE2\x82\xAC\xF0\x9F\x94\xA5", 7U, 2U),
           "three and four bytes, two code points");
    EXPECT(furnace_hmi_controller_name_valid(LONG_NAME, 31U, 31U), "31 code points");
    EXPECT(!furnace_hmi_controller_name_valid(LONG_NAME, 32U, 31U), "32 code points");
    EXPECT(!furnace_hmi_controller_name_valid("\xC3", 1U, 31U), "truncated");
    EXPECT(!furnace_hmi_controller_name_valid("\xC0\xAF", 2U, 31U), "overlong");
    EXPECT(!furnace_hmi_controller_name_valid("\xE0\x80\xAF", 3U, 31U), "overlong, three bytes");
    EXPECT(!furnace_hmi_controller_name_valid("\xED\xA0\x80", 3U, 31U), "surrogate");
    EXPECT(!furnace_hmi_controller_name_valid("\xF4\x90\x80\x80", 4U, 31U), "above U+10FFFF");
    EXPECT(!furnace_hmi_controller_name_valid("\xFF", 1U, 31U), "never a lead byte");
    EXPECT(!furnace_hmi_controller_name_valid("a\x80", 2U, 31U), "a lone continuation");
    EXPECT(!furnace_hmi_controller_name_valid("a\0b", 3U, 31U), "NUL inside");
}

static void library_listed_and_read(void)
{
    const furnace_hmi_controller_program_t *p;
    uint32_t generation;

    begin_library("library listed and read", 5U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_UNKNOWN, "nothing before a complete listing");
    EXPECT(fx.lists_sent == 1U && fx.last_list.first_index == 0U && fx.last_list.max_count == 6U,
           "the first page asked for once current");
    EXPECT(fx.last_list.envelope.session_id[0] == SESSION_A &&
               fx.last_list.envelope.client_session_id == FIRST_CLIENT_ID,
           "the envelope names both sessions");
    generation = furnace_hmi_controller_client_library_generation(&fx.client);
    send_program_list(fx.last_list.envelope.request_id, 5U, 3U, 0U, 3U);
    fx.reads_served = fx.reads_sent;
    EXPECT(fx.last_read_type == FURNACE_WIRE_MSG_PROGRAM_READ_REQUEST &&
               fx.last_read.program_id == 11U,
           "then the first program read");
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_UNKNOWN, "not shown before every read");
    send_program_data(fx.last_read.envelope.request_id, DATA_OK, 11U, 1U);
    serve_library(5U, 3U);
    EXPECT(fx.reads_sent == 4U, "one page and three reads");
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT && library()->library_revision == 5U &&
               library()->count == 3U && !library()->updating,
           "current at the revision");
    EXPECT(furnace_hmi_controller_client_library_generation(&fx.client) != generation,
           "its generation changed");
    p = &library()->programs[0];
    EXPECT(p->program_id == 11U && p->program_revision == 1U && strcmp(p->name, "Cure 120") == 0 &&
               p->name_valid && !p->damaged,
           "the first program's identity and name");
    EXPECT(p->max_target_decicelsius == 1200 && p->curing_estimate_s == 4000U &&
               p->planning_reference_decicelsius == 230,
           "its card values");
    EXPECT(p->stage_count == 2U && p->stages[0].kind == FURNACE_HMI_CONTROLLER_STAGE_HEATING &&
               p->stages[0].target_decicelsius == 1200 && p->stages[0].rate_decicelsius_per_min == 20 &&
               p->stages[1].kind == FURNACE_HMI_CONTROLLER_STAGE_HOLD &&
               p->stages[1].duration_minutes == 60U,
           "its stages as the controller holds them");
    EXPECT(strcmp(library()->programs[1].name, "H\xC3\xA4rtung 160") == 0 &&
               library()->programs[1].name_valid,
           "a UTF-8 name as received");
    EXPECT(!library()->programs[2].name_valid, "a name of 32 code points is flagged");
    keep_current(4000U);
    EXPECT(fx.reads_sent == 4U, "nothing read again while the revision holds");
    end();
}

static void library_paged(void)
{
    begin_library("library paged", 5U);
    serve_library(5U, 8U);
    EXPECT(fx.lists_sent == 2U && fx.reads_sent == 10U, "two pages and eight reads");
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT && library()->count == 8U &&
               library()->programs[7].program_id == 18U,
           "every program, in listing order");
    end();
}

static void library_changed_between_pages(void)
{
    begin_library("library changed between pages", 5U);
    send_program_list(fx.last_list.envelope.request_id, 5U, 8U, 0U, 6U);
    EXPECT(fx.last_read_type == FURNACE_WIRE_MSG_PROGRAM_LIST_REQUEST &&
               fx.last_list.first_index == 6U,
           "the second page asked for");
    send_program_list(fx.last_list.envelope.request_id, 6U, 8U, 6U, 2U);
    EXPECT(fx.last_list.first_index == 0U && fx.lists_sent == 3U, "listed again from index 0");
    EXPECT(library()->restarts == 1U && library()->state == FURNACE_HMI_LIBRARY_UNKNOWN,
           "a restart, nothing shown");
    fx.reads_served = fx.reads_sent - 1U;
    serve_library(6U, 8U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT && library()->library_revision == 6U &&
               library()->count == 8U,
           "current at the newer revision");
    end();
}

static void read_of_another_revision_restarts(void)
{
    begin_library("read of another revision restarts", 5U);
    send_program_list(fx.last_list.envelope.request_id, 5U, 2U, 0U, 2U);
    send_program_data(fx.last_read.envelope.request_id, DATA_OK, 11U, 2U);
    EXPECT(fx.last_read_type == FURNACE_WIRE_MSG_PROGRAM_LIST_REQUEST &&
               fx.last_list.first_index == 0U && library()->restarts == 1U,
           "another revision: listed again");
    send_program_list(fx.last_list.envelope.request_id, 5U, 2U, 0U, 2U);
    send_program_data(fx.last_read.envelope.request_id, DATA_OK, 11U, 1U);
    send_program_data(fx.last_read.envelope.request_id, DATA_NOT_FOUND, 12U, 0U);
    EXPECT(fx.last_read_type == FURNACE_WIRE_MSG_PROGRAM_LIST_REQUEST && library()->restarts == 2U,
           "NOT_FOUND: listed again");
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_UNKNOWN, "nothing shown meanwhile");
    fx.reads_served = fx.reads_sent - 1U;
    serve_library(5U, 2U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT && library()->count == 2U, "then current");
    end();
}

static void damaged_programs_listed(void)
{
    begin_library("damaged programs listed", 5U);
    fx.damaged_entry = 2U;
    serve_library(5U, 3U);
    EXPECT(fx.reads_sent == 3U, "a damaged entry is not read");
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT && library()->count == 3U &&
               library()->programs[1].damaged && library()->programs[1].stage_count == 0U &&
               library()->programs[1].program_revision == 0U && library()->programs[1].program_id == 12U,
           "listed as damaged, without stages");
    fx.damaged_entry = 0U;
    fx.status_library_revision = 6U;
    keep_current(200U);
    send_program_list(fx.last_list.envelope.request_id, 6U, 1U, 0U, 1U);
    send_program_data(fx.last_read.envelope.request_id, DATA_DAMAGED, 11U, 1U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT && library()->library_revision == 6U &&
               library()->count == 1U && library()->programs[0].damaged &&
               library()->programs[0].stage_count == 0U,
           "a read answered DAMAGED: damaged");
    end();
}

static void library_unavailable(void)
{
    begin_library("library unavailable", 5U);
    start_out(FURNACE_WIRE_MSG_PROGRAM_LIST);
    fx.out.u.program_list.request_id = fx.last_list.envelope.request_id;
    fx.out.u.program_list.result = LIST_STORAGE_UNAVAILABLE;
    fx.out.u.program_list.library_revision = 5U;
    send_out();
    advance(10U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_UNAVAILABLE && library()->library_revision == 5U,
           "unavailable at the revision");
    keep_current(5000U);
    EXPECT(fx.lists_sent == 1U, "not asked again while the revision holds");
    fx.status_library_revision = 6U;
    keep_current(200U);
    EXPECT(fx.lists_sent == 2U, "asked again when the revision changes");
    end();
}

/* Review M1: a library without programs is a complete listing, also after the last delete. */
static void empty_library_is_current(void)
{
    size_t lists;

    begin_library("empty library is current", 5U);
    send_program_list(fx.last_list.envelope.request_id, 5U, 0U, 0U, 0U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT && library()->count == 0U &&
               library()->library_revision == 5U,
           "current and empty");
    lists = fx.lists_sent;
    keep_current(4000U);
    EXPECT(fx.lists_sent == lists, "not asked again");
    fx.status_library_revision = 6U;
    keep_current(200U);
    send_program_list(fx.last_list.envelope.request_id, 6U, 1U, 0U, 0U);
    EXPECT(library()->updating && fx.lists_sent == lists + 1U,
           "an empty page of a library with programs is not complete");
    end();
}

static void library_too_large(void)
{
    begin_library("library too large", 5U);
    send_program_list(fx.last_list.envelope.request_id, 5U, 13U, 0U, 6U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_TOO_LARGE && library()->count == 0U,
           "too large, nothing shown");
    keep_current(4000U);
    EXPECT(fx.reads_sent == 1U, "nothing more read");
    end();
}

static void library_updating_keeps_the_previous(void)
{
    begin_library("library updating keeps the previous", 5U);
    serve_library(5U, 2U);
    fx.status_library_revision = 6U;
    keep_current(200U);
    EXPECT(obs()->library_revision == 6U, "STATUS's revision observed");
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT && library()->library_revision == 5U &&
               library()->count == 2U && library()->updating,
           "the previous listing stays, updating");
    EXPECT(fx.last_list.first_index == 0U && fx.lists_sent == 2U, "listed again");
    fx.reads_served = fx.reads_sent - 1U;
    serve_library(6U, 3U);
    EXPECT(library()->library_revision == 6U && library()->count == 3U && !library()->updating,
           "replaced when complete");
    end();
}

static void lost_library_answer_asked_again(void)
{
    uint32_t first;

    begin_library("lost library answer asked again", 5U);
    first = fx.last_list.envelope.request_id;
    keep_current(FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS - 200U);
    EXPECT(fx.lists_sent == 1U, "not before the timeout");
    keep_current(400U);
    EXPECT(fx.lists_sent == 2U && fx.last_list.envelope.request_id != first &&
               fx.last_list.first_index == 0U,
           "asked again under a new request ID");
    EXPECT(library()->retries == 1U, "counted");
    send_program_list(first, 5U, 1U, 0U, 1U);
    EXPECT(fx.last_read_type == FURNACE_WIRE_MSG_PROGRAM_LIST_REQUEST, "the late answer is ignored");
    fx.reads_served = fx.reads_sent - 1U;
    serve_library(5U, 1U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT, "then current");
    end();
}

static void library_follows_the_link(void)
{
    size_t reads;

    begin("library follows the link");
    fx.status_library_revision = 5U;
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    advance(10U);
    EXPECT(fx.reads_sent == 0U, "nothing before the link is current");
    status_sequence = 10U;
    synchronize(SESSION_A, status_sequence);
    serve_library(5U, 2U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_CURRENT, "current");
    fx.status_library_revision = 6U;
    keep_current(200U);
    reads = fx.reads_sent;
    advance(FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS + 500U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT && fx.reads_sent == reads,
           "nothing asked while the link is silent");
    synchronize(SESSION_B, 1U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_UNKNOWN && library()->count == 0U,
           "another controller session discards it");
    EXPECT(fx.last_list.first_index == 0U && fx.reads_sent == reads + 1U,
           "and its own is listed from index 0");
    end();
}

/* Submit a command built by the scenario, as submit() does for the plain ones. */
static furnace_hmi_command_local_t submit_command(const furnace_hmi_command_t *command,
                                                  uint32_t submission)
{
    const furnace_hmi_command_local_t refusal =
        furnace_hmi_controller_client_submit(&fx.client, command, submission);

    advance(10U);
    return refusal;
}

static furnace_hmi_command_t save_command(void)
{
    furnace_hmi_command_t c = {.kind = FURNACE_HMI_COMMAND_PROGRAM_SAVE};

    (void)memcpy(c.name, "Cure 140", sizeof("Cure 140"));
    c.stage_count = 2U;
    c.stages[0].kind = FURNACE_HMI_CONTROLLER_STAGE_HEATING;
    c.stages[0].target_decicelsius = 1400;
    c.stages[0].rate_decicelsius_per_min = 15;
    c.stages[1].kind = FURNACE_HMI_CONTROLLER_STAGE_HOLD;
    c.stages[1].duration_minutes = 90U;
    return c;
}

static void send_save_result(uint32_t request_id, uint8_t result)
{
    struct furnace_wire_program_save_result *r = &fx.out.u.program_save_result;

    start_out(FURNACE_WIRE_MSG_PROGRAM_SAVE_RESULT);
    r->request_id = request_id;
    r->result = result;
    r->program_id = (result == SAVE_SAVED) ? 14U : 0U;
    r->program_revision = (result == SAVE_SAVED) ? 1U : 0U;
    if (result == SAVE_INVALID) {
        r->error_reason = 3U;
        r->error_field = 2U;
        r->error_stage = 1U;
    }
    r->curing_estimate_s = 7200U;
    r->planning_reference = 230;
    send_out();
    advance(10U);
}

static void program_save_accepted(void)
{
    const struct furnace_wire_program_save *m = &fx.last_command.u.program_save;
    const furnace_hmi_command_t command = save_command();
    const furnace_hmi_command_outcome_t *c = &obs()->command;

    begin_commands("program save accepted");
    EXPECT(submit_command(&command, 3U) == FURNACE_HMI_COMMAND_LOCAL_NONE, "sent");
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_PROGRAM_SAVE, "PROGRAM_SAVE on the wire");
    EXPECT(m->program_id == 0U && m->base_revision == 0U && m->acknowledged_duration_s == 0U &&
               strcmp(m->name, "Cure 140") == 0 && m->stages_count == 2U,
           "a new program, its name");
    EXPECT(m->stages[0].kind == 1U && m->stages[0].target == 1400 && m->stages[0].rate == 15 &&
               m->stages[1].kind == 2U && m->stages[1].duration_minutes == 90U,
           "its stages");
    EXPECT(c->state == FURNACE_HMI_COMMAND_PENDING && c->kind == FURNACE_HMI_COMMAND_PROGRAM_SAVE,
           "pending");
    send_save_result(last_request_id(), SAVE_SAVED);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->program_id == 14U &&
               c->program_revision == 1U && c->curing_estimate_s == 7200U &&
               c->planning_reference_decicelsius == 230,
           "accepted with the new identity and estimate");
    end();
}

static void program_save_rejected(void)
{
    const furnace_hmi_command_t command = save_command();
    const furnace_hmi_command_outcome_t *c = &obs()->command;

    begin_commands("program save rejected");
    (void)submit_command(&command, 1U);
    send_save_result(last_request_id(), SAVE_INVALID);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == SAVE_INVALID &&
               c->error_reason == 3U && c->error_field == 2U && c->error_stage == 1U,
           "INVALID with the first violation");
    (void)submit_command(&command, 2U);
    send_save_result(last_request_id(), SAVE_ACKNOWLEDGMENT_REQUIRED);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == SAVE_ACKNOWLEDGMENT_REQUIRED &&
               c->curing_estimate_s == 7200U,
           "the estimate to acknowledge");
    (void)submit_command(&command, 3U);
    send_save_result(last_request_id(), LIBRARY_UNRESOLVED);
    EXPECT(c->state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               c->unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_BY_CONTROLLER,
           "UNRESOLVED: it may still take effect");
    end();
}

static void program_save_refused_unless_encodable(void)
{
    furnace_hmi_command_t command = save_command();
    size_t mark;

    begin_commands("program save refused unless encodable");
    mark = fx.sent_count;
    command.name[0] = '\xC3'; /* truncated UTF-8 */
    command.name[1] = '\0';
    EXPECT(submit_command(&command, 1U) == FURNACE_HMI_COMMAND_LOCAL_INVALID, "a malformed name");
    command = save_command();
    command.stage_count = FURNACE_HMI_CONTROLLER_MAX_STAGES + 1U;
    EXPECT(submit_command(&command, 2U) == FURNACE_HMI_COMMAND_LOCAL_INVALID, "too many stages");
    command = save_command();
    command.stages[1].target_decicelsius = 100;
    EXPECT(submit_command(&command, 3U) == FURNACE_HMI_COMMAND_LOCAL_INVALID, "a Hold with a target");
    command = save_command();
    command.stages[0].kind = 3U;
    EXPECT(submit_command(&command, 4U) == FURNACE_HMI_COMMAND_LOCAL_INVALID, "an unknown kind");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_PROGRAM_SAVE) == 0U, "nothing sent");
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_IDLE, "the slot is unchanged");
    end();
}

static void library_change_waits_before_a_retry(void)
{
    const furnace_hmi_command_t command = save_command();
    size_t mark;
    uint32_t id;

    begin_commands("library change waits before a retry");
    mark = fx.sent_count;
    (void)submit_command(&command, 1U);
    id = last_request_id();
    keep_current(FURNACE_HMI_CLIENT_LIBRARY_RETRY_MS - 200U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_PROGRAM_SAVE) == 1U,
           "not sent again while the controller may still write it");
    keep_current(400U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_PROGRAM_SAVE) == 2U && last_request_id() == id &&
               obs()->command.attempts == 2U,
           "then again under the same request ID");
    keep_current(FURNACE_HMI_CLIENT_LIBRARY_RETRY_MS + 200U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               obs()->command.unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_NO_ANSWER &&
               sent_since(mark, FURNACE_WIRE_MSG_PROGRAM_SAVE) == 2U,
           "unresolved after its attempts");
    end();
}

static void program_delete(void)
{
    const struct furnace_wire_program_delete *m = &fx.last_command.u.program_delete;
    const furnace_hmi_command_t command = {
        .kind = FURNACE_HMI_COMMAND_PROGRAM_DELETE, .program_id = 11U, .program_revision = 3U};
    const furnace_hmi_command_outcome_t *c = &obs()->command;

    begin_commands("program delete");
    (void)submit_command(&command, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_PROGRAM_DELETE && m->program_id == 11U &&
               m->program_revision == 3U,
           "the exact revision");
    start_out(FURNACE_WIRE_MSG_PROGRAM_DELETE_RESULT);
    fx.out.u.program_delete_result.request_id = last_request_id();
    fx.out.u.program_delete_result.result = DELETE_REVISION_CONFLICT;
    fx.out.u.program_delete_result.program_id = 11U;
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == DELETE_REVISION_CONFLICT &&
               c->program_id == 11U,
           "a conflict is rejected");
    (void)submit_command(&command, 2U);
    start_out(FURNACE_WIRE_MSG_PROGRAM_DELETE_RESULT);
    fx.out.u.program_delete_result.request_id = last_request_id();
    fx.out.u.program_delete_result.result = DELETE_DELETED;
    fx.out.u.program_delete_result.program_id = 11U;
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->program_id == 11U, "DELETED is accepted");
    end();
}

/* ---- the controller's program limits and the planning reference (M21-7d) ------------------ */

#define SETTINGS_STATE_STORED 2U
#define SETTING_PLANNING_REFERENCE 1U
#define SETTING_APPLIED 0U
#define SETTING_OUT_OF_RANGE 1U
#define REJECT_NOT_CONFIGURED 8U

static void send_settings(uint32_t request_id, int32_t reference)
{
    start_out(FURNACE_WIRE_MSG_SETTINGS);
    fx.out.u.settings.request_id = request_id;
    fx.out.u.settings.settings_state = SETTINGS_STATE_STORED;
    fx.out.u.settings.planning_reference = reference;
    send_out();
}

static void send_setting_result(uint8_t result, int32_t value)
{
    start_out(FURNACE_WIRE_MSG_SETTING_RESULT);
    fx.out.u.setting_result.request_id = last_request_id();
    fx.out.u.setting_result.setting = SETTING_PLANNING_REFERENCE;
    fx.out.u.setting_result.result = result;
    fx.out.u.setting_result.value = value;
    send_out();
    advance(10U);
}

static void program_limits_reported(void)
{
    const furnace_hmi_controller_observation_t *o = obs();

    begin("program limits reported");
    send_hello_ack(HELLO_OK, SESSION_A);
    fill_capabilities(0U, SESSION_A);
    fx.out.u.capabilities.max_stages = 12U;
    fx.out.u.capabilities.stage_kinds = 0x6U;
    fx.out.u.capabilities.target_min = 200;
    fx.out.u.capabilities.target_max = 1805;
    fx.out.u.capabilities.rate_min = 2;
    fx.out.u.capabilities.rate_max = 25;
    fx.out.u.capabilities.curing_max_minutes = 1440U;
    fx.out.u.capabilities.recommended_curing_minutes = 600U;
    fx.out.u.capabilities.planning_reference_min = 50;
    fx.out.u.capabilities.planning_reference_max = 400;
    fx.out.u.capabilities.name_max_code_points = 20U;
    fx.out.u.capabilities.name_max_bytes = 80U;
    fx.out.u.capabilities.library_capacity = 9U;
    send_out();
    advance(10U);
    EXPECT(o->capabilities_valid && o->max_stages == 12U && o->stage_kinds == 0x6U &&
               o->target_min_decicelsius == 200 && o->target_max_decicelsius == 1805 &&
               o->rate_min_decicelsius_per_min == 2 && o->rate_max_decicelsius_per_min == 25,
           "stage, target and rate limits as reported");
    EXPECT(o->curing_max_minutes == 1440U && o->recommended_curing_minutes == 600U &&
               o->planning_reference_min_decicelsius == 50 &&
               o->planning_reference_max_decicelsius == 400 && o->name_max_code_points == 20U &&
               o->name_max_bytes == 80U && o->library_capacity == 9U,
           "duration, reference, name and library limits as reported");
    /* Without a configuration the controller reports limits 0: kept as 0, never a default. */
    fill_capabilities(0U, SESSION_A);
    fx.out.u.capabilities.configured = false;
    fx.out.u.capabilities.max_stages = 0U;
    send_out();
    advance(10U);
    EXPECT(o->capabilities_valid && !o->configured && o->max_stages == 0U &&
               o->target_max_decicelsius == 0 && o->planning_reference_max_decicelsius == 0,
           "an unconfigured controller's limits are 0");
    end();
}

static void planning_reference_from_the_snapshot(void)
{
    const furnace_hmi_controller_observation_t *o = obs();

    begin("planning reference from the snapshot");
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    EXPECT(!o->settings_valid, "no reference before the controller gives one");
    send_status(10U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(0U, 10U, 1U, 0U, 1U);
    send_settings(0U, 235);
    send_snapshot_end(0U, 10U, 3U, 5U);
    advance(10U);
    EXPECT(o->settings_valid && o->settings_state == SETTINGS_STATE_STORED &&
               o->planning_reference_decicelsius == 235,
           "the snapshot's SETTINGS is the reference");
    /* Another controller session: its own settings, none until its snapshot gives them. */
    send_hello_ack(HELLO_OK, SESSION_B);
    send_capabilities(0U, SESSION_B);
    advance(10U);
    EXPECT(!o->settings_valid, "a new controller session discards the reference");
    end();
}

/* A snapshot without SETTINGS: the client asks for them, once, and takes the answer. */
static void settings_read_when_missing(void)
{
    const furnace_hmi_controller_observation_t *o = obs();

    begin("settings read when missing");
    send_hello_ack(HELLO_OK, SESSION_A);
    send_capabilities(0U, SESSION_A);
    send_status(10U, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(0U, 10U, 1U, 0U, 1U);
    send_snapshot_end(0U, 10U, 3U, 5U);
    advance(100U);
    EXPECT(!o->settings_valid && fx.settings_sent == 1U, "SETTINGS_REQUEST after a snapshot without them");
    send_settings(fx.last_settings_id, 240);
    advance(FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS + 100U);
    EXPECT(o->settings_valid && o->planning_reference_decicelsius == 240 && fx.settings_sent == 1U,
           "the answer is the reference, and it is not asked again");
    end();
}

/* A change without a result may have been applied: the client reads the value in effect again. */
static void unresolved_change_reads_settings(void)
{
    const furnace_hmi_controller_observation_t *o = obs();
    const furnace_hmi_command_t command = {.kind = FURNACE_HMI_COMMAND_SETTING_CHANGE,
                                           .setting = SETTING_PLANNING_REFERENCE,
                                           .setting_value = 250};

    begin_commands("unresolved change reads settings");
    EXPECT(fx.settings_sent == 0U, "no read while the snapshot gave them");
    (void)submit_command(&command, 1U);
    keep_current(30000U);
    /* Unanswered, the read is asked again after the sync timeout: at least one. */
    EXPECT(o->command.state == FURNACE_HMI_COMMAND_UNRESOLVED, "the change is unresolved");
    EXPECT(fx.settings_sent >= 1U, "an unresolved change is followed by SETTINGS_REQUEST");
    send_settings(fx.last_settings_id, 250);
    advance(10U);
    EXPECT(o->planning_reference_decicelsius == 250, "the value in effect is read");
    end();
}

static void planning_reference_changed(void)
{
    const furnace_hmi_controller_observation_t *o = obs();
    const furnace_hmi_command_outcome_t *c = &o->command;
    const struct furnace_wire_setting_change *m = &fx.last_command.u.setting_change;
    furnace_hmi_command_t command = {.kind = FURNACE_HMI_COMMAND_SETTING_CHANGE,
                                     .setting = SETTING_PLANNING_REFERENCE,
                                     .setting_value = 250};

    begin_commands("planning reference changed");
    (void)submit_command(&command, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_SETTING_CHANGE &&
               m->setting == SETTING_PLANNING_REFERENCE && m->value == 250,
           "SETTING_CHANGE names the setting and the value");
    send_setting_result(SETTING_APPLIED, 250);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->setting_value == 250 &&
               o->settings_valid && o->planning_reference_decicelsius == 250,
           "APPLIED is accepted and the value in effect is the reference");
    command.setting_value = 500;
    (void)submit_command(&command, 2U);
    send_setting_result(SETTING_OUT_OF_RANGE, 250);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == SETTING_OUT_OF_RANGE &&
               o->planning_reference_decicelsius == 250,
           "OUT_OF_RANGE is rejected and the value in effect stays");
    (void)submit_command(&command, 3U);
    start_out(FURNACE_WIRE_MSG_COMMAND_REJECTED);
    fx.out.u.command_rejected.request_id = last_request_id();
    fx.out.u.command_rejected.msg_type = FURNACE_WIRE_MSG_SETTING_CHANGE;
    fx.out.u.command_rejected.reason = REJECT_NOT_CONFIGURED;
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REFUSED && c->reason == REJECT_NOT_CONFIGURED,
           "a service refusal of the change is refused");
    end();
}

#define CLOCK_TIME_MS 1795435200000LL /* 2026-11-23T12:00:00Z */

static void send_clock_result(uint8_t result, uint8_t state, int64_t wall_ms)
{
    start_out(FURNACE_WIRE_MSG_CLOCK_RESULT);
    fx.out.u.clock_result.request_id = last_request_id();
    fx.out.u.clock_result.result = result;
    fx.out.u.clock_result.wall_state = state;
    fx.out.u.clock_result.wall_ms = wall_ms;
    send_out();
    advance(10U);
}

static void send_status_clock(uint8_t state, int64_t wall_ms)
{
    fx.status_wall_state = state;
    fx.status_wall_ms = wall_ms;
    status_sequence++;
    send_status(status_sequence, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
}

/*
 * The controller's wall clock (M21-7e): read from STATUS (unknown after its start), set with
 * CLOCK_SET, the result's clock in effect whatever the result; a STATUS captured before the set
 * does not undo it; a newer one gives the clock; another controller session discards it.
 */
static void controller_clock(void)
{
    const furnace_hmi_controller_observation_t *o = obs();
    const furnace_hmi_command_outcome_t *c = &o->command;
    const struct furnace_wire_clock_set *m = &fx.last_command.u.clock_set;
    furnace_hmi_command_t command = {.kind = FURNACE_HMI_COMMAND_CLOCK_SET, .clock_wall_ms = CLOCK_TIME_MS};

    begin_commands("controller clock");
    EXPECT(o->clock_valid && o->wall_state == FURNACE_HMI_WALL_UNKNOWN && o->wall_ms == 0,
           "STATUS: the clock is unknown after the controller's start");
    (void)submit_command(&command, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_CLOCK_SET && m->wall_ms == CLOCK_TIME_MS,
           "CLOCK_SET names the time");
    send_clock_result(FURNACE_HMI_CLOCK_RESULT_APPLIED, FURNACE_HMI_WALL_VALID, CLOCK_TIME_MS);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->clock_state == FURNACE_HMI_WALL_VALID &&
               c->clock_wall_ms == CLOCK_TIME_MS,
           "APPLIED is accepted with the clock in effect");
    EXPECT(o->wall_state == FURNACE_HMI_WALL_VALID && o->wall_ms == CLOCK_TIME_MS,
           "the result's clock is the clock");
    send_status_clock(FURNACE_HMI_WALL_UNKNOWN, 0);
    EXPECT(o->wall_state == FURNACE_HMI_WALL_VALID && o->wall_ms == CLOCK_TIME_MS,
           "a STATUS captured before the set does not undo it");
    send_status_clock(FURNACE_HMI_WALL_VALID, CLOCK_TIME_MS + 400);
    EXPECT(o->wall_state == FURNACE_HMI_WALL_VALID && o->wall_ms == CLOCK_TIME_MS + 400,
           "a newer STATUS gives the clock");
    command.clock_wall_ms = 0;
    (void)submit_command(&command, 2U);
    send_clock_result(FURNACE_HMI_CLOCK_RESULT_OUT_OF_RANGE, FURNACE_HMI_WALL_VALID, CLOCK_TIME_MS + 500);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == FURNACE_HMI_CLOCK_RESULT_OUT_OF_RANGE &&
               o->wall_ms == CLOCK_TIME_MS + 500,
           "OUT_OF_RANGE is rejected; the clock in effect stays");
    send_hello_ack(HELLO_OK, SESSION_B);
    send_capabilities(0U, SESSION_B);
    advance(10U);
    EXPECT(!o->clock_valid, "another controller session discards the clock");
    fx.status_wall_state = FURNACE_HMI_WALL_UNKNOWN;
    fx.status_wall_ms = 0;
    end();
}

static void send_restart_result(uint32_t request_id, uint8_t result)
{
    start_out(FURNACE_WIRE_MSG_CONTROLLER_RESTART_RESULT);
    fx.out.u.controller_restart_result.request_id = request_id;
    fx.out.u.controller_restart_result.result = result;
    send_out();
    advance(10U);
}

/*
 * "Restart furnace" (WI-H09): CONTROLLER_RESTART. Its one result comes only once the controller
 * has written its records (up to about 6 s), so it waits as long as a library change before a
 * retry; RESTARTING is accepted, and a refusal names its reason.
 */
static void restart_furnace_command(void)
{
    const furnace_hmi_controller_observation_t *o = obs();
    const furnace_hmi_command_outcome_t *c = &o->command;
    const furnace_hmi_command_t command = {.kind = FURNACE_HMI_COMMAND_CONTROLLER_RESTART};
    size_t mark;
    uint32_t id;

    begin_commands("controller restart");
    mark = fx.sent_count;
    (void)submit_command(&command, 1U);
    id = last_request_id();
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_CONTROLLER_RESTART, "CONTROLLER_RESTART is sent");
    keep_current(FURNACE_HMI_CLIENT_LIBRARY_RETRY_MS - 200U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_CONTROLLER_RESTART) == 1U &&
               c->state == FURNACE_HMI_COMMAND_PENDING,
           "not sent again while the controller writes its records");
    send_restart_result(id, FURNACE_HMI_RESTART_RESULT_RESTARTING);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->reason == FURNACE_HMI_RESTART_RESULT_RESTARTING,
           "RESTARTING is accepted");
    (void)submit_command(&command, 2U);
    send_restart_result(last_request_id(), FURNACE_HMI_RESTART_RESULT_COOLING_ACTIVE);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == FURNACE_HMI_RESTART_RESULT_COOLING_ACTIVE,
           "a refusal names its reason");
    end();
}

static furnace_hmi_command_t start_command(void)
{
    const furnace_hmi_command_t c = {
        .kind = FURNACE_HMI_COMMAND_PROGRAM_START, .program_id = 11U, .program_revision = 2U};

    return c;
}

static void send_start_accepted(uint32_t request_id, uint32_t transaction, uint32_t run_id)
{
    start_out(FURNACE_WIRE_MSG_START_ACCEPTED);
    fx.out.u.start_accepted.request_id = request_id;
    fx.out.u.start_accepted.transaction_id = transaction;
    fx.out.u.start_accepted.run_id = run_id;
    fx.out.u.start_accepted.accepted_duration_s = 7200U;
    send_out();
    advance(10U);
}

static void send_start_proposal(uint32_t request_id, uint32_t transaction, uint32_t revision,
                                uint8_t stage)
{
    struct furnace_wire_start_proposal *p = &fx.out.u.start_proposal;

    start_out(FURNACE_WIRE_MSG_START_PROPOSAL);
    p->request_id = request_id;
    p->transaction_id = transaction;
    p->proposal_revision = revision;
    p->measured_temperature.value = 1234;
    p->measured_temperature.validity = FURNACE_HMI_CONTROLLER_MEASURED_VALID;
    p->measured_temperature.age_ms = 100U;
    p->proposed_stage = stage;
    p->skipped_stages_count = stage;
    for (uint8_t i = 0U; i < stage; i++) {
        p->skipped_stages[i].index = i;
        p->skipped_stages[i].kind = (i % 2U == 0U) ? 1U : 2U;
        p->skipped_stages[i].target = (i % 2U == 0U) ? 1200 : 0;
        p->skipped_stages[i].hold_minutes = (i % 2U == 0U) ? 0U : 60U;
    }
    p->remaining_curing_s = 5000U - revision;
    p->duration_ack_required = true;
    p->recommended_s = 3600U;
    p->maximum_s = 9000U;
    p->warnings_count = 1U;
    p->warnings[0] = 1U;
    send_out();
    advance(10U);
}

/* A program Start answered with a proposal of transaction 5, revision 1, stage 1. */
static void propose(const char *name)
{
    const furnace_hmi_command_t command = start_command();

    begin_commands(name);
    (void)submit_command(&command, 1U);
    send_start_proposal(last_request_id(), 5U, 1U, 1U);
}

static void program_start_accepted(void)
{
    const struct furnace_wire_start_request *m = &fx.last_command.u.start_request;
    const furnace_hmi_command_t command = start_command();
    const furnace_hmi_command_outcome_t *c = &obs()->command;

    begin_commands("program start accepted");
    EXPECT(submit_command(&command, 1U) == FURNACE_HMI_COMMAND_LOCAL_NONE, "sent");
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_START_REQUEST && m->program_id == 11U &&
               m->program_revision == 2U,
           "START_REQUEST names the revision the operator saw");
    EXPECT(c->state == FURNACE_HMI_COMMAND_PENDING, "pending");
    send_start_accepted(last_request_id(), 4U, 90U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->run_id == 90U && c->transaction_id == 4U,
           "accepted: the run started");
    EXPECT(obs()->start_proposal.state == FURNACE_HMI_PROPOSAL_NONE, "no proposal");
    end();
}

/* Verifies: REQ-FUN-018, REQ-FUN-019, REQ-FUN-021, TEST-011. */
static void start_requires_current_intent(void)
{
    const furnace_hmi_command_t confirm = {
        .kind = FURNACE_HMI_COMMAND_START_CONFIRM, .transaction_id = 5U, .program_id = 11U,
        .program_revision = 2U, .proposal_revision = 1U, .proposed_stage = 1U,
        .accepted_duration_s = 4999U};
    const furnace_hmi_command_t start = start_command();
    size_t mark;

    begin_commands("cooling is not a Start action");
    mark = fx.sent_count;
    for (int32_t temperature = 1400; temperature >= 200; temperature -= 100) {
        send_status(++status_sequence, temperature, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
        advance(200U);
    }
    EXPECT(obs()->temperature_decicelsius == 200 && fx.sent_count < SENT_CAPACITY &&
               sent_since(mark, FURNACE_WIRE_MSG_START_REQUEST) == 0U &&
               sent_since(mark, FURNACE_WIRE_MSG_START_CONFIRM) == 0U &&
               sent_since(mark, FURNACE_WIRE_MSG_MANUAL_START) == 0U, "cooling sends nothing");
    end();

    propose("Confirm queued before a change");
    mark = fx.sent_count;
    send_status(++status_sequence, 700, FURNACE_HMI_CONTROLLER_MEASURED_STALE, SESSION_A);
    advance(10U);
    EXPECT(submit_command(&confirm, 2U) == FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT, "stale reading");
    keep_current(200U);
    fx.status_start.transaction_id = 5U;
    fx.status_start.proposal_revision = 2U;
    fx.status_start.state = START_STATE_PENDING;
    keep_current(200U);
    EXPECT(submit_command(&confirm, 3U) == FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT, "newer STATUS");
    send_start_proposal(0U, 5U, 2U, 2U);
    EXPECT(submit_command(&confirm, 4U) == FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT, "old revision");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_START_CONFIRM) == 0U, "no late tap sent");
    end();

    propose("Confirm loses its measurement before a retry");
    EXPECT(submit_command(&confirm, 2U) == FURNACE_HMI_COMMAND_LOCAL_NONE, "initial Confirm");
    mark = fx.sent_count;
    send_status(++status_sequence, 700, FURNACE_HMI_CONTROLLER_MEASURED_STALE, SESSION_A);
    /* Both frames can arrive before the next delivery tick. */
    send_status(++status_sequence, 700, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    advance(10U);
    keep_current(3200U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_START_CONFIRM) == 0U &&
               obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED, "no retry after recovery");
    end();

    for (unsigned int i = 0U; i < 2U; ++i) {
        for (unsigned int restart = 0U; restart < 3U; ++restart) {
            if (i == 0U) {
                begin_commands("Start outstanding at interruption");
                EXPECT(submit_command(&start, 1U) == FURNACE_HMI_COMMAND_LOCAL_NONE, "initial Start");
            } else {
                propose("Confirm outstanding at interruption");
                EXPECT(submit_command(&confirm, 2U) == FURNACE_HMI_COMMAND_LOCAL_NONE, "initial Confirm");
            }
            mark = fx.sent_count;
            if (restart == 0U) {
                /* Same-ID delivery attempts before silence is detected are still in-session. */
                advance(3200U);
                mark = fx.sent_count;
                EXPECT(submit_command(&start, 3U) == FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT, "offline");
            } else if (restart == 1U) {
                const furnace_hmi_controller_client_config_t config = fx.client.config;
                furnace_hmi_controller_client_init(&fx.client, &config, fx.now);
                advance(0U);
            }
            if (restart == 2U) {
                synchronize(SESSION_B, 1U);
                for (uint32_t seq = 2U; seq < 19U; ++seq) {
                    send_status(seq, 700, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_B);
                    advance(200U);
                }
            } else {
                if (restart == 0U) {
                    send_hello_ack(HELLO_OK, SESSION_A);
                    advance(10U);
                    send_status(++status_sequence, 700, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
                    send_fault_list(obs()->snapshot_request_id, status_sequence, 0U, 0U, 0U);
                    send_snapshot_end(obs()->snapshot_request_id, status_sequence, 3U, 5U);
                    advance(10U);
                } else {
                    synchronize(SESSION_A, ++status_sequence);
                }
                keep_current(3400U);
            }
            if (restart != 1U) {
                /* A tap handed to the link thread before the interruption arrives late. */
                EXPECT(submit_command(i == 0U ? &start : &confirm, 4U) ==
                           FURNACE_HMI_COMMAND_LOCAL_NOT_CURRENT, "old handoff refused");
            }
            EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED && fx.sent_count < SENT_CAPACITY &&
                       sent_since(mark, FURNACE_WIRE_MSG_START_REQUEST) == 0U &&
                       sent_since(mark, FURNACE_WIRE_MSG_START_CONFIRM) == 0U,
                   "reconnection or restart never replays Start or Confirm");
            furnace_hmi_command_t fresh = start;
            fresh.start_generation = obs()->start_generation;
            EXPECT(submit_command(&fresh, 5U) == FURNACE_HMI_COMMAND_LOCAL_NONE &&
                       sent_since(mark, FURNACE_WIRE_MSG_START_REQUEST) == 1U,
                   "a fresh explicit Start can be sent");
            end();
        }
    }
}

static void program_start_proposed_and_confirmed(void)
{
    const struct furnace_wire_start_confirm *m = &fx.last_command.u.start_confirm;
    const furnace_hmi_controller_start_proposal_t *p = &obs()->start_proposal;
    const furnace_hmi_command_outcome_t *c = &obs()->command;
    furnace_hmi_command_t confirm = {.kind = FURNACE_HMI_COMMAND_START_CONFIRM};

    propose("program start proposed and confirmed");
    EXPECT(c->state == FURNACE_HMI_COMMAND_PROPOSED && c->transaction_id == 5U,
           "a proposal, never accepted");
    EXPECT(p->state == FURNACE_HMI_PROPOSAL_OPEN && p->transaction_id == 5U &&
               p->proposal_revision == 1U && p->program_id == 11U && p->program_revision == 2U,
           "open, for the program the Start named");
    EXPECT(p->proposed_stage == 1U && p->skipped_count == 1U && p->skipped[0].index == 0U &&
               p->skipped[0].kind == 1U && p->skipped[0].target_decicelsius == 1200,
           "the stage and the skipped stages");
    EXPECT(p->measured_decicelsius == 1234 &&
               p->measured_validity == FURNACE_HMI_CONTROLLER_MEASURED_VALID &&
               p->remaining_curing_s == 4999U && p->duration_ack_required &&
               p->recommended_s == 3600U && p->maximum_s == 9000U && p->warnings_count == 1U &&
               p->warnings[0] == 1U,
           "the temperature, durations and warnings");
    send_start_proposal(0U, 5U, 2U, 2U);
    EXPECT(p->proposal_revision == 2U && p->proposed_stage == 2U && p->skipped_count == 2U &&
               p->skipped[1].hold_minutes == 60U,
           "a newer revision replaces it");
    send_start_proposal(0U, 5U, 1U, 1U);
    EXPECT(p->proposal_revision == 2U, "an older revision does not");
    send_start_proposal(0U, 9U, 3U, 1U);
    EXPECT(p->transaction_id == 5U && p->proposal_revision == 2U, "nor another transaction's");
    confirm.transaction_id = 5U;
    confirm.proposal_revision = 2U;
    confirm.program_id = 11U;
    confirm.program_revision = 2U;
    confirm.proposed_stage = 2U;
    confirm.accepted_duration_s = 6000U;
    EXPECT(submit_command(&confirm, 2U) == FURNACE_HMI_COMMAND_LOCAL_NONE, "Confirm sent");
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_START_CONFIRM && m->transaction_id == 5U &&
               m->proposal_revision == 2U && m->program_id == 11U && m->program_revision == 2U &&
               m->proposed_stage == 2U && m->accepted_duration_s == 6000U,
           "exactly the proposal shown");
    send_start_accepted(last_request_id(), 5U, 91U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->kind == FURNACE_HMI_COMMAND_START_CONFIRM &&
               c->run_id == 91U,
           "the Confirm accepted");
    EXPECT(p->state == FURNACE_HMI_PROPOSAL_ACCEPTED, "the proposal ended accepted");
    end();
}

static void proposal_invalidated(void)
{
    const furnace_hmi_controller_start_proposal_t *p = &obs()->start_proposal;

    propose("proposal invalidated");
    start_out(FURNACE_WIRE_MSG_START_PROPOSAL_INVALIDATED);
    fx.out.u.start_proposal_invalidated.transaction_id = 4U;
    fx.out.u.start_proposal_invalidated.reason = START_MEASUREMENT_STALE;
    send_out();
    advance(10U);
    EXPECT(p->state == FURNACE_HMI_PROPOSAL_OPEN, "another transaction's invalidation is ignored");
    fx.out.u.start_proposal_invalidated.transaction_id = 5U;
    send_out();
    advance(10U);
    EXPECT(p->state == FURNACE_HMI_PROPOSAL_INVALIDATED &&
               p->invalidation_reason == START_MEASUREMENT_STALE,
           "invalidated with the reason");
    end();
}

static void proposal_cancelled(void)
{
    const struct furnace_wire_start_cancel *m = &fx.last_command.u.start_cancel;
    const furnace_hmi_command_t cancel = {.kind = FURNACE_HMI_COMMAND_START_CANCEL,
                                          .transaction_id = 5U};

    propose("proposal cancelled");
    (void)submit_command(&cancel, 2U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_START_CANCEL && m->transaction_id == 5U,
           "START_CANCEL names the transaction");
    start_out(FURNACE_WIRE_MSG_START_CANCELLED);
    fx.out.u.start_cancelled.request_id = last_request_id();
    fx.out.u.start_cancelled.transaction_id = 5U;
    send_out();
    advance(10U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_ACCEPTED &&
               obs()->command.kind == FURNACE_HMI_COMMAND_START_CANCEL,
           "the Cancel accepted");
    EXPECT(obs()->start_proposal.state == FURNACE_HMI_PROPOSAL_CANCELLED, "the proposal cancelled");
    end();
}

static void proposal_follows_status(void)
{
    const furnace_hmi_controller_start_proposal_t *p = &obs()->start_proposal;

    propose("proposal follows status");
    keep_current(400U);
    EXPECT(p->state == FURNACE_HMI_PROPOSAL_OPEN, "a STATUS without the transaction trails it");
    fx.status_start.transaction_id = 4U;
    fx.status_start.state = START_STATE_INVALIDATED;
    fx.status_start.invalidation_reason = START_MEASUREMENT_STALE;
    keep_current(200U);
    EXPECT(p->state == FURNACE_HMI_PROPOSAL_OPEN,
           "a STATUS still showing the previous transaction's end trails it too");
    fx.status_start.transaction_id = 5U;
    fx.status_start.proposal_revision = 1U;
    fx.status_start.state = START_STATE_PENDING;
    keep_current(200U);
    EXPECT(p->state == FURNACE_HMI_PROPOSAL_OPEN, "pending confirmation");
    fx.status_start.state = START_STATE_INVALIDATED;
    fx.status_start.invalidation_reason = START_MEASUREMENT_INVALID;
    keep_current(200U);
    EXPECT(p->state == FURNACE_HMI_PROPOSAL_INVALIDATED &&
               p->invalidation_reason == START_MEASUREMENT_INVALID,
           "an invalidation learned from STATUS");
    end();
    propose("proposal ended by a newer transaction");
    fx.status_start.transaction_id = 6U;
    fx.status_start.state = START_STATE_PENDING;
    keep_current(200U);
    EXPECT(obs()->start_proposal.state == FURNACE_HMI_PROPOSAL_ENDED, "a newer transaction ends it");
    end();
}

static void proposal_ends_with_the_session(void)
{
    propose("proposal ends with the session");
    synchronize(SESSION_B, 1U);
    EXPECT(obs()->start_proposal.state == FURNACE_HMI_PROPOSAL_ENDED,
           "another controller session ends it");
    end();
    propose("proposal ends with the client session");
    send_hello_ack(2U /* INVALID_CLIENT_SESSION */, SESSION_A);
    advance(10U);
    EXPECT(obs()->start_proposal.state == FURNACE_HMI_PROPOSAL_ENDED,
           "a new client session ends it (critic L5)");
    end();
}

/*
 * Critic M2: an answer that arrives after the Start became unresolved still
 * shows the controller's transaction, and STATUS's transaction is always shown,
 * so an open transaction is never invisible.
 */
static void late_proposal_is_shown(void)
{
    const furnace_hmi_command_t command = start_command();
    uint32_t id;

    begin_commands("late proposal is shown");
    (void)submit_command(&command, 1U);
    id = last_request_id();
    keep_current(3500U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED, "unresolved after its attempts");
    send_start_proposal(id + 100U, 5U, 1U, 1U);
    EXPECT(obs()->start_proposal.state == FURNACE_HMI_PROPOSAL_NONE,
           "a proposal answering another request is not shown");
    send_start_proposal(id, 5U, 1U, 1U);
    EXPECT(obs()->start_proposal.state == FURNACE_HMI_PROPOSAL_OPEN &&
               obs()->start_proposal.transaction_id == 5U &&
               obs()->start_proposal.program_id == 11U,
           "the proposal for that Start is shown");
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED, "the outcome stays unresolved");
    fx.status_start.transaction_id = 7U;
    fx.status_start.proposal_revision = 2U;
    fx.status_start.state = START_STATE_PENDING;
    keep_current(200U);
    EXPECT(obs()->start_transaction_id == 7U && obs()->start_state == START_STATE_PENDING,
           "STATUS's transaction is observed");
    end();
    begin_commands("a proposal for no Start of ours is not shown");
    send_start_proposal(42U, 5U, 1U, 1U);
    EXPECT(obs()->start_proposal.state == FURNACE_HMI_PROPOSAL_NONE, "nothing opened");
    end();
}

/* Critic M3: after a change's result the library is listed again, also at the same revision. */
static void library_listed_after_a_change(void)
{
    const furnace_hmi_command_t command = save_command();
    size_t lists;

    begin_library("library listed after a change", 5U);
    fx.commands_allowed = true;
    serve_library(5U, 2U);
    lists = fx.lists_sent;
    (void)submit_command(&command, 1U);
    send_save_result(last_request_id(), LIBRARY_UNRESOLVED);
    keep_current(200U);
    EXPECT(fx.lists_sent == lists + 1U, "listed again after UNRESOLVED");
    fx.reads_served = fx.reads_sent - 1U;
    serve_library(5U, 2U);
    lists = fx.lists_sent;
    (void)submit_command(&command, 2U);
    send_save_result(last_request_id(), SAVE_SAVED);
    keep_current(200U);
    EXPECT(fx.lists_sent == lists + 1U, "and after SAVED");
    fx.reads_served = fx.reads_sent - 1U;
    serve_library(5U, 2U);
    lists = fx.lists_sent;
    (void)submit_command(&command, 3U);
    send_save_result(last_request_id(), SAVE_INVALID);
    keep_current(200U);
    EXPECT(fx.lists_sent == lists, "not after a refusal");
    end();
}

/* Critic L6: a refusal is held at the revision observed, so it is not listed again at once. */
static void unavailable_held_at_the_observed_revision(void)
{
    begin_library("unavailable held at the observed revision", 6U);
    start_out(FURNACE_WIRE_MSG_PROGRAM_LIST);
    fx.out.u.program_list.request_id = fx.last_list.envelope.request_id;
    fx.out.u.program_list.result = LIST_STORAGE_UNAVAILABLE;
    fx.out.u.program_list.library_revision = 5U;
    send_out();
    advance(10U);
    keep_current(1000U);
    EXPECT(library()->state == FURNACE_HMI_LIBRARY_UNAVAILABLE && fx.lists_sent == 1U,
           "not listed again");
    end();
}

static void program_start_rejected(void)
{
    const furnace_hmi_command_t command = start_command();
    const furnace_hmi_command_outcome_t *c = &obs()->command;
    size_t mark;

    begin_commands("program start rejected");
    (void)submit_command(&command, 1U);
    start_out(FURNACE_WIRE_MSG_START_REJECTED);
    fx.out.u.start_rejected.request_id = last_request_id();
    fx.out.u.start_rejected.reason = START_MEASUREMENT_STALE;
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED && c->reason == START_MEASUREMENT_STALE,
           "rejected with the reason");
    (void)submit_command(&command, 2U);
    fx.out.u.start_rejected.request_id = last_request_id();
    fx.out.u.start_rejected.reason = START_DUPLICATE_REQUEST;
    send_out();
    advance(10U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_UNRESOLVED &&
               c->unresolved_cause == FURNACE_HMI_COMMAND_UNRESOLVED_DUPLICATE,
           "a duplicate is unresolved");
    mark = fx.sent_count;
    (void)submit_command(&command, 3U);
    send_rejected_command(last_request_id(), FURNACE_WIRE_MSG_START_REQUEST, REJECT_STORE_NOT_READY);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REFUSED && c->reason == REJECT_STORE_NOT_READY,
           "STORE_NOT_READY refuses it");
    keep_current(3000U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_START_REQUEST) == 1U, "and it is never sent again");
    end();
}

/* ---- diagnostics: health and history (M21-7c) ---------------------------------------------- */

#define HISTORY_PAGE_OK 0U
#define HISTORY_PAGE_UNAVAILABLE 1U
#define HISTORY_PAGE_BUSY 3U
#define HISTORY_PAGE_READ_FAILED 4U

static const furnace_hmi_controller_health_t *health(void)
{
    return furnace_hmi_controller_client_health(&fx.client);
}

static const furnace_hmi_controller_history_t *history(void)
{
    return furnace_hmi_controller_client_history(&fx.client);
}

static void begin_diagnostics(const char *name)
{
    begin(name);
    status_sequence = 10U;
    synchronize(SESSION_A, status_sequence);
}

static void send_health(uint32_t request_id, uint8_t session, uint8_t overall)
{
    struct furnace_wire_health *h = &fx.out.u.health;

    start_out(FURNACE_WIRE_MSG_HEALTH);
    h->request_id = request_id;
    (void)memset(h->session_id, session, FURNACE_WIRE_SESSION_ID_SIZE);
    h->uptime_ms = 123456U;
    h->boot_count = 7U;
    h->overall = overall;
    h->reset_cause_known = true;
    h->reset_cause = 0x2U;
    /* Wire 0.18 (furnace WI-J12): fourteen subsystems, more than the ten of 0.17. */
    h->subsystems_count = 14U;
    for (uint8_t i = 0U; i < 14U; ++i) {
        h->subsystems[i].subsystem = (uint8_t)(i + 1U);
        h->subsystems[i].state = FURNACE_HMI_HEALTH_OK;
    }
    h->subsystems[1].subsystem = 3U;
    h->subsystems[1].state = FURNACE_HMI_HEALTH_UNKNOWN;
    h->subsystems[1].detail = 0x5U;
    h->subsystems[13].state = FURNACE_HMI_HEALTH_WARNING;
    h->subsystems[13].detail = 0x6U;
    h->faults_active = 1U;
    h->faults_latched = 2U;
    h->faults_unacknowledged = 3U;
    h->service_s = 3600U;
    h->service_valid = true;
    h->uart_available = true;
    h->uart_rx_dropped = 9U;
    h->uart_tx_dropped = 17U;
    h->uart_line_errors = UINT32_MAX;
    send_out();
    advance(10U);
}

static void script_log(uint8_t log, uint32_t first, uint32_t next, uint64_t mono_base,
                       uint64_t mono_step)
{
    fx.logs[log - 1U].first = first;
    fx.logs[log - 1U].next = next;
    fx.logs[log - 1U].result = HISTORY_PAGE_OK;
    fx.logs[log - 1U].mono_base = mono_base;
    fx.logs[log - 1U].mono_step = mono_step;
    fx.logs[log - 1U].severity_cycle = 0U;
    fx.logs[log - 1U].boot = 1U;
}

/* The controller's scan bound of one query (interface "Diagnostics", fixture value). */
#define HISTORY_SCAN_ENTRIES 64U

/* Whether entry e of the scripted logs matches the request's filters, as the controller judges. */
static bool history_matches(const struct furnace_wire_event_history_request *q,
                            const struct furnace_wire_history_entry *e)
{
    if (e->severity < q->min_severity || (q->categories & (UINT32_C(1) << e->category)) == 0U) {
        return false;
    }
    if (q->boot_id != 0U && e->boot_id != q->boot_id) {
        return false;
    }
    return (q->from_ms == 0U && q->to_ms == 0U) || (e->mono_ms >= q->from_ms && e->mono_ms <= q->to_ms);
}

/* Answer the history request the client sent last, as the controller's paging does. */
static void answer_history(void)
{
    const struct furnace_wire_event_history_request *q = &fx.last_history;
    struct furnace_wire_event_history_page *p = &fx.out.u.event_history_page;
    const uint8_t index = (uint8_t)((q->log >= 1U && q->log <= 3U) ? q->log - 1U : 0U);
    uint32_t s;

    start_out(FURNACE_WIRE_MSG_EVENT_HISTORY_PAGE);
    p->request_id = q->envelope.request_id;
    p->log = q->log;
    if (fx.busy_pages > 0U) {
        fx.busy_pages--;
        p->result = HISTORY_PAGE_BUSY;
        send_out();
        advance(10U);
        return;
    }
    p->result = fx.logs[index].result;
    if (p->result == HISTORY_PAGE_OK) {
        p->first_retained = fx.logs[index].first;
        p->next_sequence = fx.logs[index].next;
        s = (q->from_sequence < fx.logs[index].first) ? fx.logs[index].first : q->from_sequence;
        p->evicted = s - q->from_sequence;
        s = (s >= fx.logs[index].first + fx.overlap) ? s - fx.overlap : fx.logs[index].first;
        for (uint32_t scanned = 0U;
             s < fx.logs[index].next && p->entries_count < q->max_entries && scanned < HISTORY_SCAN_ENTRIES;
             scanned++, s++) {
            struct furnace_wire_history_entry *e = &p->entries[p->entries_count];

            (void)memset(e, 0, sizeof(*e));
            e->log_sequence = s;
            e->boot_id = fx.logs[index].boot;
            e->mono_ms = fx.logs[index].mono_base + (uint64_t)s * fx.logs[index].mono_step;
            e->event_id = (uint16_t)(10U + q->log);
            e->category = 1U;
            e->severity = fx.logs[index].severity_cycle != 0U ? (uint8_t)(s % fx.logs[index].severity_cycle) : 0U;
            e->params_count = 1U;
            e->params[0].type = 6U;
            e->params[0].value = s;
            if (history_matches(q, e)) {
                p->entries_count++;
            }
        }
        p->scanned_to = s;
        p->more = s < fx.logs[index].next;
    }
    send_out();
    advance(10U);
}

/* Answer every history request until the client asks no more. */
static void serve_history(void)
{
    for (int guard = 0; guard < 200 && fx.history_served < fx.history_sent; guard++) {
        fx.history_served = fx.history_sent;
        answer_history();
    }
}

static void health_reported(void)
{
    uint32_t generation;

    begin_diagnostics("health reported");
    EXPECT(fx.health_sent == 1U && !health()->valid, "asked for at once, nothing yet");
    generation = furnace_hmi_controller_client_diagnostics_generation(&fx.client);
    send_health(fx.last_health_id, SESSION_B, FURNACE_HMI_HEALTH_OK);
    EXPECT(!health()->valid, "another session's report ignored");
    send_health(fx.last_health_id + 1U, SESSION_A, FURNACE_HMI_HEALTH_OK);
    EXPECT(!health()->valid, "an answer to another request ignored");
    send_health(fx.last_health_id, SESSION_A, FURNACE_HMI_HEALTH_WARNING);
    EXPECT(health()->valid && health()->current, "reported and current");
    EXPECT(furnace_hmi_controller_client_diagnostics_generation(&fx.client) != generation,
           "generation changed");
    EXPECT(health()->overall == FURNACE_HMI_HEALTH_WARNING && health()->uptime_ms == 123456U &&
               health()->boot_count == 7U && health()->reset_cause_known &&
               health()->reset_cause == 0x2U,
           "identity and overall");
    EXPECT(health()->subsystem_count == 14U && health()->subsystems[1].subsystem == 3U &&
               health()->subsystems[1].state == FURNACE_HMI_HEALTH_UNKNOWN &&
               health()->subsystems[1].detail == 0x5U,
           "subsystems as received, unknown kept");
    EXPECT(health()->subsystems[13].subsystem == 14U && health()->subsystems[13].state == FURNACE_HMI_HEALTH_WARNING &&
               health()->subsystems[13].detail == 0x6U,
           "the fourteenth subsystem of wire 0.18 kept");
    EXPECT(health()->faults_active == 1U && health()->faults_latched == 2U &&
               health()->faults_unacknowledged == 3U && health()->service_s == 3600U &&
               health()->service_valid && health()->uart_available &&
               health()->uart_rx_dropped == 9U && health()->uart_tx_dropped == 17U &&
               health()->uart_line_errors == UINT32_MAX,
           "counts and service hours");
    keep_current(FURNACE_HMI_CLIENT_HEALTH_INTERVAL_MS - 200U);
    EXPECT(fx.health_sent == 1U, "not again within the interval");
    keep_current(400U);
    EXPECT(fx.health_sent == 2U, "again after the interval");
    keep_current(FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS + 200U);
    EXPECT(fx.health_sent == 3U && health()->retries == 1U, "an unanswered request asked again");
    EXPECT(health()->valid, "the last report stays");
    end();
}

static void health_follows_the_link(void)
{
    begin_diagnostics("health follows the link");
    send_health(fx.last_health_id, SESSION_A, FURNACE_HMI_HEALTH_OK);
    keep_current(2U * FURNACE_HMI_CLIENT_HEALTH_INTERVAL_MS + 400U);
    EXPECT(health()->valid && !health()->current, "not current without a report");
    send_health(fx.last_health_id, SESSION_A, FURNACE_HMI_HEALTH_OK);
    EXPECT(health()->current, "current again");
    advance(3200U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent");
    EXPECT(health()->valid && !health()->current, "kept, not current");
    send_hello_ack(HELLO_OK, SESSION_B);
    advance(10U);
    EXPECT(!health()->valid, "a new controller session discards it");
    end();
}

/* Verifies: REQ-NFR-002, REQ-NFR-003, PROTO-006, TEST-006. Hold a real page request unanswered.
 * Neither Stop transmission nor its result may depend on releasing the page. */
static void stop_during_history(void)
{
    begin_commands("Stop during an outstanding history page");
    script_log(1U, 0U, 100U, 0U, 1000U);
    EXPECT(furnace_hmi_controller_client_read_history(&fx.client), "read requested");
    advance(10U);
    EXPECT(fx.history_sent == 1U, "extent requested");
    fx.history_served = fx.history_sent;
    answer_history();
    EXPECT(history()->reading && fx.history_sent == 2U && fx.last_history.max_entries > 1U,
           "multi-entry page outstanding");
    const size_t mark = fx.sent_count;
    EXPECT(submit(FURNACE_HMI_COMMAND_STOP, 7U) == FURNACE_HMI_COMMAND_LOCAL_NONE, "Stop submitted");
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_RUN_STOP) == 1U &&
               obs()->stop.state == FURNACE_HMI_COMMAND_PENDING, "Stop sent before page reply");
    send_run_result(true, last_request_id(), RUN_COMMAND_STOP, 0U, 77U);
    EXPECT(obs()->stop.state == FURNACE_HMI_COMMAND_ACCEPTED && obs()->stop.submission == 7U &&
               history()->reading && fx.history_sent == 2U, "Stop answered with page still held");
    serve_history();
    EXPECT(!history()->reading && history()->state == FURNACE_HMI_HISTORY_READ &&
               history()->count > 0U && obs()->stop.state == FURNACE_HMI_COMMAND_ACCEPTED,
           "history completes without overwriting Stop");
}

static void history_read_newest(void)
{
    const furnace_hmi_controller_history_t *h = history();

    begin_diagnostics("history read, newest of each log");
    /* Critical: 100 entries, 1 s apart; general: 10 entries, 10 s apart; audit: none. */
    script_log(1U, 0U, 100U, 0U, 1000U);
    script_log(2U, 0U, 10U, 0U, 10000U);
    fx.logs[2].result = HISTORY_PAGE_UNAVAILABLE;
    EXPECT(h->state == FURNACE_HMI_HISTORY_NONE && !h->reading, "nothing read");
    EXPECT(fx.history_sent == 0U, "nothing asked by itself");
    EXPECT(furnace_hmi_controller_client_read_history(&fx.client), "a read starts");
    advance(10U);
    EXPECT(fx.history_sent == 1U && h->reading && h->state == FURNACE_HMI_HISTORY_NONE,
           "reading");
    EXPECT(fx.last_history.log == 1U && fx.last_history.from_sequence == 0U &&
               fx.last_history.max_entries == 1U && fx.last_history.categories == 0x3FEU &&
               fx.last_history.boot_id == 0U && fx.last_history.min_severity == 0U,
           "the first request gives the extent of the critical log");
    answer_history();
    EXPECT(fx.last_history.log == 1U && fx.last_history.from_sequence == 60U &&
               fx.last_history.max_entries == 12U,
           "then pages from its newest entries");
    serve_history();
    EXPECT(!h->reading && h->state == FURNACE_HMI_HISTORY_READ, "read");
    EXPECT(h->logs[0].state == FURNACE_HMI_HISTORY_LOG_READ && h->logs[0].truncated &&
               h->logs[0].first_retained == 0U && h->logs[0].next_sequence == 100U,
           "critical: read, more held than read");
    EXPECT(h->logs[1].state == FURNACE_HMI_HISTORY_LOG_READ && !h->logs[1].truncated,
           "general: read whole");
    EXPECT(h->logs[2].state == FURNACE_HMI_HISTORY_LOG_UNAVAILABLE, "audit: unavailable");
    /* The window starts at the oldest critical entry read, 60 s: general 60 s to 90 s. */
    EXPECT(h->count == 44U, "40 critical and 4 general entries in the window");
    EXPECT(h->entries[0].log == 1U && h->entries[0].log_sequence == 99U, "newest first");
    EXPECT(h->entries[h->count - 1U].mono_ms == 60000U, "oldest at the window's start");
    for (uint16_t i = 1U; i < h->count; i++) {
        if (h->entries[i].mono_ms > h->entries[i - 1U].mono_ms) {
            fail("entries newest first");
            break;
        }
    }
    EXPECT(h->entries[0].event_id == 11U && h->entries[0].param_count == 1U &&
               h->entries[0].param_types[0] == 6U && h->entries[0].param_values[0] == 99U,
           "entry content as stored");
    end();
}

static void history_busy_and_lost_pages(void)
{
    const furnace_hmi_controller_history_t *h = history();
    uint32_t first_id;

    begin_diagnostics("history: busy and lost pages");
    script_log(1U, 0U, 5U, 0U, 1000U);
    script_log(2U, 0U, 5U, 500U, 1000U);
    script_log(3U, 0U, 0U, 0U, 1000U);
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    fx.busy_pages = 1U;
    answer_history();
    fx.history_served = fx.history_sent;
    advance(FURNACE_HMI_CLIENT_HISTORY_BUSY_MS - 100U);
    EXPECT(fx.history_sent == 1U, "BUSY: not asked again at once");
    advance(200U);
    EXPECT(fx.history_sent == 2U && h->retries == 1U, "asked again after the BUSY wait");
    first_id = fx.last_history.envelope.request_id;
    fx.history_served = fx.history_sent; /* this one is lost */
    keep_current(FURNACE_HMI_CLIENT_HISTORY_TIMEOUT_MS + 200U);
    EXPECT(fx.history_sent == 3U && fx.last_history.envelope.request_id != first_id &&
               h->retries == 2U,
           "a lost page asked again under a new request");
    serve_history();
    EXPECT(h->state == FURNACE_HMI_HISTORY_READ && h->count == 10U, "read after all");
    EXPECT(h->logs[2].state == FURNACE_HMI_HISTORY_LOG_READ && h->logs[2].next_sequence == 0U,
           "an empty log is read");
    EXPECT(h->entries[0].log == 2U && h->entries[1].log == 1U, "logs merged by time");
    end();
}

static void history_read_failed_keeps_what_came(void)
{
    const furnace_hmi_controller_history_t *h = history();

    begin_diagnostics("history: a failed page keeps what came");
    script_log(1U, 0U, 30U, 0U, 1000U);
    script_log(2U, 0U, 3U, 0U, 1000U);
    script_log(3U, 0U, 3U, 0U, 1000U);
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    answer_history(); /* the extent */
    answer_history(); /* entries 0..11 */
    fx.logs[0].result = HISTORY_PAGE_READ_FAILED;
    answer_history();
    serve_history();
    EXPECT(h->state == FURNACE_HMI_HISTORY_READ && h->logs[0].state == FURNACE_HMI_HISTORY_LOG_FAILED,
           "critical failed");
    EXPECT(h->count == 18U, "12 critical entries kept, 3 general, 3 audit");
    end();
}

static void history_kept_until_replaced(void)
{
    const furnace_hmi_controller_history_t *h = history();

    begin_diagnostics("history kept until replaced");
    script_log(1U, 0U, 3U, 0U, 1000U);
    script_log(2U, 0U, 3U, 0U, 1000U);
    script_log(3U, 0U, 3U, 0U, 1000U);
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    serve_history();
    EXPECT(h->count == 9U, "first read");
    script_log(1U, 0U, 5U, 0U, 1000U);
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    answer_history();
    EXPECT(h->reading && h->count == 9U, "the first read shown while the second runs");
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    serve_history();
    EXPECT(!h->reading && h->count == 11U, "replaced when the second ends");
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    advance(3200U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent");
    EXPECT(!h->reading && h->interrupted && h->count == 11U,
           "a read stopped by the link keeps the previous one");
    EXPECT(!furnace_hmi_controller_client_read_history(&fx.client), "no read while not current");
    send_hello_ack(HELLO_OK, SESSION_B);
    advance(10U);
    EXPECT(h->state == FURNACE_HMI_HISTORY_NONE && h->count == 0U,
           "a new controller session discards it");
    end();
}

/* A log that grows past its capacity while it is read keeps its newest entries. */
static void history_keeps_the_newest_of_a_growing_log(void)
{
    const furnace_hmi_controller_history_t *h = history();

    begin_diagnostics("history keeps the newest of a growing log");
    script_log(1U, 0U, 30U, 0U, 1000U);
    script_log(2U, 0U, 0U, 0U, 1000U);
    script_log(3U, 0U, 0U, 0U, 1000U);
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    answer_history(); /* the extent: 30, all of it read */
    fx.logs[0].next = 30U + FURNACE_HMI_CONTROLLER_HISTORY_PER_LOG; /* written meanwhile */
    serve_history();
    EXPECT(h->count == FURNACE_HMI_CONTROLLER_HISTORY_PER_LOG && h->logs[0].truncated,
           "at capacity, marked as more held than read");
    EXPECT(h->entries[0].log_sequence == 30U + FURNACE_HMI_CONTROLLER_HISTORY_PER_LOG - 1U,
           "the newest kept");
    end();
}

/* ---- WI-H13-c: filtered history reads ------------------------------------------------------- */

static void script_empty_logs_after(uint8_t first_empty)
{
    for (uint8_t log = first_empty; log <= 3U; log++) {
        script_log(log, 0U, 0U, 0U, 1000U);
    }
}

/* A filtered read asks the controller with the filter and finds the newest matches further back. */
static void history_filtered_read(void)
{
    const furnace_hmi_controller_history_t *h = history();
    const furnace_hmi_history_filter_t critical = { .min_severity = 3U };

    begin_diagnostics("history: a filtered read");
    script_log(1U, 0U, 200U, 0U, 1000U);
    fx.logs[0].severity_cycle = 4U; /* entries 3, 7, ... 199 are CRITICAL: 50 of them */
    script_empty_logs_after(2U);
    EXPECT(furnace_hmi_controller_client_read_history_filtered(&fx.client, &critical), "a read starts");
    advance(10U);
    EXPECT(fx.last_history.min_severity == 3U && fx.last_history.boot_id == 0U &&
               fx.last_history.from_ms == 0U && fx.last_history.to_ms == 0U &&
               fx.last_history.categories == 0x3FEU,
           "the extent asked with the filter");
    answer_history();
    EXPECT(fx.last_history.from_sequence == 0U && fx.last_history.min_severity == 3U,
           "a filtered read searches the whole log, not only its newest entries");
    serve_history();
    EXPECT(h->state == FURNACE_HMI_HISTORY_READ && h->filter.min_severity == 3U,
           "read, with the filter it was read with");
    EXPECT(h->count == FURNACE_HMI_CONTROLLER_HISTORY_PER_LOG && h->logs[0].truncated,
           "the newest 40 matches kept, more held");
    EXPECT(h->entries[0].log_sequence == 199U &&
               h->entries[h->count - 1U].log_sequence == 199U - 4U * (FURNACE_HMI_CONTROLLER_HISTORY_PER_LOG - 1U),
           "newest matches first");
    for (uint16_t i = 0U; i < h->count; i++) {
        if (h->entries[i].severity < 3U) {
            fail("only matching entries");
            break;
        }
    }
    end();
}

/* A filtered read searches the newest FURNACE_HMI_CLIENT_HISTORY_FILTER_SPAN entries of a log at most. */
static void history_filtered_read_is_bounded(void)
{
    const furnace_hmi_controller_history_t *h = history();
    const furnace_hmi_history_filter_t warnings = { .min_severity = 1U };
    const uint32_t next = FURNACE_HMI_CLIENT_HISTORY_FILTER_SPAN + 100U;

    begin_diagnostics("history: a filtered read is bounded");
    script_log(1U, 0U, next, 0U, 1000U);
    fx.logs[0].severity_cycle = 64U; /* one warning or more in 64 entries: sparse */
    script_empty_logs_after(2U);
    (void)furnace_hmi_controller_client_read_history_filtered(&fx.client, &warnings);
    advance(10U);
    answer_history();
    EXPECT(fx.last_history.from_sequence == next - FURNACE_HMI_CLIENT_HISTORY_FILTER_SPAN,
           "from the newest span");
    serve_history();
    EXPECT(h->logs[0].state == FURNACE_HMI_HISTORY_LOG_READ && h->logs[0].truncated,
           "read; older entries not searched are said");
    EXPECT(h->count > 0U && h->entries[0].log_sequence == next - 1U, "the newest match found");
    end();
}

/* Another filter while a read runs is read after it; the same one is not read twice. */
static void history_filter_change_while_reading(void)
{
    const furnace_hmi_controller_history_t *h = history();
    const furnace_hmi_history_filter_t errors = { .min_severity = 2U };
    size_t sent;

    begin_diagnostics("history: another filter while reading");
    script_log(1U, 0U, 20U, 0U, 1000U);
    fx.logs[0].severity_cycle = 4U;
    script_empty_logs_after(2U);
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    answer_history();
    (void)furnace_hmi_controller_client_read_history_filtered(&fx.client, &errors);
    advance(10U);
    EXPECT(fx.last_history.min_severity == 0U, "the read in progress goes on");
    serve_history();
    EXPECT(h->filter.min_severity == 2U && h->state == FURNACE_HMI_HISTORY_READ && !h->reading,
           "then the filtered one is read and shown");
    EXPECT(h->count == 10U, "errors and critical entries only");
    (void)furnace_hmi_controller_client_read_history_filtered(&fx.client, &errors);
    advance(10U);
    sent = fx.history_sent;
    (void)furnace_hmi_controller_client_read_history_filtered(&fx.client, &errors);
    advance(10U);
    EXPECT(fx.history_sent == sent, "the same filter while reading: not asked again");
    end();
}

/* Controller start and monotonic range go to the controller; a range needs a start. */
static void history_filter_start_and_range(void)
{
    const furnace_hmi_controller_history_t *h = history();
    const furnace_hmi_history_filter_t run = { .boot_id = 1U, .from_ms = 5000U, .to_ms = 9000U };
    const furnace_hmi_history_filter_t no_start = { .from_ms = 5000U, .to_ms = 9000U };

    begin_diagnostics("history: controller start and range");
    script_log(1U, 0U, 30U, 0U, 1000U);
    script_empty_logs_after(2U);
    (void)furnace_hmi_controller_client_read_history_filtered(&fx.client, &run);
    advance(10U);
    EXPECT(fx.last_history.boot_id == 1U && fx.last_history.from_ms == 5000U && fx.last_history.to_ms == 9000U,
           "start and range asked");
    serve_history();
    EXPECT(h->count == 5U && h->entries[0].mono_ms == 9000U && h->entries[4].mono_ms == 5000U,
           "both ends included");
    (void)furnace_hmi_controller_client_read_history_filtered(&fx.client, &no_start);
    advance(10U);
    EXPECT(fx.last_history.boot_id == 0U && fx.last_history.from_ms == 0U && fx.last_history.to_ms == 0U,
           "a range without a start is not asked (the controller would refuse it)");
    serve_history();
    EXPECT(h->count == 30U && h->filter.from_ms == 0U, "read whole, and shown as read");
    end();
}

/* A filtered read asked before the controller session is read in it, with its filter. */
static void history_filter_survives_a_new_session(void)
{
    const furnace_hmi_history_filter_t critical = { .min_severity = 3U };

    begin("history: a filter asked before the session");
    (void)furnace_hmi_controller_client_read_history_filtered(&fx.client, &critical);
    status_sequence = 10U;
    synchronize(SESSION_A, status_sequence);
    advance(10U);
    EXPECT(fx.history_sent == 1U && fx.last_history.min_severity == 3U, "read in the session with its filter");
    end();
}

/* Review 1: an answer to an earlier request is ignored; repeated entries are kept once (probes C11, C17). */
static void history_ignores_stale_and_repeated(void)
{
    const furnace_hmi_controller_history_t *h = history();
    uint32_t probe_id;

    begin_diagnostics("history ignores stale answers and repeated entries");
    script_log(1U, 0U, 20U, 0U, 1000U);
    script_log(2U, 0U, 0U, 0U, 1000U);
    script_log(3U, 0U, 0U, 0U, 1000U);
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    probe_id = fx.last_history.envelope.request_id;
    answer_history(); /* the extent; the first page is asked */
    /* A late copy of the probe's answer, under its old request ID, with other entries. */
    start_out(FURNACE_WIRE_MSG_EVENT_HISTORY_PAGE);
    fx.out.u.event_history_page.request_id = probe_id;
    fx.out.u.event_history_page.log = 1U;
    fx.out.u.event_history_page.next_sequence = 20U;
    fx.out.u.event_history_page.entries_count = 1U;
    fx.out.u.event_history_page.entries[0].log_sequence = 19U;
    send_out();
    advance(10U);
    fx.overlap = 3U; /* every page repeats three entries already served */
    fx.history_served = fx.history_sent - 1U;
    serve_history();
    EXPECT(h->state == FURNACE_HMI_HISTORY_READ && h->count == 20U, "each entry once");
    for (uint16_t i = 1U; i < h->count; i++) {
        if (h->entries[i].log_sequence + 1U != h->entries[i - 1U].log_sequence) {
            fail("entries in sequence, none repeated");
            break;
        }
    }
    end();
}

/* Review 2: a log the controller never answers is given up; the read ends. */
static void history_gives_up_an_unanswered_log(void)
{
    const furnace_hmi_controller_history_t *h = history();
    size_t asked;

    begin_diagnostics("history gives up an unanswered log");
    script_log(2U, 0U, 2U, 0U, 1000U);
    script_log(3U, 0U, 2U, 0U, 1000U);
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    keep_current(FURNACE_HMI_CLIENT_HISTORY_ATTEMPTS * (FURNACE_HMI_CLIENT_HISTORY_TIMEOUT_MS + 200U));
    asked = fx.history_sent;
    EXPECT(asked == FURNACE_HMI_CLIENT_HISTORY_ATTEMPTS + 1U, "asked again a bounded number of times");
    fx.history_served = fx.history_sent - 1U;
    serve_history();
    EXPECT(h->state == FURNACE_HMI_HISTORY_READ && !h->reading, "the read ends");
    EXPECT(h->logs[0].state == FURNACE_HMI_HISTORY_LOG_FAILED && h->logs[1].state == FURNACE_HMI_HISTORY_LOG_READ &&
               h->count == 4U,
           "the silent log failed, the others read");
    end();
}

/* Review 3: a read asked for while the link is lost starts once it is current again. */
static void history_asked_while_silent(void)
{
    const furnace_hmi_controller_history_t *h = history();

    begin_diagnostics("history asked while the link is silent");
    script_log(1U, 0U, 2U, 0U, 1000U);
    script_log(2U, 0U, 0U, 0U, 1000U);
    script_log(3U, 0U, 0U, 0U, 1000U);
    advance(3200U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent");
    EXPECT(!furnace_hmi_controller_client_read_history(&fx.client), "not current");
    advance(100U);
    EXPECT(fx.history_sent == 0U, "nothing sent while silent");
    send_hello_ack(HELLO_OK, SESSION_A);
    send_status(30U, 1250, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_A);
    send_fault_list(obs()->snapshot_request_id, 30U, 0U, 0U, 0U);
    send_snapshot_end(obs()->snapshot_request_id, 30U, 3U, 5U);
    advance(10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "connected again");
    serve_history();
    EXPECT(h->state == FURNACE_HMI_HISTORY_READ && h->count == 2U, "read once current");
    end();
}

/* A refused read is asked again later, and a refusal for the link says HELLO (probe C16). */
static void history_read_refused(void)
{
    size_t mark;

    begin_diagnostics("history read refused");
    (void)furnace_hmi_controller_client_read_history(&fx.client);
    advance(10U);
    mark = fx.sent_count;
    send_command_rejected(fx.last_history.envelope.request_id, REJECT_NOT_CONNECTED);
    advance(10U);
    EXPECT(sent_since(mark, FURNACE_WIRE_MSG_HELLO) >= 1U, "HELLO after NOT_CONNECTED");
    end();
}

/* ---- recording settings (WI-H13; interface "Recording configuration") ------------------------ */

#define RUN_OK 0U
#define RUN_NOT_FOUND 1U
#define RUN_UNAVAILABLE 2U
#define RUN_BUSY 3U
#define RUN_READ_FAILED 4U

static const furnace_hmi_controller_recording_t *recording(void)
{
    return furnace_hmi_controller_client_recording(&fx.client);
}

/* DIAG_CONFIG as the controller sends it: TRACE then HEALTH, TRACE operator-adjustable. */
static void send_diag_config(uint32_t request_id, uint32_t trace_ms, uint32_t health_ms)
{
    struct furnace_wire_diag_config *d = &fx.out.u.diag_config;

    start_out(FURNACE_WIRE_MSG_DIAG_CONFIG);
    d->request_id = request_id;
    d->streams_count = 2U;
    d->streams[0].stream = FURNACE_HMI_RECORDING_STREAM_TRACE;
    d->streams[0].enabled = true;
    d->streams[0].operator_adjustable = true;
    d->streams[0].interval_ms = trace_ms;
    d->streams[0].min_ms = 1000U;
    d->streams[0].max_ms = 600000U;
    d->streams[1].stream = FURNACE_HMI_RECORDING_STREAM_HEALTH;
    d->streams[1].enabled = false;
    d->streams[1].operator_adjustable = false;
    d->streams[1].interval_ms = health_ms;
    d->streams[1].min_ms = 10000U;
    d->streams[1].max_ms = 3600000U;
    send_out();
    advance(10U);
}

static void send_recording_result(uint32_t request_id, uint8_t stream, uint8_t result, bool enabled,
                                  uint32_t interval_ms)
{
    struct furnace_wire_recording_result *r = &fx.out.u.recording_result;

    start_out(FURNACE_WIRE_MSG_RECORDING_RESULT);
    r->request_id = request_id;
    r->stream = stream;
    r->result = result;
    r->enabled = enabled;
    r->interval_ms = interval_ms;
    send_out();
    advance(10U);
}

static furnace_hmi_command_t recording_command(uint8_t stream, bool enabled, uint32_t interval_ms)
{
    const furnace_hmi_command_t c = {.kind = FURNACE_HMI_COMMAND_RECORDING_CHANGE,
                                     .recording_stream = stream,
                                     .recording_enabled = enabled,
                                     .recording_interval_ms = interval_ms};

    return c;
}

static void recording_read_on_request(void)
{
    const furnace_hmi_controller_recording_t *r = recording();
    uint32_t generation;

    begin_diagnostics("recording settings read on request");
    keep_current(400U);
    EXPECT(fx.config_sent == 0U && !r->valid, "nothing asked by itself");
    EXPECT(furnace_hmi_controller_client_read_diag_config(&fx.client), "a read starts");
    advance(10U);
    EXPECT(fx.config_sent == 1U && r->reading, "DIAG_CONFIG_REQUEST sent");
    generation = furnace_hmi_controller_client_diagnostics_generation(&fx.client);
    send_diag_config(fx.last_config_id + 1U, 30000U, 60000U);
    EXPECT(!r->valid, "an answer to another request ignored");
    send_diag_config(fx.last_config_id, 30000U, 60000U);
    EXPECT(r->valid && !r->reading && r->count == 2U, "read");
    EXPECT(furnace_hmi_controller_client_diagnostics_generation(&fx.client) != generation,
           "generation changed");
    EXPECT(r->streams[0].stream == FURNACE_HMI_RECORDING_STREAM_TRACE && r->streams[0].enabled &&
               r->streams[0].operator_adjustable && r->streams[0].interval_ms == 30000U &&
               r->streams[0].min_ms == 1000U && r->streams[0].max_ms == 600000U,
           "trace as received");
    EXPECT(r->streams[1].stream == FURNACE_HMI_RECORDING_STREAM_HEALTH && !r->streams[1].enabled &&
               !r->streams[1].operator_adjustable && r->streams[1].interval_ms == 60000U,
           "health as received, engineering-only kept");
    (void)furnace_hmi_controller_client_read_diag_config(&fx.client);
    advance(10U);
    keep_current(FURNACE_HMI_CLIENT_SYNC_TIMEOUT_MS + 200U);
    EXPECT(fx.config_sent == 3U && r->retries == 1U && r->valid, "an unanswered read asked again");
    send_hello_ack(HELLO_OK, SESSION_B);
    advance(10U);
    EXPECT(!r->valid, "a new controller session discards it");
    end();
}

static void recording_change_applied_and_refused(void)
{
    const furnace_hmi_controller_recording_t *r = recording();
    const furnace_hmi_command_outcome_t *c = &obs()->command;
    furnace_hmi_command_t command = recording_command(FURNACE_HMI_RECORDING_STREAM_TRACE, true, 60000U);

    begin_commands("recording change");
    (void)furnace_hmi_controller_client_read_diag_config(&fx.client);
    advance(10U);
    send_diag_config(fx.last_config_id, 30000U, 60000U);
    (void)submit_command(&command, 1U);
    EXPECT(fx.last_command_type == FURNACE_WIRE_MSG_RECORDING_CHANGE &&
               fx.last_command.u.recording_change.stream == FURNACE_HMI_RECORDING_STREAM_TRACE &&
               fx.last_command.u.recording_change.enabled &&
               fx.last_command.u.recording_change.interval_ms == 60000U,
           "RECORDING_CHANGE sent with the stream, enable and interval");
    EXPECT(c->state == FURNACE_HMI_COMMAND_PENDING, "pending");
    send_recording_result(last_request_id(), FURNACE_HMI_RECORDING_STREAM_HEALTH,
                          FURNACE_HMI_RECORDING_RESULT_APPLIED, true, 60000U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_PENDING, "a result naming another stream ignored");
    send_recording_result(last_request_id(), FURNACE_HMI_RECORDING_STREAM_TRACE,
                          FURNACE_HMI_RECORDING_RESULT_APPLIED, true, 60000U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_ACCEPTED && c->recording_stream == 1U &&
               c->recording_enabled && c->recording_interval_ms == 60000U,
           "APPLIED is accepted with the settings in effect");
    EXPECT(r->streams[0].interval_ms == 60000U && r->streams[0].min_ms == 1000U,
           "the stream shows the result at once, bounds kept");
    command = recording_command(FURNACE_HMI_RECORDING_STREAM_HEALTH, true, 60000U);
    (void)submit_command(&command, 2U);
    send_recording_result(last_request_id(), FURNACE_HMI_RECORDING_STREAM_HEALTH,
                          FURNACE_HMI_RECORDING_RESULT_ENGINEERING_ONLY, false, 60000U);
    EXPECT(c->state == FURNACE_HMI_COMMAND_REJECTED &&
               c->reason == FURNACE_HMI_RECORDING_RESULT_ENGINEERING_ONLY && !c->recording_enabled,
           "ENGINEERING_ONLY is rejected with the settings in effect");
    EXPECT(!r->streams[1].enabled, "the refused stream unchanged");
    end();
}

/*
 * DIAG_CONFIG is built from the published status (one period old at most): an answer to a read
 * sent before, or within two status intervals after, a stream's result keeps the result.
 */
static void recording_result_held_over_an_older_read(void)
{
    const furnace_hmi_controller_recording_t *r = recording();
    const furnace_hmi_command_t command =
        recording_command(FURNACE_HMI_RECORDING_STREAM_TRACE, true, 60000U);
    uint32_t early;

    begin_commands("recording result held over an older read");
    (void)furnace_hmi_controller_client_read_diag_config(&fx.client);
    advance(10U);
    send_diag_config(fx.last_config_id, 30000U, 60000U);
    (void)furnace_hmi_controller_client_read_diag_config(&fx.client);
    advance(10U);
    early = fx.last_config_id;
    (void)submit_command(&command, 1U);
    send_recording_result(last_request_id(), FURNACE_HMI_RECORDING_STREAM_TRACE,
                          FURNACE_HMI_RECORDING_RESULT_APPLIED, true, 60000U);
    send_diag_config(early, 30000U, 90000U);
    EXPECT(r->streams[0].interval_ms == 60000U && r->streams[1].interval_ms == 90000U,
           "a read sent before the result keeps it; the other stream is taken");
    (void)furnace_hmi_controller_client_read_diag_config(&fx.client);
    advance(10U);
    send_diag_config(fx.last_config_id, 30000U, 90000U);
    EXPECT(r->streams[0].interval_ms == 60000U, "a read sent just after it keeps it too");
    keep_current(800U);
    (void)furnace_hmi_controller_client_read_diag_config(&fx.client);
    advance(10U);
    send_diag_config(fx.last_config_id, 45000U, 90000U);
    EXPECT(r->streams[0].interval_ms == 45000U, "a later read is taken (another client changed it)");
    end();
}

static void unresolved_recording_change_reads_again(void)
{
    const furnace_hmi_command_t command =
        recording_command(FURNACE_HMI_RECORDING_STREAM_TRACE, false, 30000U);

    begin_commands("unresolved recording change reads the settings again");
    (void)submit_command(&command, 1U);
    keep_current(FURNACE_HMI_CLIENT_COMMAND_ATTEMPTS * FURNACE_HMI_CLIENT_COMMAND_RETRY_MS + 400U);
    EXPECT(obs()->command.state == FURNACE_HMI_COMMAND_UNRESOLVED, "unresolved");
    EXPECT(fx.config_sent == 1U, "the settings in effect are read again");
    end();
}

/* ---- run records (WI-H13; interface "Run records") ----------------------------------------- */

static const furnace_hmi_controller_run_records_t *run_records(void)
{
    return furnace_hmi_controller_client_run_records(&fx.client);
}

static const furnace_hmi_controller_run_record_t *run_record(void)
{
    return furnace_hmi_controller_client_run_record(&fx.client);
}

/* n records, newest first, sequences newest..newest-n+1. */
static void script_records(uint8_t n, uint32_t newest, uint8_t stages, uint32_t interval_ms,
                           uint16_t count)
{
    fx.rec_count = n;
    fx.run_result = RUN_OK;
    for (uint8_t i = 0U; i < n; i++) {
        fx.recs[i].sequence = newest - i;
        fx.recs[i].stage_count = stages;
        fx.recs[i].interval_ms = interval_ms;
        fx.recs[i].count = count;
    }
}

static int find_record(uint32_t sequence)
{
    if (fx.rec_count == 0U) {
        return -1;
    }
    if (sequence == 0U) {
        return 0;
    }
    for (uint8_t i = 0U; i < fx.rec_count; i++) {
        if (fx.recs[i].sequence == sequence) {
            return (int)i;
        }
    }
    return -1;
}

static void answer_run_record(uint8_t result)
{
    struct furnace_wire_run_record *r = &fx.out.u.run_record;
    const uint8_t index = fx.last_run_record.index;

    start_out(FURNACE_WIRE_MSG_RUN_RECORD);
    r->request_id = fx.last_run_record.envelope.request_id;
    r->records = fx.rec_count;
    if (result == RUN_OK && index >= fx.rec_count) {
        result = RUN_NOT_FOUND;
    }
    r->result = result;
    if (result != RUN_OK) {
        return;
    }
    r->sequence = fx.recs[index].sequence;
    r->state = FURNACE_HMI_RUN_RECORD_CLOSED;
    r->run_id = 100U + r->sequence;
    r->session_kind = 1U;
    r->program_id = 7U;
    r->program_revision = 3U;
    r->program_name[0] = 'P';
    r->program_name[1] = (char)('0' + (r->sequence % 10U));
    r->stage_count = fx.recs[index].stage_count;
    r->stage_index = (uint8_t)(r->stage_count - 1U);
    r->start_temperature = 250;
    r->start_wall_known = true;
    r->start_wall_ms = 1767225600000LL + (int64_t)r->sequence * 3600000LL;
    r->run_elapsed_ms = 7200000U;
    r->outcome = 1U;
    r->trace_interval_ms = fx.recs[index].interval_ms;
    r->trace_count = fx.recs[index].count;
}

static void answer_run_stages(uint8_t result)
{
    struct furnace_wire_run_stages *r = &fx.out.u.run_stages;
    int at;

    start_out(FURNACE_WIRE_MSG_RUN_STAGES);
    r->request_id = fx.last_run_stages.envelope.request_id;
    r->sequence = fx.last_run_stages.sequence;
    r->first_stage = fx.last_run_stages.first_stage;
    at = find_record(r->sequence);
    if (result == RUN_OK && at < 0) {
        result = RUN_NOT_FOUND;
    }
    r->result = result;
    if (result != RUN_OK) {
        return;
    }
    r->stage_count = fx.recs[at].stage_count;
    for (uint8_t s = r->first_stage; s < r->stage_count && r->stages_count < 12U; s++) {
        struct furnace_wire_run_stage *g = &r->stages[r->stages_count++];

        g->result = 1U;
        g->kind = (uint8_t)(1U + (s % 2U));
        g->entered_ms = (uint32_t)s * 1000U;
        g->target = 1000 + (int32_t)s * 10;
        g->max_deviation = (int32_t)s;
    }
}

static void answer_run_trace(uint8_t result)
{
    struct furnace_wire_run_trace *r = &fx.out.u.run_trace;
    int at;

    start_out(FURNACE_WIRE_MSG_RUN_TRACE);
    r->request_id = fx.last_run_trace.envelope.request_id;
    r->sequence = fx.last_run_trace.sequence;
    r->first_point = fx.last_run_trace.first_point;
    at = find_record(r->sequence);
    if (result == RUN_OK && at < 0) {
        result = RUN_NOT_FOUND;
    }
    r->result = result;
    if (result != RUN_OK) {
        return;
    }
    r->interval_ms = fx.recs[at].interval_ms;
    r->count = fx.recs[at].count;
    for (uint16_t i = r->first_point; i < r->count && r->points_count < 128U; i++) {
        struct furnace_wire_trace_point *t = &r->points[r->points_count++];

        t->low = (i == 3U) ? INT16_MIN : (int16_t)i;
        t->high = (int16_t)(i + 5U);
        t->setpoint = (int16_t)(i + 2U);
    }
}

/* Answer the run-record read the client sent last, as the controller does. */
static void answer_run(void)
{
    uint8_t result = fx.run_result;

    if (fx.busy_runs > 0U) {
        fx.busy_runs--;
        result = RUN_BUSY;
    }
    if (fx.last_run_type == FURNACE_WIRE_MSG_RUN_RECORD_REQUEST) {
        answer_run_record(result);
    } else if (fx.last_run_type == FURNACE_WIRE_MSG_RUN_STAGES_REQUEST) {
        answer_run_stages(result);
    } else if (fx.last_run_type == FURNACE_WIRE_MSG_RUN_TRACE_REQUEST) {
        answer_run_trace(result);
    } else {
        return;
    }
    send_out();
    advance(10U);
}

/* Answer every run-record read until the client asks no more. */
static void serve_runs(void)
{
    for (int guard = 0; guard < 100 && fx.runs_served < fx.runs_sent; guard++) {
        fx.runs_served = fx.runs_sent;
        answer_run();
    }
}

static void run_records_listed(void)
{
    const furnace_hmi_controller_run_records_t *l = run_records();
    uint32_t generation;

    begin_diagnostics("run records listed");
    script_records(3U, 12U, 4U, 30000U, 10U);
    keep_current(400U);
    EXPECT(fx.runs_sent == 0U && l->state == FURNACE_HMI_RUN_READ_NONE, "nothing asked by itself");
    generation = furnace_hmi_controller_client_run_records_generation(&fx.client);
    EXPECT(furnace_hmi_controller_client_read_run_records(&fx.client), "a read starts");
    advance(10U);
    EXPECT(fx.runs_sent == 1U && fx.last_run_type == FURNACE_WIRE_MSG_RUN_RECORD_REQUEST &&
               fx.last_run_record.index == 0U && l->reading,
           "the newest asked first");
    serve_runs();
    EXPECT(fx.runs_sent == 3U, "one request per stored record");
    EXPECT(l->state == FURNACE_HMI_RUN_READ_DONE && !l->reading && l->stored == 3U && l->count == 3U,
           "listed");
    EXPECT(l->summaries[0].sequence == 12U && l->summaries[2].sequence == 10U, "newest first");
    EXPECT(l->summaries[0].run_id == 112U && l->summaries[0].stage_count == 4U &&
               l->summaries[0].trace_interval_ms == 30000U && l->summaries[0].trace_count == 10U &&
               strcmp(l->summaries[0].program_name, "P2") == 0 && l->summaries[0].start_wall_known,
           "summary as received");
    EXPECT(furnace_hmi_controller_client_run_records_generation(&fx.client) != generation,
           "generation changed");
    end();
}

static void run_records_unavailable_and_empty(void)
{
    const furnace_hmi_controller_run_records_t *l = run_records();

    begin_diagnostics("run records unavailable or none");
    script_records(0U, 0U, 0U, 0U, 0U);
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    serve_runs();
    EXPECT(l->state == FURNACE_HMI_RUN_READ_DONE && l->count == 0U && fx.runs_sent == 1U,
           "none stored: an empty listing");
    fx.run_result = RUN_UNAVAILABLE;
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    serve_runs();
    EXPECT(l->state == FURNACE_HMI_RUN_READ_UNAVAILABLE && l->count == 0U, "unavailable");
    fx.run_result = RUN_READ_FAILED;
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    serve_runs();
    EXPECT(l->state == FURNACE_HMI_RUN_READ_FAILED, "READ_FAILED fails the listing");
    end();
}

/* A session that starts during the listing shifts the indexes: the listing is read again. */
static void run_records_listing_shifted(void)
{
    const furnace_hmi_controller_run_records_t *l = run_records();

    begin_diagnostics("run records listing shifted by a new record");
    script_records(4U, 20U, 2U, 30000U, 4U);
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    fx.runs_served = fx.runs_sent;
    answer_run(); /* index 0: 20 */
    script_records(4U, 21U, 2U, 30000U, 4U); /* a new record; the oldest goes */
    serve_runs();
    EXPECT(l->state == FURNACE_HMI_RUN_READ_DONE && l->count == 4U && l->retries >= 1U,
           "read again from the newest");
    EXPECT(l->summaries[0].sequence == 21U && l->summaries[3].sequence == 18U, "consistent");
    end();
}

static void run_record_opened(void)
{
    const furnace_hmi_controller_run_record_t *r = run_record();

    begin_diagnostics("run record opened");
    script_records(2U, 5U, 14U, 30000U, 200U);
    EXPECT(!furnace_hmi_controller_client_open_run_record(&fx.client, 5U), "not listed: not opened");
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    serve_runs();
    EXPECT(furnace_hmi_controller_client_open_run_record(&fx.client, 4U), "a listed record opens");
    advance(10U);
    EXPECT(fx.last_run_type == FURNACE_WIRE_MSG_RUN_STAGES_REQUEST &&
               fx.last_run_stages.sequence == 4U && fx.last_run_stages.first_stage == 0U &&
               r->reading,
           "its stages asked for by sequence");
    fx.runs_served = fx.runs_sent;
    answer_run();
    EXPECT(fx.last_run_type == FURNACE_WIRE_MSG_RUN_STAGES_REQUEST &&
               fx.last_run_stages.first_stage == 12U,
           "then the second page of stages");
    fx.runs_served = fx.runs_sent;
    answer_run();
    EXPECT(fx.last_run_type == FURNACE_WIRE_MSG_RUN_TRACE_REQUEST &&
               fx.last_run_trace.sequence == 4U && fx.last_run_trace.first_point == 0U,
           "then the trace");
    serve_runs();
    EXPECT(r->state == FURNACE_HMI_RUN_READ_DONE && !r->reading, "read");
    EXPECT(r->summary.sequence == 4U && r->summary.run_id == 104U, "the listed summary");
    EXPECT(r->stage_count == 14U && r->stages[13].target == 1130 && r->stages[13].kind == 2U &&
               r->stages[12].entered_ms == 12000U && r->stages[0].max_deviation == 0,
           "every stage");
    EXPECT(r->trace_interval_ms == 30000U && r->trace_count == 200U && r->trace[199].high == 204 &&
               r->trace[3].low == FURNACE_HMI_TRACE_NO_VALUE && r->trace[130].setpoint == 132,
           "every trace point, no value kept");
    end();
}

/* A trace that merged its points between pages is read again. */
static void run_trace_changed_between_pages(void)
{
    const furnace_hmi_controller_run_record_t *r = run_record();
    size_t trace_starts = 0U;

    begin_diagnostics("run trace changed between pages");
    script_records(1U, 9U, 1U, 30000U, 256U);
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    serve_runs();
    (void)furnace_hmi_controller_client_open_run_record(&fx.client, 9U);
    advance(10U);
    fx.runs_served = fx.runs_sent;
    answer_run(); /* stages */
    fx.runs_served = fx.runs_sent;
    answer_run(); /* trace 0..127 */
    fx.recs[0].interval_ms = 60000U; /* merged pairs: fewer points at twice the interval */
    fx.recs[0].count = 130U;
    for (int guard = 0; guard < 20 && fx.runs_served < fx.runs_sent; guard++) {
        fx.runs_served = fx.runs_sent;
        trace_starts += (fx.last_run_type == FURNACE_WIRE_MSG_RUN_TRACE_REQUEST &&
                         fx.last_run_trace.first_point == 0U)
                            ? 1U
                            : 0U;
        answer_run();
    }
    EXPECT(trace_starts == 1U, "the trace asked again from its start");
    EXPECT(r->state == FURNACE_HMI_RUN_READ_DONE && r->trace_interval_ms == 60000U &&
               r->trace_count == 130U && r->trace[129].high == 134,
           "one consistent trace");
    end();
}

static void run_record_busy_lost_and_given_up(void)
{
    const furnace_hmi_controller_run_records_t *l = run_records();

    begin_diagnostics("run records: busy, lost and given up");
    script_records(1U, 3U, 1U, 30000U, 1U);
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    fx.busy_runs = 1U;
    fx.runs_served = fx.runs_sent;
    answer_run();
    advance(FURNACE_HMI_CLIENT_HISTORY_BUSY_MS - 100U);
    EXPECT(fx.runs_sent == 1U, "BUSY: not asked again at once");
    advance(200U);
    EXPECT(fx.runs_sent == 2U && l->retries == 1U, "asked again after the BUSY wait");
    serve_runs();
    EXPECT(l->state == FURNACE_HMI_RUN_READ_DONE && l->count == 1U, "read after all");
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    keep_current(FURNACE_HMI_CLIENT_HISTORY_ATTEMPTS * (FURNACE_HMI_CLIENT_HISTORY_TIMEOUT_MS + 200U));
    EXPECT(fx.runs_sent == 2U + FURNACE_HMI_CLIENT_HISTORY_ATTEMPTS,
           "asked again a bounded number of times");
    EXPECT(l->state == FURNACE_HMI_RUN_READ_FAILED && !l->reading, "given up as failed");
    end();
}

static void run_records_follow_the_link(void)
{
    const furnace_hmi_controller_run_records_t *l = run_records();
    const furnace_hmi_controller_run_record_t *r = run_record();

    begin_diagnostics("run records follow the link");
    script_records(2U, 8U, 2U, 30000U, 3U);
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    serve_runs();
    (void)furnace_hmi_controller_client_open_run_record(&fx.client, 8U);
    advance(10U);
    serve_runs();
    EXPECT(r->state == FURNACE_HMI_RUN_READ_DONE, "opened");
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    advance(3200U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_SILENT, "silent");
    EXPECT(!l->reading && l->interrupted && l->count == 2U,
           "a read stopped by the link keeps the listing");
    send_hello_ack(HELLO_OK, SESSION_B);
    advance(10U);
    EXPECT(l->state == FURNACE_HMI_RUN_READ_NONE && l->count == 0U &&
               r->state == FURNACE_HMI_RUN_READ_NONE,
           "a new controller session discards them");
    end();
}

static void run_record_not_found(void)
{
    const furnace_hmi_controller_run_record_t *r = run_record();

    begin_diagnostics("run record no longer stored");
    script_records(2U, 6U, 2U, 30000U, 3U);
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    serve_runs();
    script_records(2U, 8U, 2U, 30000U, 3U); /* 5 and 6 evicted */
    (void)furnace_hmi_controller_client_open_run_record(&fx.client, 5U);
    advance(10U);
    serve_runs();
    EXPECT(r->state == FURNACE_HMI_RUN_READ_NOT_FOUND && !r->reading, "not found");
    end();
}


/*
 * Found by the end-to-end workflow (WI-H13-b1): a read asked for before the first controller
 * session is known survives that session's start, which discards everything read before.
 */
static void reads_asked_before_the_first_session(void)
{
    begin("reads asked before the first controller session");
    script_records(1U, 4U, 1U, 30000U, 1U);
    EXPECT(!furnace_hmi_controller_client_read_diag_config(&fx.client), "not current yet");
    EXPECT(!furnace_hmi_controller_client_read_run_records(&fx.client), "not current yet");
    EXPECT(!furnace_hmi_controller_client_read_history(&fx.client), "not current yet");
    advance(100U);
    EXPECT(fx.config_sent == 0U && fx.runs_sent == 0U && fx.history_sent == 0U, "nothing sent before the session");
    status_sequence = 10U;
    synchronize(SESSION_A, status_sequence);
    advance(10U);
    EXPECT(fx.config_sent == 1U, "the recording settings are read once current");
    EXPECT(fx.runs_sent == 1U && fx.last_run_type == FURNACE_WIRE_MSG_RUN_RECORD_REQUEST,
           "the run records are listed once current");
    EXPECT(fx.history_sent == 1U, "the history is read once current");
    end();
}

/* A read in flight when another controller session starts is asked again in the new one. */
static void reads_in_flight_across_a_new_session(void)
{
    begin_diagnostics("reads in flight across a new controller session");
    script_records(1U, 4U, 1U, 30000U, 1U);
    (void)furnace_hmi_controller_client_read_diag_config(&fx.client);
    (void)furnace_hmi_controller_client_read_run_records(&fx.client);
    advance(10U);
    EXPECT(fx.config_sent == 1U && fx.runs_sent == 1U, "both sent");
    send_hello_ack(HELLO_OK, SESSION_B);
    send_capabilities(0U, SESSION_B);
    advance(10U);
    EXPECT(!recording()->valid && run_records()->state == FURNACE_HMI_RUN_READ_NONE,
           "the new session discards what was read");
    status_sequence = 20U;
    send_status(status_sequence, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_B);
    send_fault_list(obs()->snapshot_request_id, status_sequence, 0U, 0U, 0U);
    send_snapshot_end(obs()->snapshot_request_id, status_sequence, 3U, 5U);
    advance(10U);
    EXPECT(obs()->link == FURNACE_HMI_LINK_CONNECTED, "current in the new session");
    EXPECT(fx.config_sent == 2U && fx.runs_sent == 2U, "both asked again in the new session");
    end();
}

/* ---- WI-A06: the controller's check of an unsaved draft (PROGRAM_CHECK) ------------------- */

#define REJECT_QUEUE_FULL 5U
#define REJECT_NOT_CONFIGURED 8U

static const furnace_hmi_program_check_t *check(void)
{
    return furnace_hmi_controller_client_program_check(&fx.client);
}

/* A two-stage draft: Heating to target at rate, then a Hold; fill as given. */
static furnace_hmi_program_draft_t draft_of(int32_t target, int32_t rate, uint8_t fill_stage,
                                            uint32_t fill_minutes)
{
    furnace_hmi_program_draft_t d;

    (void)memset(&d, 0, sizeof(d));
    (void)memcpy(d.name, "Cure A", sizeof("Cure A"));
    d.stage_count = 2U;
    d.stages[0] = (furnace_hmi_program_check_stage_t){.kind = 1U,
                                                      .target_decicelsius = target,
                                                      .rate_decicelsius_per_min = rate};
    d.stages[1] = (furnace_hmi_program_check_stage_t){.kind = 2U,
                                                      .target_decicelsius = target,
                                                      .duration_minutes = 90U};
    d.fill_stage = fill_stage;
    d.fill_minutes = fill_minutes;
    return d;
}

/* PROGRAM_CHECK_RESULT: valid, plan from 230 to the draft's target, a NEAREST fill of two. */
static void send_check_result(uint32_t request_id, int32_t target)
{
    struct furnace_wire_program_check_result *r = &fx.out.u.program_check_result;

    start_out(FURNACE_WIRE_MSG_PROGRAM_CHECK_RESULT);
    r->request_id = request_id;
    r->result = 0U;
    r->error_stage = 0xFFU;
    r->planning_reference = 230;
    r->curing_estimate_s = 9000U;
    r->exceeds_recommended = true;
    r->fill_result = 2U;
    r->fill_from = 230;
    r->fill_options_count = 2U;
    r->fill_options[0] = (struct furnace_wire_rate_option){.rate = 7, .stage_s = 3300U};
    r->fill_options[1] = (struct furnace_wire_rate_option){.rate = 6, .stage_s = 3600U};
    r->plan_count = 2U;
    r->plan[0] = (struct furnace_wire_plan_point){.end_s = 3600U, .end_temperature = target};
    r->plan[1] = (struct furnace_wire_plan_point){.end_s = 9000U, .end_temperature = target};
    send_out();
    advance(10U);
}

static void check_answered(void)
{
    const furnace_hmi_program_draft_t d = draft_of(1200, 0, 0U, 60U);
    uint32_t number;
    uint32_t generation;

    begin_diagnostics("a draft checked and answered");
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_IDLE && !check()->answer_known,
           "nothing asked at first");
    number = furnace_hmi_controller_client_check_program(&fx.client, &d);
    EXPECT(number != 0U && check()->asked == number &&
               check()->state == FURNACE_HMI_PROGRAM_CHECK_PENDING,
           "pending once asked");
    advance(10U);
    EXPECT(fx.checks_sent == 1U, "PROGRAM_CHECK sent");
    EXPECT(strcmp(fx.last_check.name, "Cure A") == 0 && fx.last_check.stages_count == 2U &&
               fx.last_check.stages[0].kind == 1U && fx.last_check.stages[0].target == 1200 &&
               fx.last_check.stages[0].rate == 0 && fx.last_check.stages[1].kind == 2U &&
               fx.last_check.stages[1].duration_minutes == 90U &&
               fx.last_check.stages[1].target == 0 && fx.last_check.stages[1].rate == 0 &&
               fx.last_check.fill_stage == 0U && fx.last_check.fill_minutes == 60U,
           "the draft as given");
    generation = furnace_hmi_controller_client_program_check_generation(&fx.client);
    send_check_result(fx.last_check.envelope.request_id + 1U, 1200);
    EXPECT(!check()->answer_known, "an answer to another request ignored");
    send_check_result(fx.last_check.envelope.request_id, 1200);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_ANSWERED && check()->answer_known &&
               check()->answer.number == number,
           "answered");
    EXPECT(furnace_hmi_controller_client_program_check_generation(&fx.client) != generation,
           "generation changed");
    EXPECT(check()->answer.valid && check()->answer.error_stage == 0xFFU &&
               check()->answer.planning_reference_decicelsius == 230 &&
               check()->answer.curing_estimate_s == 9000U && check()->answer.exceeds_recommended &&
               !check()->answer.above_maximum,
           "validity and estimate as received");
    EXPECT(check()->answer.fill_result == FURNACE_HMI_PROGRAM_FILL_NEAREST &&
               check()->answer.fill_from_decicelsius == 230 &&
               check()->answer.fill_option_count == 2U &&
               check()->answer.fill_options[0].rate_decicelsius_per_min == 7 &&
               check()->answer.fill_options[1].stage_s == 3600U,
           "fill as received");
    EXPECT(check()->answer.plan_count == 2U && check()->answer.plan[0].end_s == 3600U &&
               check()->answer.plan[1].end_decicelsius == 1200,
           "plan as received");
    keep_current(5000U);
    EXPECT(fx.checks_sent == 1U, "an answered check is not sent again");
    end();
}

static void newest_draft_wins(void)
{
    const furnace_hmi_program_draft_t a = draft_of(1000, 20, 0xFFU, 0U);
    const furnace_hmi_program_draft_t b = draft_of(1100, 20, 0xFFU, 0U);
    const furnace_hmi_program_draft_t c = draft_of(1300, 20, 0xFFU, 0U);
    uint32_t first;
    uint32_t newest;

    begin_diagnostics("only the newest draft waits for the check in flight");
    first = furnace_hmi_controller_client_check_program(&fx.client, &a);
    advance(10U);
    EXPECT(fx.checks_sent == 1U, "the first sent");
    (void)furnace_hmi_controller_client_check_program(&fx.client, &b);
    newest = furnace_hmi_controller_client_check_program(&fx.client, &c);
    advance(10U);
    EXPECT(fx.checks_sent == 1U, "one check in flight at a time");
    EXPECT(check()->asked == newest && newest != first, "the newest asked");
    send_check_result(fx.last_check.envelope.request_id, 1000);
    EXPECT(check()->answer_known && check()->answer.number == first &&
               check()->state == FURNACE_HMI_PROGRAM_CHECK_PENDING,
           "the older answer kept, the newest still pending (stale)");
    EXPECT(fx.checks_sent == 2U && fx.last_check.stages[0].target == 1300,
           "then only the newest sent");
    send_check_result(fx.last_check.envelope.request_id, 1300);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_ANSWERED &&
               check()->answer.number == newest && check()->answer.plan[0].end_decicelsius == 1300,
           "the newest answered");
    end();
}

static void unanswered_check_sent_again(void)
{
    const furnace_hmi_program_draft_t d = draft_of(1200, 20, 0xFFU, 0U);
    uint32_t first_request;

    begin_diagnostics("an unanswered check is sent again");
    (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
    advance(10U);
    first_request = fx.last_check.envelope.request_id;
    keep_current(FURNACE_HMI_CLIENT_CHECK_TIMEOUT_MS - 200U);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_PENDING && fx.checks_sent == 1U,
           "pending within the timeout");
    keep_current(400U);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_UNANSWERED, "unanswered after it");
    EXPECT(fx.checks_sent == 2U && fx.last_check.envelope.request_id != first_request,
           "sent again under a new request");
    send_check_result(first_request, 1200);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_UNANSWERED && !check()->answer_known,
           "a late answer to the earlier request ignored");
    send_check_result(fx.last_check.envelope.request_id, 1200);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_ANSWERED, "answered again");
    end();
}

static void busy_check_retried(void)
{
    const furnace_hmi_program_draft_t d = draft_of(1200, 20, 0xFFU, 0U);

    begin_diagnostics("a check refused as QUEUE_FULL is sent again");
    (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
    advance(10U);
    send_rejected_command(fx.last_check.envelope.request_id, FURNACE_WIRE_MSG_PROGRAM_CHECK,
                          REJECT_QUEUE_FULL);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_PENDING, "still pending");
    keep_current(FURNACE_HMI_CLIENT_CHECK_BUSY_MS - 100U);
    EXPECT(fx.checks_sent == 1U, "not before the busy wait");
    keep_current(200U);
    EXPECT(fx.checks_sent == 2U, "sent again after it");
    end();
}

static void refused_check_not_sent_again(void)
{
    const furnace_hmi_program_draft_t d = draft_of(1200, 20, 0xFFU, 0U);

    begin_diagnostics("a refused check is not sent again until another draft");
    (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
    advance(10U);
    send_rejected_command(fx.last_check.envelope.request_id, FURNACE_WIRE_MSG_PROGRAM_CHECK,
                          REJECT_NOT_CONFIGURED);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_REFUSED &&
               check()->refusal == REJECT_NOT_CONFIGURED,
           "refused with its reason");
    keep_current(5000U);
    EXPECT(fx.checks_sent == 1U, "not sent again");
    (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
    advance(10U);
    EXPECT(fx.checks_sent == 2U && check()->state == FURNACE_HMI_PROGRAM_CHECK_PENDING,
           "a new draft is checked");
    end();
}

/* Review F1: a draft the codec cannot encode is refused here, never left in flight unsent. */
static void unsendable_draft_refused(void)
{
    furnace_hmi_program_draft_t d = draft_of(1200, 20, 0xFFU, 0U);

    begin_diagnostics("a draft that cannot be encoded is refused locally");
    d.stages[1].kind = 7U;
    (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
    keep_current(4000U);
    EXPECT(fx.checks_sent == 0U, "nothing sent");
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_REFUSED &&
               check()->refusal == FURNACE_HMI_PROGRAM_CHECK_UNSENDABLE,
           "refused as unsendable, not unanswered");
    d = draft_of(1200, 20, 0xFFU, 0U);
    (void)memcpy(d.name, "A\xC0\x80", sizeof("A\xC0\x80")); /* not strict UTF-8 */
    (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
    keep_current(400U);
    EXPECT(fx.checks_sent == 0U && check()->state == FURNACE_HMI_PROGRAM_CHECK_REFUSED,
           "a malformed name likewise");
    end();
}

/* Review F2, F3: a session or duplicate refusal is a wait, not a refusal, and not a resend per poll. */
static void session_refusal_waits(void)
{
    const furnace_hmi_program_draft_t d = draft_of(1200, 20, 0xFFU, 0U);
    const uint8_t reasons[] = {REJECT_STALE_SESSION, REJECT_DUPLICATE_REQUEST};

    for (size_t i = 0U; i < sizeof(reasons); i++) {
        begin_diagnostics(i == 0U ? "a session refusal waits" : "a duplicate refusal waits");
        (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
        advance(10U);
        send_rejected_command(fx.last_check.envelope.request_id, FURNACE_WIRE_MSG_PROGRAM_CHECK,
                              reasons[i]);
        keep_current(1000U);
        EXPECT(check()->state != FURNACE_HMI_PROGRAM_CHECK_REFUSED, "not refused");
        EXPECT(fx.checks_sent == 1U, "not sent again at once");
        end();
    }
}

/* Review F4: a controller that keeps refusing as QUEUE_FULL is not answering. */
static void persistent_busy_unanswered(void)
{
    const furnace_hmi_program_draft_t d = draft_of(1200, 20, 0xFFU, 0U);
    size_t answered = 0U;

    begin_diagnostics("a check kept QUEUE_FULL becomes unanswered");
    (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
    advance(10U);
    for (int i = 0; i < 40; i++) {
        if (fx.checks_sent > answered) {
            answered = fx.checks_sent;
            send_rejected_command(fx.last_check.envelope.request_id, FURNACE_WIRE_MSG_PROGRAM_CHECK,
                                  REJECT_QUEUE_FULL);
        }
        keep_current(100U);
    }
    EXPECT(answered >= 3U, "sent again after each wait");
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_UNANSWERED, "unanswered after the timeout");
    end();
}

/* An older draft's refusal while a newer one waits: the newer is sent at once, not refused. */
static void older_draft_refused_newer_sent(void)
{
    const furnace_hmi_program_draft_t a = draft_of(1000, 20, 0xFFU, 0U);
    const furnace_hmi_program_draft_t b = draft_of(1100, 20, 0xFFU, 0U);

    begin_diagnostics("an older draft refused while a newer one waits");
    (void)furnace_hmi_controller_client_check_program(&fx.client, &a);
    advance(10U);
    (void)furnace_hmi_controller_client_check_program(&fx.client, &b);
    send_rejected_command(fx.last_check.envelope.request_id, FURNACE_WIRE_MSG_PROGRAM_CHECK,
                          REJECT_NOT_CONFIGURED);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_PENDING, "the newer is still pending");
    EXPECT(fx.checks_sent == 2U && fx.last_check.stages[0].target == 1100, "the newer sent at once");
    end();
}

static void check_waits_for_a_current_link(void)
{
    const furnace_hmi_program_draft_t d = draft_of(1200, 20, 0xFFU, 0U);

    begin("a check waits for a current link");
    (void)furnace_hmi_controller_client_check_program(&fx.client, &d);
    advance(500U);
    EXPECT(fx.checks_sent == 0U && check()->state == FURNACE_HMI_PROGRAM_CHECK_PENDING,
           "nothing sent before the link is current");
    status_sequence = 10U;
    synchronize(SESSION_A, status_sequence);
    advance(10U);
    EXPECT(fx.checks_sent == 1U, "sent once current");
    end();
}

static void check_across_a_new_session(void)
{
    const furnace_hmi_program_draft_t d = draft_of(1200, 20, 0xFFU, 0U);
    uint32_t number;

    begin_diagnostics("a check across a new controller session");
    number = furnace_hmi_controller_client_check_program(&fx.client, &d);
    advance(10U);
    send_check_result(fx.last_check.envelope.request_id, 1200);
    EXPECT(check()->state == FURNACE_HMI_PROGRAM_CHECK_ANSWERED, "answered");
    send_hello_ack(HELLO_OK, SESSION_B);
    send_capabilities(0U, SESSION_B);
    advance(10U);
    EXPECT(!check()->answer_known && check()->asked == number &&
               check()->state == FURNACE_HMI_PROGRAM_CHECK_PENDING,
           "the old session's answer goes; the draft is checked again");
    status_sequence = 20U;
    send_status(status_sequence, 1234, FURNACE_HMI_CONTROLLER_MEASURED_VALID, SESSION_B);
    send_fault_list(obs()->snapshot_request_id, status_sequence, 0U, 0U, 0U);
    send_snapshot_end(obs()->snapshot_request_id, status_sequence, 3U, 5U);
    advance(10U);
    EXPECT(fx.checks_sent == 2U, "sent in the new session");
    end();
}

int controller_client_tests_run(void)
{
    failures = 0;
    check_answered();
    newest_draft_wins();
    unanswered_check_sent_again();
    busy_check_retried();
    refused_check_not_sent_again();
    unsendable_draft_refused();
    session_refusal_waits();
    persistent_busy_unanswered();
    older_draft_refused_newer_sent();
    check_waits_for_a_current_link();
    check_across_a_new_session();
    reads_asked_before_the_first_session();
    reads_in_flight_across_a_new_session();
    recording_read_on_request();
    recording_change_applied_and_refused();
    recording_result_held_over_an_older_read();
    unresolved_recording_change_reads_again();
    run_records_listed();
    run_records_unavailable_and_empty();
    run_records_listing_shifted();
    run_record_opened();
    run_trace_changed_between_pages();
    run_record_busy_lost_and_given_up();
    run_records_follow_the_link();
    run_record_not_found();
    history_ignores_stale_and_repeated();
    history_gives_up_an_unanswered_log();
    history_asked_while_silent();
    history_read_refused();
    health_reported();
    health_follows_the_link();
    stop_during_history();
    history_read_newest();
    history_busy_and_lost_pages();
    history_read_failed_keeps_what_came();
    history_kept_until_replaced();
    history_keeps_the_newest_of_a_growing_log();
    history_filtered_read();
    history_filtered_read_is_bounded();
    history_filter_change_while_reading();
    history_filter_start_and_range();
    history_filter_survives_a_new_session();
    names_are_checked();
    library_listed_and_read();
    library_paged();
    library_changed_between_pages();
    read_of_another_revision_restarts();
    damaged_programs_listed();
    library_unavailable();
    empty_library_is_current();
    library_too_large();
    library_updating_keeps_the_previous();
    lost_library_answer_asked_again();
    library_follows_the_link();
    program_save_accepted();
    program_save_rejected();
    program_save_refused_unless_encodable();
    library_change_waits_before_a_retry();
    program_delete();
    program_limits_reported();
    planning_reference_from_the_snapshot();
    planning_reference_changed();
    controller_clock();
    restart_furnace_command();
    settings_read_when_missing();
    unresolved_change_reads_settings();
    program_start_accepted();
    start_requires_current_intent();
    program_start_proposed_and_confirmed();
    proposal_invalidated();
    proposal_cancelled();
    proposal_follows_status();
    proposal_ends_with_the_session();
    late_proposal_is_shown();
    library_listed_after_a_change();
    unavailable_held_at_the_observed_revision();
    program_start_rejected();
    hello_ack_ends_an_ordinary_command();
    stop_kept_through_not_connected();
    stop_patience_while_silent();
    refusals_per_slot();
    refused_by_the_submitter();
    client_session_change_cause();
    result_of_another_kind_ignored();
    command_not_sent_unless_current();
    manual_start_accepted();
    run_command_rejected();
    result_of_another_request_ignored();
    busy_slot_refused_without_losing_the_pending();
    invalid_kind_refused();
    retried_under_the_same_request_id();
    no_answer_is_unresolved();
    duplicate_on_retry_is_unresolved();
    service_refusal();
    link_lost_ends_an_ordinary_command();
    list_revision_refresh();
    stop_survives_a_reconnect();
    hmi_restart_discards_pending_commands();
    session_change_unresolves_both();
    stop_unresolved_by_the_controller();
    stop_gives_up_after_its_attempts();
    fault_acknowledgement();
    fault_recovery();
    start_prepare();
    periodic_status_within_snapshot();
    lost_end_while_connected();
    lost_fault_page();
    missing_only_page();
    superseded_snapshot();
    events_during_first_snapshot();
    request_id_exhausted();
    absurd_intervals();
    rejections_send_hello();
    lost_hello_ack();
    duplicate_on_capabilities_request();
    older_periodic_status_recovers();
    hello_at_start();
    hello_retry();
    handshake_to_current();
    incompatible_version();
    operating_mode_updates();
    ramp_observation();
    hold_observation();
    silence_to_stale();
    reconnect_same_session();
    controller_restart();
    restart_with_repeated_session_id();
    restart_unresolves_request();
    older_status_ignored();
    status_of_other_session();
    event_gap_requests_snapshot();
    fault_event_refreshes_list();
    corrupt_and_garbage();
    heartbeat_when_idle();
    duplicate_on_first_request();
    rejected_request();
    sync_timeout_requests();
    fault_list_paged();
    client_messages_ignored();
    bounded_poll();
    stale_temperature_from_controller();
    clock_wrap();
    return failures;
}
