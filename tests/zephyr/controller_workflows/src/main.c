/* SPDX-License-Identifier: Apache-2.0 */

/*
 * SIMULATION ONLY (Phase 21 M21-5, M21-7a, M21-7c). The HMI's controller link, its link
 * thread, command mailbox and library copy included, against the real controller: the furnace
 * firmware's tests/sim/link_pty program, started by
 * tools/controller_workflow_check.py. Each workflow submits operator commands as
 * a screen does and checks the controller's results and status; faults are the
 * controller's own, from inputs changed through its scenario channel
 * (--scenario_port, firmware PR #53). Temperatures are the controller's
 * simulation, never furnace measurements. Not run by Twister: it needs the
 * controller.
 */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/ztest.h>

#include <nsi_host_trampolines.h>

#include <furnace_hmi/controller_command.h>
#include <furnace_hmi/controller_dashboard.h>
#include <furnace_hmi/controller_observation.h>

#include "cmdline.h"
#include "controller_link.h"
#include "soc.h"

/* Controller codes (controller interface). */
#define RUN_RUNNING 2U
#define RUN_PAUSED 3U
#define RUN_STOPPED 5U
#define RUN_FAULTED 6U
#define RUN_AWAITING_DECISION 7U
#define SESSION_PROGRAM 1U
#define SESSION_MANUAL 2U
#define MEASUREMENT_QUALIFIED 1U
#define STORE_READY 3U
#define FAULT_INHIBIT 6U
#define FAULT_PROTECTIVE_TRIP 7U
#define FAULT_LAG 10U
#define CLASS_PROTECTIVE_TRIP 4U
#define REJECT_NOT_PAUSED 12U
#define REJECT_RESUME_BLOCKED 13U
#define REJECT_FAULT_LATCHED 14U
#define REJECT_NOT_AWAITING_DECISION 15U
#define RECOVERY_PROTECTIVE_RESET_EXTERNAL 4U
#define RECOVERY_CONDITION_ACTIVE 2U
#define RECOVERY_DIAGNOSTICS_INVALID 6U
#define RECOVERY_RECOVERED 7U
#define REJECT_NOT_ACTIVE 11U

#define WAIT_MS 20000U
#define POLL_MS 20

static const char *scenario_port;
static int scenario_fd = -1;
static furnace_hmi_controller_observation_t obs;
static uint32_t seen;

static void add_options(void)
{
    static struct args_struct_t options[] = {
        {.option = "scenario_port",
         .name = "path",
         .type = 's',
         .dest = (void *)&scenario_port,
         .descript = "The controller's scenario pseudo-terminal (fault injection)"},
        ARG_TABLE_ENDMARKER,
    };

    native_add_command_line_opts(options);
}

NATIVE_TASK(add_options, PRE_BOOT_1, 1);

/* Take the newest observation, if one was published. */
static void refresh(void)
{
    (void)furnace_hmi_controller_link_take(&obs, &seen);
}

/* Wait until the condition holds on a published observation. */
static bool wait_until(bool (*holds)(void))
{
    const int64_t end = k_uptime_get() + WAIT_MS;

    while (k_uptime_get() < end) {
        refresh();
        if (holds()) {
            return true;
        }
        k_msleep(POLL_MS);
    }
    return false;
}

/* One scenario command to the controller, and its answer. */
static void scenario(const char *line)
{
    char reply[16] = {0};
    size_t n = 0U;
    const int64_t end = k_uptime_get() + WAIT_MS;

    zassert_true(scenario_fd >= 0, "no --scenario_port");
    zassert_equal(nsi_host_write(scenario_fd, line, strlen(line)), (long)strlen(line));
    zassert_equal(nsi_host_write(scenario_fd, "\n", 1U), 1L);
    while (n < sizeof(reply) - 1U) {
        char c;

        /* Non-blocking: nothing yet is -1, and the clock runs on while waiting. */
        if (nsi_host_read(scenario_fd, &c, 1U) != 1L) {
            zassert_true(k_uptime_get() < end, "no answer to scenario '%s'", line);
            k_msleep(POLL_MS);
            continue;
        }
        if (c == '\n') {
            break;
        }
        reply[n++] = c;
    }
    zassert_str_equal(reply, "ok", "scenario '%s' answered '%s'", line, reply);
    printk("workflow: scenario %s\n", line);
}

/*
 * Submit as a screen does, through the link thread's mailbox, and wait for the
 * outcome: the controller's result, or the client's local refusal.
 */
static furnace_hmi_command_outcome_t run(furnace_hmi_command_t command)
{
    const bool stop = furnace_hmi_command_is_stop(command.kind);
    const int64_t end = k_uptime_get() + WAIT_MS;
    uint32_t submission;

    command.start_generation = obs.start_generation;
    while ((submission = furnace_hmi_controller_link_submit(&command)) == 0U) {
        k_msleep(POLL_MS);
    }
    while (k_uptime_get() < end) {
        const furnace_hmi_command_outcome_t *o;
        const furnace_hmi_command_refusal_t *r;

        refresh();
        o = stop ? &obs.stop : &obs.command;
        r = stop ? &obs.stop_refusal : &obs.command_refusal;
        zassert_false(r->submission == submission, "refused before sending: %u", r->reason);
        if (o->submission == submission && o->state != FURNACE_HMI_COMMAND_PENDING) {
            printk("workflow: command %u -> state %u reason %u run %u attempts %u\n",
                   command.kind, o->state, o->reason, o->run_id, o->attempts);
            return *o;
        }
        k_msleep(POLL_MS);
    }
    zassert_unreachable("no outcome for command %u", command.kind);
    return (furnace_hmi_command_outcome_t){0};
}

static uint32_t awaited_stop;

static bool stop_answered(void)
{
    return obs.stop.submission == awaited_stop && obs.stop.state != FURNACE_HMI_COMMAND_PENDING;
}

static bool current_and_qualified(void)
{
    return obs.link == FURNACE_HMI_LINK_CONNECTED &&
           obs.availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT && obs.status_valid &&
           obs.measurement_state == MEASUREMENT_QUALIFIED;
}

static bool store_ready(void)
{
    return obs.store_readiness == STORE_READY;
}

static uint32_t expected_run;

static bool manual_running(void)
{
    return obs.run_state == RUN_RUNNING && obs.session_kind == SESSION_MANUAL &&
           obs.run_id == expected_run && obs.execution_active;
}

static bool paused(void)
{
    return obs.run_state == RUN_PAUSED && obs.run_id == expected_run;
}

static bool stopped(void)
{
    return obs.run_state == RUN_STOPPED && !obs.execution_active;
}

