/* SPDX-License-Identifier: Apache-2.0 */

/*
 * The checks of the editor's unsaved drafts (WI-A06; controller interface "Editing helpers").
 * The controller computes a check on arrival and holds one answer at a time (a second check
 * meanwhile is QUEUE_FULL), so the client has one in flight. A draft asked for meanwhile replaces
 * any waiting one: only the newest is of use to the editor, which shows the older answer as stale
 * until the newest is answered (owner 2026-12-02: keep editing, mark stale).
 *
 * An answer is taken only for the request in flight. Without one in time the check is UNANSWERED
 * and the newest draft is sent again under a new request, so the preview returns once the
 * controller answers again; the time counts from the newest draft's first sending, so a controller
 * that keeps refusing for lack of room is not answering either. A refusal that says the controller
 * cannot check it (MALFORMED, an older controller's UNSUPPORTED_MESSAGE, NOT_CONFIGURED) ends the
 * draft as REFUSED. Any other refusal is a wait: QUEUE_FULL a short one, a session or duplicate
 * refusal (the client reopens its session) the timeout, so nothing is sent at every poll (review
 * F2, F3). A draft the wire refuses is never sent and is REFUSED as unsendable (review F1).
 */

#include <string.h>

#include <furnace_hmi/controller_client.h>

#include "controller_program_check.h"

/* COMMAND_REJECTED reasons (controller interface). */
#define REJECT_QUEUE_FULL 5U
#define REJECT_MALFORMED 6U
#define REJECT_UNSUPPORTED_MESSAGE 7U
#define REJECT_NOT_CONFIGURED 8U

static bool elapsed(uint32_t now, uint32_t since, uint32_t interval)
{
    return (uint32_t)(now - since) >= interval;
}

static void changed(furnace_hmi_controller_checker_t *k)
{
    k->generation++;
}

static void set_state(furnace_hmi_controller_checker_t *k, furnace_hmi_program_check_state_t state)
{
    if (k->check.state != (uint8_t)state) {
        k->check.state = (uint8_t)state;
        changed(k);
    }
}

void furnace_hmi_program_check_discard(furnace_hmi_controller_checker_t *k)
{
    k->in_flight = false;
    k->wait_busy = false;
    k->first_sent = false;
    k->check.answer_known = false;
    (void)memset(&k->check.answer, 0, sizeof(k->check.answer));
    if (k->check.asked != 0U) {
        /* The draft is checked again by the new controller session, which may answer otherwise. */
        k->wanted = true;
        k->check.refusal = 0U;
        k->check.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_PENDING;
    }
    changed(k);
}

uint32_t furnace_hmi_program_check_request(furnace_hmi_controller_checker_t *k,
                                           const furnace_hmi_program_draft_t *draft)
{
    k->check.asked++;
    if (k->check.asked == 0U) {
        k->check.asked = 1U; /* 0 is "none asked" */
    }
    k->draft = *draft;
    k->draft.name[FURNACE_HMI_PROGRAM_CHECK_NAME_CAPACITY] = '\0';
    if (k->draft.stage_count > FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES) {
        k->draft.stage_count = FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES;
    }
    k->wanted = true;
    k->first_sent = false;
    k->check.refusal = 0U;
    k->check.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_PENDING;
    changed(k);
    return k->check.asked;
}

static void build(const furnace_hmi_controller_checker_t *k, struct furnace_wire_message *out)
{
    struct furnace_wire_program_check *m = &out->u.program_check;

    (void)memset(out, 0, sizeof(*out));
    out->type = FURNACE_WIRE_MSG_PROGRAM_CHECK;
    m->fill_stage = k->draft.fill_stage;
    m->fill_minutes = k->draft.fill_minutes;
    (void)memcpy(m->name, k->draft.name, sizeof(m->name));
    m->stages_count = k->draft.stage_count;
    /*
     * The controller's layout: a Heating stage has no duration, any other kind no target or rate
     * (the codec refuses anything else). A kind other than these, or a name that is not strict
     * UTF-8, cannot be encoded: the client refuses such a draft as unsendable.
     */
    for (uint8_t i = 0U; i < k->draft.stage_count; i++) {
        const furnace_hmi_program_check_stage_t *s = &k->draft.stages[i];
        const bool heating = (s->kind == FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING);

        m->stages[i].kind = s->kind;
        m->stages[i].target = heating ? s->target_decicelsius : 0;
        m->stages[i].rate = heating ? s->rate_decicelsius_per_min : 0;
        m->stages[i].duration_minutes = heating ? 0U : s->duration_minutes;
    }
}

