/* SPDX-License-Identifier: Apache-2.0 */

/*
 * The reading of the controller's run records (WI-H13; controller interface "Run records"). A
 * listing asks for each stored record's summary by index, newest first; an opened record's stages
 * and trace are asked for by its sequence, page by page. The controller answers one run-record
 * read at a time, so the client never has two in flight.
 *
 * Consistency: a session that starts during a listing shifts the indexes, and a full trace merges
 * its points and doubles its interval; either is seen in the answers and that part is read again
 * from its start, a bounded number of times.
 */

#include <stddef.h>
#include <string.h>

#include <furnace_hmi/controller_client.h>

#include "controller_run_records.h"

#define STEP_IDLE 0U
#define STEP_LIST 1U
#define STEP_STAGES 2U
#define STEP_TRACE 3U

/* RUN_RECORD, RUN_STAGES and RUN_TRACE results (controller interface). */
#define RUN_OK 0U
#define RUN_NOT_FOUND 1U
#define RUN_UNAVAILABLE 2U
#define RUN_BUSY 3U

static bool elapsed(uint32_t now, uint32_t since, uint32_t interval)
{
    return (uint32_t)(now - since) >= interval;
}

static void saturating_increment(uint32_t *counter)
{
    if (*counter != UINT32_MAX) {
        (*counter)++;
    }
}

static void changed(furnace_hmi_controller_run_reader_t *r)
{
    r->generation++;
}

void furnace_hmi_run_records_init(furnace_hmi_controller_run_reader_t *r)
{
    (void)memset(r, 0, sizeof(*r));
}

void furnace_hmi_run_records_discard(furnace_hmi_controller_run_reader_t *r)
{
    const uint32_t retries = r->records.retries;
    const uint32_t generation = r->generation;
    /*
     * A listing asked for, or in progress, is listed again in the new session. An opened record
     * is not: it was chosen from the listing that goes.
     */
    const bool list_wanted = r->list_wanted || r->step == STEP_LIST;

    furnace_hmi_run_records_init(r);
    r->records.retries = retries;
    r->list_wanted = list_wanted;
    r->generation = generation + 1U;
}

void furnace_hmi_run_records_request_list(furnace_hmi_controller_run_reader_t *r)
{
    if (r->step != STEP_LIST) {
        r->list_wanted = true;
    }
}

bool furnace_hmi_run_records_request_open(furnace_hmi_controller_run_reader_t *r, uint32_t sequence)
{
    for (uint8_t i = 0U; i < r->records.count; i++) {
        if (r->records.summaries[i].sequence == sequence) {
            r->open_summary = r->records.summaries[i];
            r->open_wanted = true; /* a newer choice replaces one not yet begun */
            return true;
        }
    }
    return false;
}

/* ---- starting and ending ------------------------------------------------------------------ */

static void begin_part(furnace_hmi_controller_run_reader_t *r, uint8_t step)
{
    r->step = step;
    r->restarts = 0U;
    r->attempts = 0U;
    r->wait_busy = false;
    r->ready = true;
    changed(r);
}

static void start_list(furnace_hmi_controller_run_reader_t *r)
{
    r->list_wanted = false;
    (void)memset(&r->listing, 0, sizeof(r->listing));
    r->index = 0U;
    r->records.reading = true;
    begin_part(r, STEP_LIST);
}

static void start_open(furnace_hmi_controller_run_reader_t *r)
{
    r->open_wanted = false;
    (void)memset(&r->record, 0, sizeof(r->record));
    r->record.summary = r->open_summary;
    r->record.reading = true;
    r->next_stage = 0U;
    r->next_point = 0U;
    begin_part(r, STEP_STAGES);
}

/* The listing read ends: what came replaces the listing, with how it ended. */
static void finish_list(furnace_hmi_controller_run_reader_t *r, uint8_t state)
{
    const uint32_t retries = r->records.retries;

    r->records = r->listing;
    r->records.retries = retries;
    r->records.state = state;
    r->records.reading = false;
    r->records.interrupted = false;
    r->step = STEP_IDLE;
    changed(r);
}