static bool faulted(void)
{
    return obs.run_state == RUN_FAULTED && obs.execution_active && !obs.navigation_permitted;
}

static bool not_executing(void)
{
    return !obs.execution_active;
}

static bool all_acknowledged(void)
{
    return obs.faults_valid && !obs.faults_outdated && obs.unacknowledged_faults == 0U;
}

static bool nothing_latched(void)
{
    return obs.latched_class == 0U;
}

/* Ready for a Start: current, qualified, the store written (Start readiness, rule 1 and 2). */
static void prepare(void)
{
    zassert_true(wait_until(current_and_qualified), "not current and qualified");
    zassert_equal(run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_START_PREPARE}).state,
                  FURNACE_HMI_COMMAND_ACCEPTED);
    zassert_true(wait_until(store_ready), "store readiness %u", obs.store_readiness);
}

/* As the screens start it: the controller's longest session (owner 2026-11-11, M21-5b). */
static uint32_t manual_start(void)
{
    zassert_true(obs.capabilities_valid && obs.manual_max_minutes > 0U, "no Manual maximum");
    const furnace_hmi_command_outcome_t o = run((furnace_hmi_command_t){
        .kind = FURNACE_HMI_COMMAND_MANUAL_START,
        .target_decicelsius = 600,
        .rate_decicelsius_per_min = 20,
        .session_minutes = obs.manual_max_minutes,
    });

    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "Manual Start: reason %u", o.reason);
    zassert_not_equal(o.run_id, 0U);
    expected_run = o.run_id;
    zassert_true(wait_until(manual_running), "not running: state %u", obs.run_state);
    return o.run_id;
}

static void stop(uint32_t run_id)
{
    const furnace_hmi_command_outcome_t o =
        run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_STOP, .run_id = run_id});

    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "Stop: reason %u", o.reason);
    zassert_true(wait_until(not_executing), "still executing after Stop");
}

/* Acknowledge every unacknowledged entry, as the operator does from the list. */
static void acknowledge_all(void)
{
    refresh();
    for (uint8_t i = 0U; i < obs.fault_count; i++) {
        const furnace_hmi_controller_fault_t f = obs.faults[i];

        if (!f.acknowledged) {
            zassert_equal(run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_FAULT_ACKNOWLEDGE,
                                                      .fault_id = f.fault_id,
                                                      .source = f.source})
                              .state,
                          FURNACE_HMI_COMMAND_ACCEPTED, "acknowledge fault %u", f.fault_id);
        }
    }
    zassert_true(wait_until(all_acknowledged), "unacknowledged %u", obs.unacknowledged_faults);
}

/*
 * Recover every latched entry, as the operator does from the list. Recovery
 * needs the measurement qualified again, so a refusal is tried again (each try
 * is a new operator action, never an automatic resend).
 */
static void recover_all(void)
{
    refresh();
    for (uint8_t i = 0U; i < obs.fault_count; i++) {
        const furnace_hmi_controller_fault_t f = obs.faults[i];
        furnace_hmi_command_outcome_t o;
        int tries = 0;

        if (!f.latched) {
            continue;
        }
        do {
            k_msleep(1000);
            o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_FAULT_RECOVERY,
                                            .fault_id = f.fault_id,
                                            .source = f.source});
            /* Only "not yet" is tried again: the condition, or a measurement not qualified. */
            zassert_true(o.state == FURNACE_HMI_COMMAND_ACCEPTED ||
                             (o.state == FURNACE_HMI_COMMAND_REJECTED &&
                              (o.reason == RECOVERY_CONDITION_ACTIVE ||
                               o.reason == RECOVERY_DIAGNOSTICS_INVALID)),
                         "recovery of %u: state %u reply %u", f.fault_id, o.state, o.reason);
        } while (o.state != FURNACE_HMI_COMMAND_ACCEPTED && ++tries < 15);
        zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "recovery of %u: found %u reply %u",
                      f.fault_id, o.fault_found, o.reason);
        zassert_equal(o.reason, RECOVERY_RECOVERED);
    }
    zassert_true(wait_until(nothing_latched), "still latched: class %u", obs.latched_class);
}

static void *setup(void)
{
    if (scenario_port != NULL) {
        scenario_fd = nsi_host_open(scenario_port, 2 /* O_RDWR */ | 04000 /* O_NONBLOCK */);
    }
    zassert_equal(furnace_hmi_controller_link_start(), 0);
    return NULL;
}

ZTEST_SUITE(controller_workflows, NULL, setup, NULL, NULL, NULL);

/* Manual: Start, retarget, length, Pause, Resume, Stop; a command on a stopped run is rejected. */
ZTEST(controller_workflows, test_a_manual_session)
{
    furnace_hmi_command_outcome_t o;
    uint32_t r;

    prepare();
    r = manual_start();
    o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_MANUAL_RETARGET,
                                    .run_id = r,
                                    .target_decicelsius = 500,
                                    .rate_decicelsius_per_min = 30});
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "retarget: reason %u", o.reason);
    o = run((furnace_hmi_command_t){
        .kind = FURNACE_HMI_COMMAND_MANUAL_SET_LENGTH, .run_id = r, .session_minutes = 90U});
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "length: reason %u", o.reason);
    o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_PAUSE, .run_id = r});
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "Pause: reason %u", o.reason);
    zassert_true(wait_until(paused), "not paused: state %u", obs.run_state);
    o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_RESUME, .run_id = r});
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "Resume: reason %u", o.reason);
    zassert_true(wait_until(manual_running), "not running after Resume");
    stop(r);
    zassert_true(wait_until(stopped), "not stopped: state %u", obs.run_state);
    o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_RESUME, .run_id = r});
    zassert_true(o.state == FURNACE_HMI_COMMAND_REJECTED && o.reason == REJECT_NOT_PAUSED,
                 "Resume after Stop: state %u reason %u", o.state, o.reason);
}

/*
 * Start, then Stop before the link thread took either (the test thread runs
 * above it): the Start is dropped and reported, the Stop sent; nothing runs
 * (review F2: a Stop is never overtaken by an earlier command).
 */