bool furnace_hmi_program_check_due(furnace_hmi_controller_checker_t *k, uint32_t now_ms,
                                   bool connected, struct furnace_wire_message *out)
{
    if (!connected) {
        /* No answer can come over a link that is not current: the newest is sent once it is. */
        if (k->in_flight) {
            k->in_flight = false;
            k->wanted = true;
        }
        k->wait_busy = false;
        return false;
    }
    /* The newest draft sent this long ago without its answer: the controller is not answering. */
    if (k->check.state == (uint8_t)FURNACE_HMI_PROGRAM_CHECK_PENDING && k->first_sent &&
        elapsed(now_ms, k->first_sent_ms, FURNACE_HMI_CLIENT_CHECK_TIMEOUT_MS)) {
        set_state(k, FURNACE_HMI_PROGRAM_CHECK_UNANSWERED);
    }
    if (k->in_flight) {
        if (!elapsed(now_ms, k->sent_ms, FURNACE_HMI_CLIENT_CHECK_TIMEOUT_MS)) {
            return false;
        }
        k->in_flight = false;
        if (k->in_flight_number == k->check.asked) {
            set_state(k, FURNACE_HMI_PROGRAM_CHECK_UNANSWERED);
            k->wanted = true; /* asked again, so the preview returns once the controller answers */
        }
    }
    if (k->wait_busy) {
        if (!elapsed(now_ms, k->busy_since_ms, k->wait_ms)) {
            return false;
        }
        k->wait_busy = false;
    }
    if (!k->wanted) {
        return false;
    }
    build(k, out);
    return true;
}

void furnace_hmi_program_check_sent(furnace_hmi_controller_checker_t *k, uint32_t request_id,
                                    uint32_t now_ms)
{
    k->wanted = false;
    k->in_flight = true;
    k->in_flight_number = k->check.asked;
    k->request_id = request_id;
    k->sent_ms = now_ms;
    if (!k->first_sent) {
        k->first_sent = true;
        k->first_sent_ms = now_ms;
    }
}

void furnace_hmi_program_check_unsendable(furnace_hmi_controller_checker_t *k)
{
    k->wanted = false;
    k->check.refusal = FURNACE_HMI_PROGRAM_CHECK_UNSENDABLE;
    k->check.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_REFUSED;
    changed(k);
}

void furnace_hmi_program_check_on_result(furnace_hmi_controller_checker_t *k,
                                         const struct furnace_wire_program_check_result *r)
{
    furnace_hmi_program_check_answer_t *a = &k->check.answer;
    const uint8_t options = (r->fill_options_count <= 2U) ? r->fill_options_count : 2U;
    const uint8_t points = (r->plan_count <= FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES)
                               ? r->plan_count
                               : (uint8_t)FURNACE_HMI_PROGRAM_CHECK_MAX_STAGES;

    if (!k->in_flight || r->request_id != k->request_id) {
        return; /* not this client's check in flight (a late or another client's answer) */
    }
    k->in_flight = false;
    (void)memset(a, 0, sizeof(*a));
    a->number = k->in_flight_number;
    a->valid = (r->result == 0U);
    a->error_reason = r->error_reason;
    a->error_field = r->error_field;
    a->error_stage = r->error_stage;
    a->planning_reference_decicelsius = r->planning_reference;
    a->curing_estimate_s = r->curing_estimate_s;
    a->exceeds_recommended = r->exceeds_recommended;
    a->above_maximum = r->above_maximum;
    a->fill_result = r->fill_result;
    a->fill_from_decicelsius = r->fill_from;
    a->fill_option_count = options;
    for (uint8_t i = 0U; i < options; i++) {
        a->fill_options[i].rate_decicelsius_per_min = r->fill_options[i].rate;
        a->fill_options[i].stage_s = r->fill_options[i].stage_s;
    }
    a->plan_count = points;
    for (uint8_t i = 0U; i < points; i++) {
        a->plan[i].end_s = r->plan[i].end_s;
        a->plan[i].end_decicelsius = r->plan[i].end_temperature;
    }
    k->check.answer_known = true;
    if (a->number == k->check.asked) {
        k->check.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED;
    }
    changed(k);
}

bool furnace_hmi_program_check_on_rejected(furnace_hmi_controller_checker_t *k,
                                           uint32_t request_id, uint8_t reason, uint32_t now_ms)
{
    if (!k->in_flight || request_id != k->request_id) {
        return false;
    }
    k->in_flight = false;
    if (k->in_flight_number != k->check.asked) {
        return true; /* a newer draft waits; it is sent at once */
    }
    if (reason == REJECT_MALFORMED || reason == REJECT_UNSUPPORTED_MESSAGE ||
        reason == REJECT_NOT_CONFIGURED) {
        k->check.refusal = reason;
        set_state(k, FURNACE_HMI_PROGRAM_CHECK_REFUSED);
    } else {
        k->wanted = true;
        k->wait_busy = true;
        k->busy_since_ms = now_ms;
        k->wait_ms = (reason == REJECT_QUEUE_FULL) ? FURNACE_HMI_CLIENT_CHECK_BUSY_MS
                                                   : FURNACE_HMI_CLIENT_CHECK_TIMEOUT_MS;
    }
    changed(k);
    return true;
}