static void finish_open(furnace_hmi_controller_run_reader_t *r, uint8_t state)
{
    r->record.state = state;
    r->record.reading = false;
    r->record.interrupted = false;
    r->step = STEP_IDLE;
    changed(r);
}

static void finish(furnace_hmi_controller_run_reader_t *r, uint8_t state)
{
    if (r->step == STEP_LIST) {
        finish_list(r, state);
    } else {
        finish_open(r, state);
    }
}

/* The part read so far is inconsistent: read it again from its start, a bounded number of times. */
static bool restart_part(furnace_hmi_controller_run_reader_t *r)
{
    saturating_increment(&r->records.retries);
    changed(r);
    if (++r->restarts > FURNACE_HMI_CLIENT_RUN_READ_RESTARTS) {
        finish(r, FURNACE_HMI_RUN_READ_FAILED);
        return false;
    }
    r->ready = true;
    return true;
}

/* A read stopped by the link: what was shown stays, marked interrupted. */
static void stop(furnace_hmi_controller_run_reader_t *r)
{
    if (r->step == STEP_IDLE) {
        return;
    }
    if (r->step == STEP_LIST) {
        r->records.reading = false;
        r->records.interrupted = true;
    } else {
        r->record.reading = false;
        r->record.interrupted = true;
    }
    r->step = STEP_IDLE;
    changed(r);
}

/* ---- the client's calls ------------------------------------------------------------------- */

static void request(const furnace_hmi_controller_run_reader_t *r, struct furnace_wire_message *out)
{
    if (r->step == STEP_LIST) {
        out->type = FURNACE_WIRE_MSG_RUN_RECORD_REQUEST;
        out->u.run_record_request.index = r->index;
    } else if (r->step == STEP_STAGES) {
        out->type = FURNACE_WIRE_MSG_RUN_STAGES_REQUEST;
        out->u.run_stages_request.sequence = r->record.summary.sequence;
        out->u.run_stages_request.first_stage = r->next_stage;
    } else {
        out->type = FURNACE_WIRE_MSG_RUN_TRACE_REQUEST;
        out->u.run_trace_request.sequence = r->record.summary.sequence;
        out->u.run_trace_request.first_point = r->next_point;
    }
}

bool furnace_hmi_run_records_due(furnace_hmi_controller_run_reader_t *r, uint32_t now_ms,
                                 bool connected, struct furnace_wire_message *out)
{
    if (!connected) {
        stop(r);
        return false;
    }
    if (r->step == STEP_IDLE) {
        if (r->list_wanted) {
            start_list(r);
        } else if (r->open_wanted) {
            start_open(r);
        } else {
            return false;
        }
    } else if (!r->ready) {
        if (!elapsed(now_ms, r->sent_ms,
                     r->wait_busy ? FURNACE_HMI_CLIENT_HISTORY_BUSY_MS
                                  : FURNACE_HMI_CLIENT_HISTORY_TIMEOUT_MS)) {
            return false;
        }
        saturating_increment(&r->records.retries);
        changed(r);
        if (++r->attempts >= FURNACE_HMI_CLIENT_HISTORY_ATTEMPTS) {
            /* Never answered, or always BUSY: given up; the next read waits for the next poll. */
            finish(r, FURNACE_HMI_RUN_READ_FAILED);
            return false;
        }
    }
    (void)memset(out, 0, sizeof(*out));
    request(r, out);
    return true;
}

void furnace_hmi_run_records_sent(furnace_hmi_controller_run_reader_t *r, uint32_t request_id,
                                  uint32_t now_ms)
{
    r->request_id = request_id;
    r->sent_ms = now_ms;
    r->wait_busy = false;
    r->ready = false;
}

/* True when this answer is the one awaited; BUSY is taken here (asked again after a wait). */
static bool awaited(furnace_hmi_controller_run_reader_t *r, uint8_t step, uint32_t request_id,
                    uint8_t result)
{
    if (r->step != step || r->ready || r->wait_busy || request_id != r->request_id) {
        return false; /* superseded, or not ours */
    }
    if (result == RUN_BUSY) {
        r->wait_busy = true;
        return false;
    }
    r->attempts = 0U;
    return true;
}