ZTEST(controller_workflows, test_ab_stop_supersedes_an_unsent_start)
{
    const furnace_hmi_command_t start = {
        .kind = FURNACE_HMI_COMMAND_MANUAL_START,
        .target_decicelsius = 600,
        .rate_decicelsius_per_min = 20,
        .session_minutes = 60U,
    };
    const furnace_hmi_command_t stop_command = {.kind = FURNACE_HMI_COMMAND_STOP};
    uint32_t start_submission;
    uint32_t stop_submission;

    prepare();
    start_submission = furnace_hmi_controller_link_submit(&start);
    stop_submission = furnace_hmi_controller_link_submit(&stop_command);
    zassert_true(start_submission != 0U && stop_submission != 0U);
    awaited_stop = stop_submission;
    zassert_true(wait_until(stop_answered), "no Stop outcome");
    zassert_true(obs.stop.state == FURNACE_HMI_COMMAND_REJECTED &&
                     obs.stop.reason == REJECT_NOT_ACTIVE,
                 "Stop with nothing running: state %u reason %u", obs.stop.state, obs.stop.reason);
    zassert_true(obs.command_refusal.submission == start_submission &&
                     obs.command_refusal.reason == FURNACE_HMI_COMMAND_LOCAL_SUPERSEDED_BY_STOP,
                 "the Start was not dropped: refusal %u", obs.command_refusal.reason);
    k_msleep(1000);
    refresh();
    zassert_false(obs.execution_active, "something runs");
    zassert_false(obs.command.submission == start_submission, "the Start was sent");
}

/* ---- the library and the program Start (M21-7a) ------------------------------------------ */

static furnace_hmi_controller_library_t lib;
static uint32_t lib_seen;
static uint8_t wanted_count;

static bool library_listed(void)
{
    (void)furnace_hmi_controller_link_take_library(&lib, &lib_seen);
    return lib.state == FURNACE_HMI_LIBRARY_CURRENT && !lib.updating && lib.count == wanted_count;
}

static const furnace_hmi_controller_program_t *program_named(const char *name)
{
    for (uint8_t i = 0U; i < lib.count; i++) {
        if (strcmp(lib.programs[i].name, name) == 0) {
            return &lib.programs[i];
        }
    }
    return NULL;
}

static bool program_running(void)
{
    return obs.run_state == RUN_RUNNING && obs.session_kind == SESSION_PROGRAM &&
           obs.run_id == expected_run && obs.execution_active;
}

/*
 * The controller's delivered fixture programs are listed and read; a program is
 * saved, appears, is deleted and goes; a delivered program starts (through its
 * proposal when the controller asks for one) and is stopped.
 */
ZTEST(controller_workflows, test_aa_library_and_program_start)
{
    furnace_hmi_command_t save = {.kind = FURNACE_HMI_COMMAND_PROGRAM_SAVE, .stage_count = 2U};
    const furnace_hmi_controller_program_t *p;
    furnace_hmi_command_outcome_t o;
    uint32_t saved_id;

    wanted_count = 3U;
    zassert_true(wait_until(library_listed), "library state %u count %u", lib.state, lib.count);
    zassert_not_null(program_named("Sim cure 120"), "a delivered program is missing");
    printk("workflow: library revision %u with %u programs\n", lib.library_revision, lib.count);

    (void)memcpy(save.name, "HMI check 60", sizeof("HMI check 60"));
    save.stages[0] = (furnace_hmi_controller_stage_t){.kind = FURNACE_HMI_CONTROLLER_STAGE_HEATING,
                                                      .target_decicelsius = 600,
                                                      .rate_decicelsius_per_min = 20};
    save.stages[1] = (furnace_hmi_controller_stage_t){.kind = FURNACE_HMI_CONTROLLER_STAGE_HOLD,
                                                      .duration_minutes = 10U};
    o = run(save);
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "save: state %u result %u error %u/%u/%u",
                  o.state, o.reason, o.error_reason, o.error_field, o.error_stage);
    zassert_true(o.program_id != 0U && o.program_revision == 1U, "the new program's identity");
    saved_id = o.program_id;
    wanted_count = 4U;
    zassert_true(wait_until(library_listed), "the saved program is not listed: count %u", lib.count);
    p = program_named("HMI check 60");
    zassert_not_null(p);
    zassert_true(p->program_id == saved_id && p->stage_count == 2U &&
                     p->stages[0].target_decicelsius == 600 && p->stages[1].duration_minutes == 10U,
                 "the saved program as read back");

    o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_PROGRAM_DELETE,
                                    .program_id = p->program_id,
                                    .program_revision = p->program_revision});
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "delete: result %u", o.reason);
    wanted_count = 3U;
    zassert_true(wait_until(library_listed), "the deleted program is listed: count %u", lib.count);
    zassert_is_null(program_named("HMI check 60"));

    p = program_named("Sim cure 120");
    zassert_not_null(p);
    prepare();
    o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_PROGRAM_START,
                                    .program_id = p->program_id,
                                    .program_revision = p->program_revision});
    if (o.state == FURNACE_HMI_COMMAND_PROPOSED) {
        const furnace_hmi_controller_start_proposal_t proposal = obs.start_proposal;

        zassert_equal(proposal.state, FURNACE_HMI_PROPOSAL_OPEN);
        printk("workflow: proposal %u revision %u stage %u acknowledgement %u estimate %u\n",
               proposal.transaction_id, proposal.proposal_revision, proposal.proposed_stage,
               proposal.duration_ack_required ? 1U : 0U, proposal.remaining_curing_s);
        o = run((furnace_hmi_command_t){
            .kind = FURNACE_HMI_COMMAND_START_CONFIRM,
            .transaction_id = proposal.transaction_id,
            .proposal_revision = proposal.proposal_revision,
            .program_id = proposal.program_id,
            .program_revision = proposal.program_revision,
            .proposed_stage = proposal.proposed_stage,
            .accepted_duration_s = proposal.duration_ack_required ? proposal.remaining_curing_s : 0U,
        });
    }
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "program Start: state %u reason %u",
                  o.state, o.reason);
    expected_run = o.run_id;
    zassert_true(wait_until(program_running), "the program does not run: state %u kind %u",
                 obs.run_state, obs.session_kind);
    zassert_equal(obs.program_id, p->program_id, "another program runs");
    stop(o.run_id);
}

/*
 * A measurement-loss pause (SENS-10, WI-E13): the run pauses with no heating
 * requested, nothing latched, and the operator-assistance time counting.
 */
static bool measurement_pause(void)
{
    return paused() && !obs.heating_requested && obs.assistance_remaining_s > 0U &&
           obs.latched_class == 0U;
}

/*
 * A sensor fault during a Manual session (SENS-10, WI-E13): the controller
 * pauses the run first and counts the operator-assistance time. Resume is
 * refused while the measurement is lost and accepted once it is qualified
 * again (START-17). The latch when the time runs out (5 min in the link
 * simulation's fixture) is covered by the firmware's host tests, not here.
 */
ZTEST(controller_workflows, test_b_sensor_fault_and_recovery)
{
    furnace_hmi_command_outcome_t o;
    uint32_t r;

    prepare();
    r = manual_start();
    scenario("sensor not_finite");
    zassert_true(wait_until(measurement_pause),
                 "no measurement-loss pause: state %u heating %u assistance %u latched %u",
                 obs.run_state, obs.heating_requested, obs.assistance_remaining_s,
                 obs.latched_class);
    o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_RESUME, .run_id = r});
    zassert_true(o.state == FURNACE_HMI_COMMAND_REJECTED && o.reason == REJECT_RESUME_BLOCKED,
                 "Resume with the measurement lost: state %u reason %u", o.state, o.reason);
    scenario("sensor measurement");
    /* The operator resumes once the measurement is qualified again (a new action each time). */
    for (int tries = 0; tries < 10; tries++) {
        k_msleep(500);
        o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_RESUME, .run_id = r});
        if (o.state == FURNACE_HMI_COMMAND_ACCEPTED) {
            break;
        }
        zassert_true(o.state == FURNACE_HMI_COMMAND_REJECTED && o.reason == REJECT_RESUME_BLOCKED,
                     "Resume after the measurement returned: state %u reason %u", o.state,
                     o.reason);
    }
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "Resume after the loss: %u", o.reason);
    zassert_true(wait_until(manual_running), "not running after Resume");
    stop(r);
    acknowledge_all();
    recover_all();
}

static bool inhibit_fault(void)
{
    return (obs.inhibit_ids & (1U << FAULT_INHIBIT)) != 0U;
}

static bool interlock_pause(void)
{
    return inhibit_fault() && paused() && !obs.navigation_permitted && obs.latched_class == 0U;
}

static bool protective_trip(void)
{
    return (obs.inhibit_ids & (1U << FAULT_PROTECTIVE_TRIP)) != 0U &&
           obs.latched_class == CLASS_PROTECTIVE_TRIP && faulted();
}

static furnace_hmi_command_outcome_t run_command(furnace_hmi_command_kind_t kind, uint32_t run_id)
{
    return run((furnace_hmi_command_t){.kind = kind, .run_id = run_id});
}

/*
 * An interlock during a Manual session: the controller pauses the run with a
 * recoverable INHIBIT fault, nothing latched. Resume is blocked while it is
 * active and accepted once it clears; Continue belongs to a decision, which an
 * interlock does not ask for.
 */
ZTEST(controller_workflows, test_c_interlock)
{
    furnace_hmi_command_outcome_t o;
    uint32_t r;

    prepare();
    r = manual_start();
    scenario("interlock on");
    zassert_true(wait_until(interlock_pause), "state %u inhibit %x latched %u", obs.run_state,
                 obs.inhibit_ids, obs.latched_class);
    o = run_command(FURNACE_HMI_COMMAND_RESUME, r);
    zassert_true(o.state == FURNACE_HMI_COMMAND_REJECTED && o.reason == REJECT_RESUME_BLOCKED,
                 "Resume during the interlock: state %u reason %u", o.state, o.reason);
    o = run_command(FURNACE_HMI_COMMAND_CONTINUE, r);
    zassert_true(o.state == FURNACE_HMI_COMMAND_REJECTED &&
                     o.reason == REJECT_NOT_AWAITING_DECISION,
                 "Continue without a decision: state %u reason %u", o.state, o.reason);
    scenario("interlock off");
    /* The operator resumes once the condition is clear (a new action each time). */
    for (int tries = 0; tries < 10; tries++) {
        k_msleep(500);
        o = run_command(FURNACE_HMI_COMMAND_RESUME, r);
        if (o.state == FURNACE_HMI_COMMAND_ACCEPTED) {
            break;
        }
        /* Only a blocked Resume is tried again, as a new operator action. */
        zassert_true(o.state == FURNACE_HMI_COMMAND_REJECTED && o.reason == REJECT_RESUME_BLOCKED,
                     "Resume after the interlock: state %u reason %u", o.state, o.reason);
    }
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "Resume after the interlock: %u",
                  o.reason);
    zassert_true(wait_until(manual_running), "not running after Resume");
    stop(r);
    acknowledge_all();
    recover_all();
}

static bool awaiting_decision(void)
{
    return obs.run_state == RUN_AWAITING_DECISION && obs.decision_remaining_s > 0U;
}

static bool continued(void)
{
    return obs.run_state == RUN_RUNNING;
}

/*
 * A quality decision (M21-5c): the reading 30 °C below a Manual ramp raises LAG,
 * which the simulated controller's fixture policy makes continuable (firmware
 * scenario `offset`, HMI-DECISION-TRIGGER). The controller awaits a decision with
 * a countdown; Continue is accepted and the session runs again.
 */
ZTEST(controller_workflows, test_cc_quality_decision)
{
    furnace_hmi_command_outcome_t o;
    uint32_t r;

    prepare();
    r = manual_start();
    scenario("offset -300");
    zassert_true(wait_until(awaiting_decision), "state %u continuable %x", obs.run_state,
                 obs.continuable_ids);
    zassert_true((obs.continuable_ids & (1U << FAULT_LAG)) != 0U, "LAG not continuable: %x",
                 obs.continuable_ids);
    o = run_command(FURNACE_HMI_COMMAND_CONTINUE, r);
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "Continue: state %u reason %u", o.state,
                  o.reason);
    zassert_true(wait_until(continued), "not running after Continue: state %u", obs.run_state);
    scenario("offset 0");
    stop(r);
    acknowledge_all();
    recover_all();
}

/*
 * A protective trip during a Manual session: the run is faulted with a latched
 * protective trip; Pause is refused, Stop accepted. Recovery is refused as
 * PROTECTIVE_RESET_EXTERNAL during the trip and after it: a protective trip is
 * reset outside software (controller interface). Last, because the latch stays
 * for this controller session.
 */
ZTEST(controller_workflows, test_d_protective_trip)
{
    furnace_hmi_command_outcome_t o;
    uint32_t r;

    prepare();
    r = manual_start();
    scenario("protection on");
    zassert_true(wait_until(protective_trip), "state %u inhibit %x latched %u", obs.run_state,
                 obs.inhibit_ids, obs.latched_class);
    o = run_command(FURNACE_HMI_COMMAND_PAUSE, r);
    zassert_true(o.state == FURNACE_HMI_COMMAND_REJECTED && o.reason == REJECT_FAULT_LATCHED,
                 "Pause during the trip: state %u reason %u", o.state, o.reason);
    stop(r);
    acknowledge_all();
    for (int phase = 0; phase < 2; phase++) {
        if (phase == 1) {
            scenario("protection off");
            k_msleep(1000);
        }
        o = run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_FAULT_RECOVERY,
                                        .fault_id = FAULT_PROTECTIVE_TRIP,
                                        .source = 0U});
        zassert_true(o.state == FURNACE_HMI_COMMAND_REJECTED && o.fault_found &&
                         o.reason == RECOVERY_PROTECTIVE_RESET_EXTERNAL,
                     "recovery %s the trip: state %u reply %u", phase ? "after" : "during",
                     o.state, o.reason);
    }
    refresh();
    zassert_equal(obs.latched_class, CLASS_PROTECTIVE_TRIP, "the trip's latch stays");
}