static uint8_t failure_state(uint8_t result)
{
    switch (result) {
    case RUN_NOT_FOUND:
        return FURNACE_HMI_RUN_READ_NOT_FOUND;
    case RUN_UNAVAILABLE:
        return FURNACE_HMI_RUN_READ_UNAVAILABLE;
    default:
        return FURNACE_HMI_RUN_READ_FAILED; /* READ_FAILED, or a result this client does not know */
    }
}

static void take_summary(furnace_hmi_controller_run_summary_t *s, const struct furnace_wire_run_record *m)
{
    (void)memset(s, 0, sizeof(*s));
    s->sequence = m->sequence;
    s->state = m->state;
    s->run_id = m->run_id;
    s->session_kind = m->session_kind;
    s->program_id = m->program_id;
    s->program_revision = m->program_revision;
    (void)memcpy(s->program_name, m->program_name, sizeof(s->program_name) - 1U);
    s->program_name[sizeof(s->program_name) - 1U] = '\0';
    s->starting_stage = m->starting_stage;
    s->stage_count = m->stage_count;
    s->stage_index = m->stage_index;
    s->start_temperature = m->start_temperature;
    s->start_boot = m->start_boot;
    s->update_boot = m->update_boot;
    s->start_wall_known = m->start_wall_known;
    s->start_wall_ms = m->start_wall_ms;
    s->update_wall_known = m->update_wall_known;
    s->update_wall_ms = m->update_wall_ms;
    s->run_elapsed_ms = m->run_elapsed_ms;
    s->running_ms = m->running_ms;
    s->paused_ms = m->paused_ms;
    s->accepted_ms = m->accepted_ms;
    s->outcome = m->outcome;
    s->termination = m->termination;
    s->review_flags = m->review_flags;
    s->pause_reasons = m->pause_reasons;
    s->cooling = m->cooling;
    s->cooling_interrupted = m->cooling_interrupted;
    s->cooling_ms = m->cooling_ms;
    s->trace_interval_ms = m->trace_interval_ms;
    s->trace_count = m->trace_count;
}

void furnace_hmi_run_records_on_record(furnace_hmi_controller_run_reader_t *r,
                                       const struct furnace_wire_run_record *m)
{
    furnace_hmi_controller_run_records_t *l = &r->listing;
    uint8_t wanted;

    if (!awaited(r, STEP_LIST, m->request_id, m->result)) {
        return;
    }
    if (m->result == RUN_NOT_FOUND && r->index == 0U) {
        finish_list(r, FURNACE_HMI_RUN_READ_DONE); /* nothing stored */
        return;
    }
    if (m->result == RUN_NOT_FOUND) {
        /* Fewer records than at the start of the listing. */
        if (restart_part(r)) {
            r->index = 0U;
            l->count = 0U;
        }
        return;
    }
    if (m->result != RUN_OK) {
        finish_list(r, failure_state(m->result));
        return;
    }
    if (r->index == 0U) {
        l->stored = m->records;
    } else if (m->records != l->stored ||
               m->sequence >= l->summaries[r->index - 1U].sequence) {
        /* A session started meanwhile: the indexes shifted. */
        if (restart_part(r)) {
            r->index = 0U;
            l->count = 0U;
        }
        return;
    }
    take_summary(&l->summaries[r->index], m);
    l->count = ++r->index;
    wanted = (l->stored < FURNACE_HMI_CONTROLLER_RUN_RECORDS) ? l->stored
                                                               : FURNACE_HMI_CONTROLLER_RUN_RECORDS;
    if (r->index >= wanted) {
        finish_list(r, FURNACE_HMI_RUN_READ_DONE);
        return;
    }
    r->ready = true;
}