/* ---- health and history (M21-7c) --------------------------------------------------------- */

#define EVENT_RUN 11U
#define EVENT_FAULT 12U
#define EVENT_BOOT 30U
#define RUN_STARTED 1U
#define LOG_CRITICAL 1U
#define LOG_GENERAL 2U
/* The simulated controller writes its general log at most once a minute (ADR-0017 fixture). */
#define GENERAL_LOG_WAIT_MS 75000

static furnace_hmi_controller_health_t health;
static furnace_hmi_controller_history_t history;
static furnace_hmi_controller_recording_t recording;
static uint32_t diagnostics_seen;

static void take_diagnostics(void)
{
    (void)furnace_hmi_controller_link_take_diagnostics(&health, &history, &recording, &diagnostics_seen);
}

static bool health_reported(void)
{
    take_diagnostics();
    return health.valid && health.current;
}

static bool history_read(void)
{
    take_diagnostics();
    return history.state == FURNACE_HMI_HISTORY_READ && !history.reading;
}

static bool history_has(uint8_t log, uint16_t event_id, bool run_start)
{
    for (uint16_t i = 0U; i < history.count; i++) {
        const furnace_hmi_controller_history_entry_t *e = &history.entries[i];

        if (e->log == log && e->event_id == event_id &&
            (!run_start || (e->param_count > 0U && e->param_values[0] == RUN_STARTED))) {
            return true;
        }
    }
    return false;
}

/*
 * The controller's health reaches the HMI by itself; its history, read on request,
 * holds this controller's start, the faults of the workflows before and their runs.
 */
ZTEST(controller_workflows, test_e_device_log_and_health)
{
    const int64_t end = k_uptime_get() + GENERAL_LOG_WAIT_MS;
    bool run_seen = false;

    zassert_true(wait_until(health_reported), "no current health report");
    zassert_true(health.subsystem_count > 0U, "no subsystems");
    zassert_false(health.uart_available, "a pseudo-terminal has no controller UART data");
    printk("workflow: health overall %u, %u subsystems, boot %u, uptime %u s, faults %u/%u/%u\n",
           health.overall, health.subsystem_count, health.boot_count,
           (unsigned int)(health.uptime_ms / 1000U), health.faults_active, health.faults_latched,
           health.faults_unacknowledged);
    {
        /* WI-H13-c2: the dashboard's measurement, storage and link from the controller's STATUS. */
        furnace_hmi_controller_conditions_t c;

        refresh();
        furnace_hmi_controller_conditions(&obs, &c);
        printk("workflow: conditions measurement %u, storage %u, logs %u, store %u, protocol %u.%u, "
               "dropped %u, ignored %u, gaps %u\n",
               c.measurement_state, c.storage, c.log_persistent ? 1U : 0U, c.store_readiness, c.protocol_major,
               c.protocol_minor, (unsigned int)c.frames_dropped, (unsigned int)c.frames_ignored,
               (unsigned int)c.event_gaps);
        zassert_true(c.status_known && c.link == FURNACE_HMI_STATE_AVAILABILITY_CURRENT, "no current status");
        zassert_true(c.measurement_state >= 1U && c.measurement_state <= 6U, "measurement %u is not a SENS-08 state",
                     c.measurement_state);
        zassert_true(c.protocol_known && c.protocol_major == 0U && c.protocol_minor == 20U, "protocol %u.%u",
                     c.protocol_major, c.protocol_minor);
        zassert_true(c.storage == 1U && c.log_persistent, "the simulated store: storage %u, logs %u", c.storage,
                     c.log_persistent ? 1U : 0U);
    }
    do {
        furnace_hmi_controller_link_read_history(NULL);
        k_msleep(500);
        zassert_true(wait_until(history_read), "the history is not read");
        run_seen = history_has(LOG_GENERAL, EVENT_RUN, true);
        if (!run_seen) {
            k_msleep(5000); /* the general log is not written yet */
        }
    } while (!run_seen && k_uptime_get() < end);
    printk("workflow: history %u entries, logs %u/%u/%u\n", history.count, history.logs[0].state,
           history.logs[1].state, history.logs[2].state);
    zassert_true(history_has(LOG_CRITICAL, EVENT_BOOT, false), "no controller start in the log");
    zassert_true(history_has(LOG_CRITICAL, EVENT_FAULT, false), "no fault in the log");
    zassert_true(run_seen, "no run start in the general log");
}

/* M21-7d: the controller's program limits and its planning reference, read and changed. */
static bool settings_known(void)
{
    return obs.capabilities_valid && obs.settings_valid;
}

static furnace_hmi_command_outcome_t change_reference(int32_t decicelsius)
{
    return run((furnace_hmi_command_t){
        .kind = FURNACE_HMI_COMMAND_SETTING_CHANGE, .setting = 1U, .setting_value = decicelsius});
}

ZTEST(controller_workflows, test_f_limits_and_planning_reference)
{
    zassert_true(wait_until(not_executing), "execution still active");
    zassert_true(wait_until(settings_known), "no capabilities or settings");
    printk("workflow: limits stages %u kinds 0x%x target %d..%d rate %d..%d curing %u reference %d (%d..%d) "
           "state %u\n",
           obs.max_stages, (unsigned int)obs.stage_kinds, obs.target_min_decicelsius,
           obs.target_max_decicelsius, obs.rate_min_decicelsius_per_min, obs.rate_max_decicelsius_per_min,
           obs.curing_max_minutes, obs.planning_reference_decicelsius,
           obs.planning_reference_min_decicelsius, obs.planning_reference_max_decicelsius, obs.settings_state);
    zassert_true(obs.configured && obs.max_stages > 0U && obs.target_min_decicelsius <= obs.target_max_decicelsius &&
                     obs.rate_min_decicelsius_per_min >= 1 && obs.curing_max_minutes > 0U,
                 "the controller's limits are reported");
    zassert_true(obs.planning_reference_min_decicelsius <= obs.planning_reference_decicelsius &&
                     obs.planning_reference_decicelsius <= obs.planning_reference_max_decicelsius,
                 "the reference lies within its range");

    const int32_t before = obs.planning_reference_decicelsius;
    const int32_t wanted = before == obs.planning_reference_max_decicelsius ? before - 1 : before + 1;
    furnace_hmi_command_outcome_t o = change_reference(wanted);

    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "APPLIED expected: reason %u", o.reason);
    zassert_equal(o.setting_value, wanted);
    refresh();
    zassert_equal(obs.planning_reference_decicelsius, wanted, "the value in effect is the reference");

    o = change_reference(obs.planning_reference_max_decicelsius + 1);
    zassert_equal(o.state, FURNACE_HMI_COMMAND_REJECTED);
    zassert_equal(o.reason, 1U, "OUT_OF_RANGE expected: %u", o.reason);
    zassert_equal(o.setting_value, wanted, "the value in effect stays");

    zassert_equal(change_reference(before).state, FURNACE_HMI_COMMAND_ACCEPTED, "restored");
}

/* M21-7e: a time the controller accepts (2026-11-23T12:00:00Z). */
#define WORKFLOW_CLOCK_MS 1795435200000LL

static bool clock_reported(void)
{
    return obs.clock_valid;
}

static bool clock_shows_the_time_set(void)
{
    return obs.clock_valid && obs.wall_state != FURNACE_HMI_WALL_UNKNOWN && obs.wall_ms >= WORKFLOW_CLOCK_MS;
}

static bool clock_has_advanced(void)
{
    return obs.clock_valid && obs.wall_ms >= WORKFLOW_CLOCK_MS + 1000;
}

static furnace_hmi_command_outcome_t set_clock(int64_t wall_ms)
{
    return run((furnace_hmi_command_t){.kind = FURNACE_HMI_COMMAND_CLOCK_SET, .clock_wall_ms = wall_ms});
}

/*
 * The controller's clock (M21-7e): read from STATUS; a time outside the controller's range is
 * refused and changes nothing; a time set is the clock in effect, shown by later statuses and
 * advancing with the controller's time.
 */
ZTEST(controller_workflows, test_g_controller_clock)
{
    zassert_true(wait_until(not_executing), "execution still active");
    zassert_true(wait_until(clock_reported), "no clock in STATUS");
    printk("workflow: clock state %u at %lld\n", obs.wall_state, (long long)obs.wall_ms);
    const uint8_t before = obs.wall_state;

    furnace_hmi_command_outcome_t o = set_clock(0);
    zassert_equal(o.state, FURNACE_HMI_COMMAND_REJECTED);
    zassert_equal(o.reason, FURNACE_HMI_CLOCK_RESULT_OUT_OF_RANGE, "OUT_OF_RANGE expected: %u", o.reason);
    zassert_equal(o.clock_state, before, "a refusal changes nothing");

    /* The range's edges, both inclusive (review): just outside is refused, the edges are set. */
    o = set_clock(FURNACE_HMI_CLOCK_MIN_MS - 1);
    zassert_equal(o.reason, FURNACE_HMI_CLOCK_RESULT_OUT_OF_RANGE, "before 2025: %u", o.reason);
    o = set_clock(FURNACE_HMI_CLOCK_MAX_MS + 1);
    zassert_equal(o.reason, FURNACE_HMI_CLOCK_RESULT_OUT_OF_RANGE, "after 2099: %u", o.reason);
    zassert_equal(set_clock(FURNACE_HMI_CLOCK_MAX_MS).state, FURNACE_HMI_COMMAND_ACCEPTED, "the last time");
    zassert_equal(set_clock(FURNACE_HMI_CLOCK_MIN_MS).state, FURNACE_HMI_COMMAND_ACCEPTED, "the first time");

    o = set_clock(WORKFLOW_CLOCK_MS);
    zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "APPLIED expected: reason %u", o.reason);
    zassert_true(o.clock_state == FURNACE_HMI_WALL_VALID || o.clock_state == FURNACE_HMI_WALL_ADJUSTED,
                 "the clock in effect is set");
    zassert_true(o.clock_wall_ms >= WORKFLOW_CLOCK_MS && o.clock_wall_ms < WORKFLOW_CLOCK_MS + 2000,
                 "the clock in effect is the time set");
    zassert_true(wait_until(clock_shows_the_time_set), "STATUS does not show the time set");
    zassert_true(wait_until(clock_has_advanced), "the controller's clock does not advance");
}

/*
 * WI-H13: the controller's recording settings, read on request, and a change. The simulated
 * controller marks no stream operator-adjustable, so the change is refused ENGINEERING_ONLY
 * with the settings in effect unchanged (controller interface, Recording configuration).
 */
static bool recording_read(void)
{
    take_diagnostics();
    return recording.valid && !recording.reading;
}

ZTEST(controller_workflows, test_h_recording_settings)
{
    zassert_true(wait_until(not_executing), "execution still active");
    furnace_hmi_controller_link_read_recording();
    zassert_true(wait_until(recording_read), "the recording settings are not read: valid %u reading %u retries %u",
                 recording.valid, recording.reading, (unsigned int)recording.retries);
    printk("workflow: recording %u streams; first %u on %u every %u ms (%u..%u) adjustable %u\n",
           recording.count, recording.streams[0].stream, recording.streams[0].enabled,
           (unsigned int)recording.streams[0].interval_ms, (unsigned int)recording.streams[0].min_ms,
           (unsigned int)recording.streams[0].max_ms, recording.streams[0].operator_adjustable);
    /* Furnace WI-J12-b (wire 0.18 amendment): the trace, health, then the five DIAG-08 streams in order. */
    zassert_equal(recording.count, 7U, "TRACE, HEALTH and the DIAG-08 streams");
    for (uint8_t i = 0U; i < 7U; ++i) {
        zassert_equal(recording.streams[i].stream, (uint8_t)(i + 1U), "stream at %u", i);
    }
    zassert_equal(recording.streams[6].stream, FURNACE_HMI_RECORDING_STREAM_RUNTIME_STATS);
    zassert_true(recording.streams[0].min_ms <= recording.streams[0].interval_ms &&
                     recording.streams[0].interval_ms <= recording.streams[0].max_ms,
                 "the interval lies within its bounds");

    const furnace_hmi_controller_recording_stream_t before = recording.streams[0];
    const furnace_hmi_command_outcome_t o = run((furnace_hmi_command_t){
        .kind = FURNACE_HMI_COMMAND_RECORDING_CHANGE, .recording_stream = before.stream,
        .recording_enabled = !before.enabled, .recording_interval_ms = before.interval_ms});

    if (before.operator_adjustable) {
        zassert_equal(o.state, FURNACE_HMI_COMMAND_ACCEPTED, "APPLIED expected: %u", o.reason);
    } else {
        zassert_equal(o.state, FURNACE_HMI_COMMAND_REJECTED);
        zassert_equal(o.reason, FURNACE_HMI_RECORDING_RESULT_ENGINEERING_ONLY, "ENGINEERING_ONLY expected: %u",
                      o.reason);
        zassert_equal(o.recording_enabled, before.enabled, "a refusal changes nothing");
        zassert_equal(o.recording_interval_ms, before.interval_ms, "a refusal changes nothing");
    }
    zassert_equal(o.recording_stream, before.stream, "the result names the stream");
}