static void take_stage(furnace_hmi_controller_run_stage_t *s, const struct furnace_wire_run_stage *w)
{
    s->result = w->result;
    s->kind = w->kind;
    s->entered_ms = w->entered_ms;
    s->finished_ms = w->finished_ms;
    s->nominal_ms = w->nominal_ms;
    s->origin = w->origin;
    s->target = w->target;
    s->entry = w->entry;
    s->credited_ms = w->credited_ms;
    s->interrupted_ms = w->interrupted_ms;
    s->interruption_count = w->interruption_count;
    s->excursion_ms = w->excursion_ms;
    s->paused_ms = w->paused_ms;
    s->holdback_ms = w->holdback_ms;
    s->holdback_count = w->holdback_count;
    s->max_lag = w->max_lag;
    s->max_overshoot = w->max_overshoot;
    s->max_deviation = w->max_deviation;
    s->approach_end_ms = w->approach_end_ms;
    s->undershoot_ms = w->undershoot_ms;
    s->decision_wait_ms = w->decision_wait_ms;
    s->decision_count = w->decision_count;
}

void furnace_hmi_run_records_on_stages(furnace_hmi_controller_run_reader_t *r,
                                       const struct furnace_wire_run_stages *m)
{
    furnace_hmi_controller_run_record_t *rec = &r->record;
    uint8_t count = m->stage_count;

    if (m->sequence != rec->summary.sequence || m->first_stage != r->next_stage ||
        !awaited(r, STEP_STAGES, m->request_id, m->result)) {
        return;
    }
    if (m->result != RUN_OK) {
        finish_open(r, failure_state(m->result));
        return;
    }
    if (count > FURNACE_HMI_CONTROLLER_RUN_STAGES) {
        count = FURNACE_HMI_CONTROLLER_RUN_STAGES;
    }
    rec->stage_count = count;
    for (uint8_t i = 0U; i < m->stages_count && i < FURNACE_HMI_CONTROLLER_RUN_STAGES_PAGE; i++) {
        const uint8_t at = (uint8_t)(m->first_stage + i);

        if (at < count) {
            take_stage(&rec->stages[at], &m->stages[i]);
        }
    }
    r->next_stage = (uint8_t)(m->first_stage + m->stages_count);
    if (m->stages_count == 0U || r->next_stage >= count) {
        r->step = STEP_TRACE;
        r->restarts = 0U;
        r->next_point = 0U;
    }
    r->ready = true;
    changed(r);
}

void furnace_hmi_run_records_on_trace(furnace_hmi_controller_run_reader_t *r,
                                      const struct furnace_wire_run_trace *m)
{
    furnace_hmi_controller_run_record_t *rec = &r->record;
    uint16_t count = m->count;

    if (m->sequence != rec->summary.sequence || m->first_point != r->next_point ||
        !awaited(r, STEP_TRACE, m->request_id, m->result)) {
        return;
    }
    if (m->result != RUN_OK) {
        finish_open(r, failure_state(m->result));
        return;
    }
    if (count > FURNACE_HMI_CONTROLLER_TRACE_POINTS) {
        count = FURNACE_HMI_CONTROLLER_TRACE_POINTS;
    }
    if (m->first_point == 0U) {
        rec->trace_interval_ms = m->interval_ms;
        rec->trace_count = count;
    } else if (m->interval_ms != rec->trace_interval_ms || count != rec->trace_count) {
        /* The trace merged its points (or grew) between pages: read again from its start. */
        if (restart_part(r)) {
            r->next_point = 0U;
        }
        return;
    }
    for (uint8_t i = 0U; i < m->points_count && i < FURNACE_HMI_CONTROLLER_RUN_TRACE_PAGE; i++) {
        const uint16_t at = (uint16_t)(m->first_point + i);

        if (at < count) {
            rec->trace[at].low = m->points[i].low;
            rec->trace[at].high = m->points[i].high;
            rec->trace[at].setpoint = m->points[i].setpoint;
        }
    }
    r->next_point = (uint16_t)(m->first_point + m->points_count);
    if (m->points_count == 0U || r->next_point >= count) {
        finish_open(r, FURNACE_HMI_RUN_READ_DONE);
        return;
    }
    r->ready = true;
    changed(r);
}

bool furnace_hmi_run_records_on_rejected(const furnace_hmi_controller_run_reader_t *r,
                                         uint32_t request_id)
{
    return request_id != 0U && r->step != STEP_IDLE && request_id == r->request_id;
}