/*
 * WI-H13: a Manual session's run record, listed and opened through the HMI's link (the
 * controller interface's Run records). The simulated controller keeps run records in its plan.
 */
#define RUN_SESSION_MANUAL 2U

static furnace_hmi_controller_run_records_t records;
static furnace_hmi_controller_run_record_t record;
static uint32_t run_records_seen;

static void take_run_records(void)
{
    (void)furnace_hmi_controller_link_take_run_records(&records, &record, &run_records_seen);
}

static bool run_records_listed(void)
{
    take_run_records();
    return records.state != FURNACE_HMI_RUN_READ_NONE && !records.reading;
}

static bool run_record_opened(void)
{
    take_run_records();
    return record.state != FURNACE_HMI_RUN_READ_NONE && !record.reading;
}

/*
 * WI-H13-b2: a Manual session's run record is listed and opened. Named to run
 * before test_d (Ztest runs the tests by name): it starts a session, which the
 * protective trip's latch refuses for the rest of the controller session.
 */
ZTEST(controller_workflows, test_cd_run_records)
{
    uint32_t r;

    prepare();
    r = manual_start();
    k_msleep(1500);
    stop(r);
    furnace_hmi_controller_link_read_run_records();
    zassert_true(wait_until(run_records_listed), "the run records are not listed");
    printk("workflow: run records %u of %u, state %u; newest sequence %u run %u kind %u outcome %u stages %u "
           "trace %u every %u ms\n",
           records.count, records.stored, records.state, (unsigned int)records.summaries[0].sequence,
           (unsigned int)records.summaries[0].run_id, records.summaries[0].session_kind,
           records.summaries[0].outcome, records.summaries[0].stage_count, records.summaries[0].trace_count,
           (unsigned int)records.summaries[0].trace_interval_ms);
    zassert_equal(records.state, FURNACE_HMI_RUN_READ_DONE, "listing state %u", records.state);
    zassert_true(records.count >= 1U && records.count <= records.stored, "listed %u of %u", records.count,
                 records.stored);
    zassert_equal(records.summaries[0].run_id, r, "the newest record is this session");
    zassert_equal(records.summaries[0].session_kind, RUN_SESSION_MANUAL);
    for (uint8_t i = 1U; i < records.count; i++) {
        zassert_true(records.summaries[i].sequence < records.summaries[i - 1U].sequence, "newest first");
    }

    furnace_hmi_controller_link_open_run_record(records.summaries[0].sequence);
    zassert_true(wait_until(run_record_opened), "the record is not read");
    printk("workflow: record %u state %u, %u stages, trace %u points every %u ms\n",
           (unsigned int)record.summary.sequence, record.state, record.stage_count, record.trace_count,
           (unsigned int)record.trace_interval_ms);
    zassert_equal(record.state, FURNACE_HMI_RUN_READ_DONE, "record state %u", record.state);
    zassert_equal(record.summary.sequence, records.summaries[0].sequence, "the record asked for");
    zassert_true(record.stage_count >= 1U, "a Manual session has its stage");
    zassert_true(record.trace_interval_ms > 0U, "the trace has an interval");
}

/* WI-H13-c: the controller searches the history by severity, controller start and monotonic range. */
static furnace_hmi_history_filter_t asked_filter;

static bool filtered_history_read(void)
{
    take_diagnostics();
    return history.state == FURNACE_HMI_HISTORY_READ && !history.reading &&
           history.filter.min_severity == asked_filter.min_severity && history.filter.boot_id == asked_filter.boot_id &&
           history.filter.from_ms == asked_filter.from_ms && history.filter.to_ms == asked_filter.to_ms;
}

static void read_filtered(furnace_hmi_history_filter_t filter)
{
    asked_filter = filter;
    furnace_hmi_controller_link_read_history(&filter);
    zassert_true(wait_until(filtered_history_read), "the filtered history is not read");
    for (uint8_t log = 0U; log < FURNACE_HMI_CONTROLLER_HISTORY_LOGS; log++) {
        zassert_true(history.logs[log].state == FURNACE_HMI_HISTORY_LOG_READ ||
                         history.logs[log].state == FURNACE_HMI_HISTORY_LOG_UNAVAILABLE,
                     "log %u state %u: the controller refused the filter", log + 1U, history.logs[log].state);
    }
}

ZTEST(controller_workflows, test_j_filtered_history)
{
    const int64_t end = k_uptime_get() + GENERAL_LOG_WAIT_MS;
    uint16_t whole;

    zassert_true(wait_until(health_reported), "no current health report");
    /* Pages hold only stored entries: right after a start the boot record may not be written yet. */
    do {
        read_filtered((furnace_hmi_history_filter_t){0});
        if (!history_has(LOG_CRITICAL, EVENT_BOOT, false)) {
            k_msleep(2000);
        }
    } while (!history_has(LOG_CRITICAL, EVENT_BOOT, false) && k_uptime_get() < end);
    whole = history.count;
    zassert_true(history_has(LOG_CRITICAL, EVENT_BOOT, false), "no controller start in the whole history");

    read_filtered((furnace_hmi_history_filter_t){.min_severity = 2U});
    printk("workflow: filtered history: %u of %u entries error or above\n", history.count, whole);
    zassert_true(history.count <= whole, "more entries than the whole history");
    for (uint16_t i = 0U; i < history.count; i++) {
        zassert_true(history.entries[i].severity >= 2U, "entry %u severity %u", i, history.entries[i].severity);
    }

    read_filtered((furnace_hmi_history_filter_t){.boot_id = health.boot_count});
    printk("workflow: filtered history: %u entries of start %u\n", history.count, (unsigned int)health.boot_count);
    zassert_true(history.count > 0U, "this start has no entries");
    zassert_true(history_has(LOG_CRITICAL, EVENT_BOOT, false), "this start's boot record is missing");
    for (uint16_t i = 0U; i < history.count; i++) {
        zassert_equal(history.entries[i].boot_id, health.boot_count, "entry %u of another start", i);
    }

    /* The boot record is at the start of this start: a range from 0 to 1 min holds it, later ones not. */
    read_filtered((furnace_hmi_history_filter_t){.boot_id = health.boot_count, .from_ms = 0U, .to_ms = 60000U});
    printk("workflow: filtered history: %u entries in the first minute\n", history.count);
    zassert_true(history_has(LOG_CRITICAL, EVENT_BOOT, false), "the boot record is not in the first minute");
    for (uint16_t i = 0U; i < history.count; i++) {
        zassert_true(history.entries[i].mono_ms <= 60000U, "entry %u at %u ms", i,
                     (unsigned int)history.entries[i].mono_ms);
    }
}

/*
 * WI-A06: the editor's draft checked by the controller through the HMI's link (PROGRAM_CHECK):
 * the plan and estimate from the controller's planning reference, a rate filled for a wanted
 * duration, and the first error as Save would report it. Nothing is stored.
 */
static furnace_hmi_program_check_t check;
static uint32_t check_draft;
static uint32_t check_seen;
static uint32_t check_handed;

static bool check_answered(void)
{
    (void)furnace_hmi_controller_link_take_program_check(&check, &check_draft, &check_seen);
    return check_draft == check_handed && check.state == FURNACE_HMI_PROGRAM_CHECK_ANSWERED &&
           check.answer_known && check.answer.number == check.asked;
}

static void check_program(const furnace_hmi_program_draft_t *draft)
{
    check_handed = furnace_hmi_controller_link_check_program(draft);
    zassert_true(wait_until(check_answered), "no answer to the check: draft %u of %u, state %u",
                 (unsigned int)check_draft, (unsigned int)check_handed, check.state);
    printk("workflow: check %u valid %u error %u/%u/%u reference %d estimate %u plan %u fill %u from %d "
           "options %u\n",
           (unsigned int)check.answer.number, check.answer.valid, check.answer.error_reason,
           check.answer.error_field, check.answer.error_stage, check.answer.planning_reference_decicelsius,
           (unsigned int)check.answer.curing_estimate_s, check.answer.plan_count, check.answer.fill_result,
           check.answer.fill_from_decicelsius, check.answer.fill_option_count);
}

ZTEST(controller_workflows, test_k_program_check)
{
    furnace_hmi_program_draft_t draft = {.stage_count = 2U, .fill_stage = FURNACE_HMI_PROGRAM_CHECK_NO_FILL};
    int32_t reference;
    int32_t target;
    uint32_t library_revision;

    zassert_true(wait_until(settings_known), "no capabilities or settings");
    reference = obs.planning_reference_decicelsius;
    library_revision = obs.library_revision;
    /* 30.0 °C above the reference at 2.0 °C/min (15 min), then 30 min: within every fixture's limits. */
    target = reference + 300;
    zassert_true(target <= obs.target_max_decicelsius && obs.rate_min_decicelsius_per_min <= 20 &&
                     obs.rate_max_decicelsius_per_min >= 20,
                 "the draft lies within the limits");
    (void)memcpy(draft.name, "Workflow check", sizeof("Workflow check"));
    draft.stages[0] = (furnace_hmi_program_check_stage_t){
        .kind = FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING, .target_decicelsius = target, .rate_decicelsius_per_min = 20};
    draft.stages[1] = (furnace_hmi_program_check_stage_t){.kind = FURNACE_HMI_PROGRAM_CHECK_STAGE_HOLD,
                                                           .duration_minutes = 30U};
    check_program(&draft);
    zassert_true(check.answer.valid, "valid: error %u/%u", check.answer.error_reason, check.answer.error_field);
    zassert_equal(check.answer.planning_reference_decicelsius, reference, "planned from the reference");
    zassert_equal(check.answer.plan_count, 2U);
    zassert_equal(check.answer.plan[0].end_s, 900U, "15 min ramp");
    zassert_equal(check.answer.plan[0].end_decicelsius, target);
    zassert_equal(check.answer.plan[1].end_s, 2700U, "then 30 min");
    zassert_equal(check.answer.plan[1].end_decicelsius, target, "a Hold keeps the target");
    zassert_equal(check.answer.curing_estimate_s, 2700U, "the estimate is the plan's end");
    zassert_equal(check.answer.fill_result, FURNACE_HMI_PROGRAM_FILL_NOT_ASKED);

    /* A duration instead of a rate: 30.0 °C in 100 min is 0.3 °C/min exactly, if the limits allow it. */
    draft.stages[0].rate_decicelsius_per_min = 0;
    draft.fill_stage = 0U;
    draft.fill_minutes = 100U; /* 0.3 °C/min */
    check_program(&draft);
    zassert_equal(check.answer.fill_from_decicelsius, reference, "the first ramp starts at the reference");
    if (obs.rate_min_decicelsius_per_min <= 3) {
        zassert_equal(check.answer.fill_result, FURNACE_HMI_PROGRAM_FILL_EXACT, "EXACT: %u", check.answer.fill_result);
        zassert_equal(check.answer.fill_option_count, 1U);
        zassert_equal(check.answer.fill_options[0].rate_decicelsius_per_min, 3);
        zassert_equal(check.answer.fill_options[0].stage_s, 6000U);
    }
    zassert_false(check.answer.valid, "rate 0 is still the draft's error");
    zassert_equal(check.answer.error_field, FURNACE_HMI_PROGRAM_FIELD_RATE);
    zassert_equal(check.answer.plan_count, 0U, "rate 0 cannot be planned");

    /* The first error as Save reports it: a second Heating stage not above the first. */
    draft.fill_stage = FURNACE_HMI_PROGRAM_CHECK_NO_FILL;
    draft.stages[0].rate_decicelsius_per_min = 20;
    draft.stages[1] = (furnace_hmi_program_check_stage_t){
        .kind = FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING, .target_decicelsius = target, .rate_decicelsius_per_min = 20};
    check_program(&draft);
    zassert_false(check.answer.valid);
    zassert_equal(check.answer.error_reason, FURNACE_HMI_PROGRAM_REASON_NOT_INCREASING);
    zassert_equal(check.answer.error_field, FURNACE_HMI_PROGRAM_FIELD_TARGET);
    zassert_equal(check.answer.error_stage, 1U);
    zassert_equal(check.answer.plan_count, 2U, "the preview follows the edit");
    refresh();
    zassert_equal(obs.library_revision, library_revision, "nothing is stored");
}
