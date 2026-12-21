/* SPDX-License-Identifier: Apache-2.0 */

/*
 * SIMULATION ONLY (Phase 21 M21-8, WI-H07). The M3 operator workflows through
 * the HMI's own screens: an operator's taps on the shared operator screens,
 * the application's GUI pass (gui_host.c), its command mapping and controller
 * link, against the real controller, the furnace firmware's tests/sim/link_pty
 * program started by tools/controller_workflow_check.py --suite operator.
 *
 * Each step taps what an operator taps, found by what it shows, then waits for
 * what the controller reports and checks what the screens show. Pages are
 * reached through the screens' own navigation, which the navigation rail
 * calls. Faults are the controller's own, from inputs changed through its
 * scenario channel; link loss is the runner's relay holding the bytes
 * (--relay_port). Temperatures are the controller's simulation, never furnace
 * measurements. Not run by Twister: it needs the controller.
 */

#include <stdio.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/ztest.h>

#include <nsi_host_trampolines.h>

#include <furnace_hmi/screen_probe.h>
#include <furnace_hmi/ui_strings.h>
#include <lvgl.h>

#include "cmdline.h"
#include "controller_link.h"
#include "gui_host.h"
#include "soc.h"

/* Controller codes (controller interface). */
#define RUN_RUNNING 2U
#define RUN_PAUSED 3U
#define RUN_FAULTED 6U
#define RUN_AWAITING_DECISION 7U
#define SESSION_PROGRAM 1U
#define SESSION_MANUAL 2U
#define MEASUREMENT_QUALIFIED 1U
#define COOLING_ACTIVE 1U
#define CLASS_PROTECTIVE_TRIP 4U

#define WAIT_MS 30000U
#define PASS_MS 10

static const char *scenario_port;
static const char *relay_port;
static int scenario_fd = -1;
static int relay_fd = -1;
/* The screens and what they show; the GUI context's state, as in the application. */
static furnace_hmi_gui_host_t host;

#define OBS (host.observation)
#define SCREENS (host.screens)

static void add_options(void)
{
    static struct args_struct_t options[] = {
        {.option = "scenario_port",
         .name = "path",
         .type = 's',
         .dest = (void *)&scenario_port,
         .descript = "The controller's scenario pseudo-terminal (fault injection)"},
        {.option = "relay_port",
         .name = "path",
         .type = 's',
         .dest = (void *)&relay_port,
         .descript = "The runner's relay control (hold and release the link)"},
        ARG_TABLE_ENDMARKER,
    };

    native_add_command_line_opts(options);
}

NATIVE_TASK(add_options, PRE_BOOT_1, 1);

/* ---- The GUI context ---- */

/* WI-H15. SIMULATION ONLY. An independent one-shot timer consumes the
 * completion reports for one test window. No product timeout or reset.
 */
#define GUI_DONE BIT(0)
#define APP_DONE BIT(1)
#define LINK_DONE BIT(2)
#define ALL_DONE (GUI_DONE | APP_DONE | LINK_DONE)
static atomic_t completed;
static atomic_t observed;
static atomic_t hold_link;
static atomic_t link_held;
static uint32_t omit;

static void inspect_window(struct k_timer *timer)
{
    ARG_UNUSED(timer);
    atomic_set(&observed, atomic_set(&completed, 0));
}

K_TIMER_DEFINE(progress_timer, inspect_window, NULL);

/* Called only by the paired test build, outside all mailbox locks. */
void hmi_test_link_completed(void)
{
    atomic_or(&completed, LINK_DONE);
    while (atomic_get(&hold_link)) {
        atomic_set(&link_held, 1);
        k_msleep(PASS_MS);
    }
    atomic_set(&link_held, 0);
}

/* One pass of the application's GUI context, then a short sleep. */
static void pump(void)
{
    if (!(omit & APP_DONE)) {
        furnace_hmi_gui_host_pass(&host, k_uptime_get_32());
        atomic_or(&completed, APP_DONE);
    }
    if (!(omit & GUI_DONE)) {
        (void)lv_timer_handler();
        atomic_or(&completed, GUI_DONE);
    }
    k_msleep(PASS_MS);
}

static void pump_for(uint32_t ms)
{
    const int64_t end = k_uptime_get() + ms;

    while (k_uptime_get() < end) {
        pump();
    }
}

/* Pump until the condition holds; false at the deadline. */
static bool wait_for(bool (*holds)(void), uint32_t ms)
{
    const int64_t end = k_uptime_get() + ms;

    while (k_uptime_get() < end) {
        pump();
        if (holds()) {
            return true;
        }
    }
    return false;
}

static const char *text(furnace_hmi_ui_string_id_t id)
{
    return furnace_hmi_ui_string(id);
}

/* The first label's text under object, for a failure message. */
static const char *first_text(const lv_obj_t *object)
{
    if (object == NULL) {
        return "";
    }
    if (lv_obj_check_type(object, &lv_label_class)) {
        return lv_label_get_text(object);
    }
    for (uint32_t i = 0U; i < lv_obj_get_child_count(object); i++) {
        const char *found = first_text(lv_obj_get_child(object, (int32_t)i));

        if (found[0] != '\0') {
            return found;
        }
    }
    return "";
}

static bool inside(const lv_obj_t *object, const lv_obj_t *container)
{
    for (; object != NULL; object = lv_obj_get_parent(object)) {
        if (object == container) {
            return true;
        }
    }
    return false;
}

/*
 * An operator's tap on a shown, enabled button; the GUI pass then hands its
 * request on. A dialog covers the page: then only its own buttons can be tapped.
 */
static void tap(lv_obj_t *button, const char *what)
{
    zassert_not_null(button, "no button for %s", what);
    zassert_true(SCREENS.modal == NULL || inside(button, SCREENS.modal),
                 "%s is under the dialog '%s'", what, first_text(SCREENS.modal));
    /* The stage editor covers the page as well. */
    zassert_true(SCREENS.modal != NULL || SCREENS.stage_dialog == NULL ||
                     inside(button, SCREENS.stage_dialog),
                 "%s is under the stage editor", what);
    zassert_true(furnace_hmi_probe_enabled(button), "%s is not offered: hidden %d disabled %d modal %d",
                 what, lv_obj_has_flag(button, LV_OBJ_FLAG_HIDDEN),
                 lv_obj_has_state(button, LV_STATE_DISABLED), SCREENS.modal != NULL);
    printk("workflow: tap %s\n", what);
    furnace_hmi_probe_click(button);
    pump();
}

/*
 * A Manual page widget, only while the Manual page is shown: the screens keep
 * the pointers of a page they have deleted, and they must not be touched then.
 */
static lv_obj_t *manual(lv_obj_t *widget)
{
    return SCREENS.page == FURNACE_HMI_OPERATOR_PAGE_MANUAL ? widget : NULL;
}

static lv_obj_t *page_button(furnace_hmi_ui_string_id_t id)
{
    return furnace_hmi_probe_button_with_text(SCREENS.root, text(id));
}

static lv_obj_t *modal_button(furnace_hmi_ui_string_id_t id)
{
    return SCREENS.modal == NULL ? NULL : furnace_hmi_probe_button_with_text(SCREENS.modal, text(id));
}

static bool page_shows(const char *what)
{
    return furnace_hmi_probe_tree_contains(SCREENS.root, what);
}

static bool modal_shows(const char *what)
{
    return SCREENS.modal != NULL && furnace_hmi_probe_tree_contains(SCREENS.modal, what);
}

/* An information dialog: closed with its first button. */
static void dismiss(void)
{
    if (SCREENS.modal != NULL) {
        tap(furnace_hmi_probe_first_button(SCREENS.modal), "the dialog's button");
    }
}

/* A navigation rail button, by its label. */
static lv_obj_t *rail_button(furnace_hmi_ui_string_id_t id)
{
    return furnace_hmi_probe_button_with_text(SCREENS.nav, text(id));
}

/* A page reached as an operator reaches it: the rail, and Manual from Home's "Start manual". */
static void go_to(furnace_hmi_operator_page_t page)
{
    static const struct {
        furnace_hmi_operator_page_t page;
        furnace_hmi_ui_string_id_t rail;
    } rail[] = {
        {FURNACE_HMI_OPERATOR_PAGE_HOME, FURNACE_HMI_UI_STRING_DASHBOARD_HOME},
        {FURNACE_HMI_OPERATOR_PAGE_PROGRAMS, FURNACE_HMI_UI_STRING_DASHBOARD_PROGRAMS},
        {FURNACE_HMI_OPERATOR_PAGE_DEVICE, FURNACE_HMI_UI_STRING_DASHBOARD_DEVICE},
    };

    if (page == FURNACE_HMI_OPERATOR_PAGE_MANUAL) {
        go_to(FURNACE_HMI_OPERATOR_PAGE_HOME);
        tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_START_MANUAL), "Start manual");
    } else {
        for (size_t i = 0U; i < ARRAY_SIZE(rail); i++) {
            if (rail[i].page == page) {
                tap(rail_button(rail[i].rail), text(rail[i].rail));
            }
        }
    }
    pump();
    zassert_equal(SCREENS.page, page, "page %d shown, not %d", (int)SCREENS.page, (int)page);
}

/* ---- The controller's scenario channel and the runner's relay ---- */

/* One line to a channel, and its "ok". */
static void channel(int fd, const char *line)
{
    char reply[16] = {0};
    size_t n = 0U;
    const int64_t end = k_uptime_get() + WAIT_MS;

    zassert_true(fd >= 0, "channel not given for '%s'", line);
    /* A late answer to an earlier line, after a failure, is not taken for this one's. */
    for (char c; nsi_host_read(fd, &c, 1U) == 1L;) {
    }
    zassert_equal(nsi_host_write(fd, line, strlen(line)), (long)strlen(line));
    zassert_equal(nsi_host_write(fd, "\n", 1U), 1L);
    while (n < sizeof(reply) - 1U) {
        char c;

        /* Non-blocking: the GUI keeps running while waiting. */
        if (nsi_host_read(fd, &c, 1U) != 1L) {
            zassert_true(k_uptime_get() < end, "no answer to '%s'", line);
            pump();
            continue;
        }
        if (c == '\n') {
            break;
        }
        reply[n++] = c;
    }
    zassert_str_equal(reply, "ok", "'%s' answered '%s'", line, reply);
    printk("workflow: %s\n", line);
}

static void scenario(const char *line)
{
    channel(scenario_fd, line);
}

/* ---- What the controller reports ---- */

static uint32_t expected_run;

static bool connected_and_qualified(void)
{
    return OBS.link == FURNACE_HMI_LINK_CONNECTED &&
           OBS.availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT && OBS.status_valid &&
           OBS.measurement_state == MEASUREMENT_QUALIFIED &&
           host.library.state == FURNACE_HMI_LIBRARY_CURRENT;
}

static bool not_executing(void)
{
    return !OBS.execution_active;
}

static bool nothing_latched(void)
{
    return OBS.latched_class == 0U && OBS.unacknowledged_faults == 0U;
}

static bool manual_running(void)
{
    return OBS.run_state == RUN_RUNNING && OBS.session_kind == SESSION_MANUAL &&
           OBS.execution_active && SCREENS.manual_running;
}

static bool same_manual_running(void)
{
    return manual_running() && OBS.run_id == expected_run;
}

static bool manual_start_offered(void)
{
    return furnace_hmi_probe_enabled(manual(SCREENS.manual_start_button));
}

/*
 * Connected, qualified and not executing, with no dialog open: where each
 * workflow starts. A final cooling may still run (W4 leaves one; the controller
 * accepts a new Start during it). Each workflow answers its own faults; only the
 * protective trip's latch stays, so W8 runs last but for the Device log. Dialogs
 * left open are closed with their Close button only, never by an action.
 */
static void ready(void)
{
    zassert_true(wait_for(connected_and_qualified, WAIT_MS),
                 "not connected and qualified: link %u availability %u measurement %u library %u",
                 OBS.link, OBS.availability, OBS.measurement_state, host.library.state);
    zassert_true(wait_for(not_executing, WAIT_MS), "a session executes");
    for (int i = 0; i < 4 && SCREENS.modal != NULL && !SCREENS.decision_open; i++) {
        lv_obj_t *close = modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE);

        zassert_not_null(close, "a dialog '%s' is left open", first_text(SCREENS.modal));
        tap(close, "Close a dialog left open");
    }
    zassert_true(SCREENS.modal == NULL, "a dialog stays open");
}

/* ---- Shared steps ---- */

/* Manual through its page: readiness asked by opening it, then Start (owner: the longest session). */
static void manual_start(void)
{
    go_to(FURNACE_HMI_OPERATOR_PAGE_MANUAL);
    zassert_true(wait_for(manual_start_offered, WAIT_MS), "Manual Start is not offered");
    tap(manual(SCREENS.manual_start_button), "Manual Start");
    zassert_true(wait_for(manual_running, WAIT_MS), "no Manual session: state %u kind %u",
                 OBS.run_state, OBS.session_kind);
    expected_run = OBS.run_id;
    zassert_equal(SCREENS.page, FURNACE_HMI_OPERATOR_PAGE_MANUAL, "the session is not on Manual");
    printk("workflow: Manual session %u to %d\n", OBS.run_id, OBS.manual_target_decicelsius);
}

static bool manual_cooling_shown(void)
{
    return !OBS.execution_active && SCREENS.manual_cooling &&
           furnace_hmi_probe_enabled(manual(SCREENS.manual_exit_button));
}

static void manual_exit_after_stop(void)
{
    zassert_true(wait_for(manual_cooling_shown, WAIT_MS), "the stopped session is not shown ending");
    tap(manual(SCREENS.manual_exit_button), "Exit");
    zassert_equal(SCREENS.page, FURNACE_HMI_OPERATOR_PAGE_HOME,
                  "Exit does not leave the session: page %d modal %d run %u state %u cooling %u "
                  "navigation %d",
                  (int)SCREENS.page, SCREENS.modal != NULL, OBS.run_id, OBS.run_state, OBS.cooling,
                  OBS.navigation_permitted);
}

static void manual_stop_and_exit(void)
{
    tap(manual(SCREENS.manual_stop_button), "Manual Stop");
    manual_exit_after_stop();
}

/* The page's button whose text starts as the format does, before its number. */
static lv_obj_t *button_formatted(furnace_hmi_ui_string_id_t id)
{
    char prefix[48];
    const char *format = text(id);
    const char *percent = strchr(format, '%');
    const size_t length = percent == NULL ? strlen(format) : (size_t)(percent - format);

    zassert_true(length < sizeof(prefix));
    (void)memcpy(prefix, format, length);
    prefix[length] = '\0';
    return furnace_hmi_probe_button_with_text(SCREENS.root, prefix);
}

/* The way to the Faults dialog: Faults (n) on Running and Manual, the banner on Home. */
static lv_obj_t *faults_button(void)
{
    lv_obj_t *button = button_formatted(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BUTTON_FORMAT);

    return button != NULL ? button : button_formatted(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BANNER_FORMAT);
}

/* The fault alert the screens raise by themselves, read and closed as an operator does. */
static void close_alert(void)
{
    pump();
    if (SCREENS.alert_open != 0U) {
        tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE), "Close the alert");
    }
}

/*
 * Every fault answered from the Faults dialog, as an operator does: Acknowledge
 * each entry, then Recover each latched one. A refused recovery (the condition
 * or the measurement not back yet) is shown, and the operator taps again a
 * second later: each a new action, never an automatic resend. The workflow
 * names how many of each it needs at least, so answering nothing cannot pass.
 */
static void answer_faults(unsigned int acknowledgements, unsigned int recoveries)
{
    unsigned int acknowledged = 0U;
    unsigned int recovered = 0U;
    int taps = 0;

    pump();
    if (OBS.fault_count == 0U && acknowledgements == 0U && recoveries == 0U) {
        return;
    }
    close_alert();
    tap(faults_button(), "Faults");
    zassert_true(modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_TITLE)), "no Faults dialog");
    while (!nothing_latched() && taps++ < 40) {
        lv_obj_t *acknowledge = modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE);
        lv_obj_t *recover = modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER);

        if (furnace_hmi_probe_enabled(acknowledge)) {
            tap(acknowledge, "Acknowledge");
            acknowledged++;
            pump_for(500U);
        } else if (furnace_hmi_probe_enabled(recover)) {
            tap(recover, "Recover");
            recovered++;
            pump_for(1000U);
        } else {
            pump_for(200U);
        }
    }
    zassert_true(nothing_latched(), "faults left: latched %u unacknowledged %u", OBS.latched_class,
                 OBS.unacknowledged_faults);
    zassert_true(acknowledged >= acknowledgements && recovered >= recoveries,
                 "answered with %u Acknowledge and %u Recover taps, needed %u and %u", acknowledged,
                 recovered, acknowledgements, recoveries);
    if (SCREENS.modal != NULL) {
        tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE), "Close");
    }
}

static const furnace_hmi_controller_program_t *program_named(const char *name)
{
    for (uint8_t i = 0U; i < host.library.count; i++) {
        if (strcmp(host.library.programs[i].name, name) == 0) {
            return &host.library.programs[i];
        }
    }
    return NULL;
}

/*
 * The program's details, opened by tapping its row on Programs. A row may cut a
 * long name short, so the row is found by the name's first 16 bytes; the
 * details then show the whole name.
 */
static void open_program(const char *name)
{
    char start[17];

    go_to(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS);
    (void)snprintf(start, sizeof(start), "%s", name);
    tap(furnace_hmi_probe_button_with_text(SCREENS.content, start), name);
    pump();
    zassert_equal(SCREENS.page, FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL, "no details for %s", name);
    zassert_true(page_shows(name), "the details do not show %s", name);
}

static void setup_channels(void)
{
    if (scenario_port != NULL) {
        scenario_fd = nsi_host_open(scenario_port, 2 /* O_RDWR */ | 04000 /* O_NONBLOCK */);
    }
    if (relay_port != NULL) {
        relay_fd = nsi_host_open(relay_port, 2 /* O_RDWR */ | 04000 /* O_NONBLOCK */);
    }
}

static void *setup(void)
{
    setup_channels();
    zassert_true(furnace_hmi_gui_host_init(&host, lv_screen_active(), k_uptime_get_32()),
                 "the screens could not be created");
    zassert_equal(furnace_hmi_controller_link_start(), 0);
    return NULL;
}

static void before(void *fixture)
{
    ARG_UNUSED(fixture);
    ready();
    go_to(FURNACE_HMI_OPERATOR_PAGE_HOME);
}

/* The controller's inputs as they were, whatever the workflow did: a failure stays its own. */
static void after(void *fixture)
{
    ARG_UNUSED(fixture);
    if (scenario_fd >= 0) {
        scenario("offset 0");
        scenario("sensor measurement");
        scenario("interlock off");
        scenario("protection off");
    }
    if (relay_fd >= 0) {
        channel(relay_fd, "release");
    }
    /* A session a failed workflow left running is stopped, as an operator would. */
    pump_for(500U);
    if (OBS.execution_active) {
        lv_obj_t *stop = SCREENS.page == FURNACE_HMI_OPERATOR_PAGE_MANUAL
                             ? manual(SCREENS.manual_stop_button)
                             : page_button(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW);

        if (furnace_hmi_probe_enabled(stop)) {
            printk("workflow: cleanup Stop\n");
            furnace_hmi_probe_click(stop);
        }
        (void)wait_for(not_executing, WAIT_MS);
    }
    if (furnace_hmi_probe_enabled(manual(SCREENS.manual_exit_button))) {
        furnace_hmi_probe_click(manual(SCREENS.manual_exit_button));
    }
}

ZTEST_SUITE(operator_workflows, NULL, setup, before, after, NULL);

/* ---- W1 Program edit and save ---- */

static const char long_name[] = "1234567890123456789012345678901"; /* 31 characters */
static uint32_t wanted_revision;

static bool long_name_listed(void)
{
    const furnace_hmi_controller_program_t *p = program_named(long_name);

    return host.library.state == FURNACE_HMI_LIBRARY_CURRENT && !host.library.updating &&
           p != NULL && p->program_revision == wanted_revision;
}

static bool long_name_gone(void)
{
    return host.library.state == FURNACE_HMI_LIBRARY_CURRENT && !host.library.updating &&
           program_named(long_name) == NULL;
}

/* A dialog that is not the "sending" notice: the controller's answer. */
static bool answer_shown(void)
{
    return SCREENS.modal != NULL &&
           !modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_SENDING_TITLE));
}

/* The answer to a save: acknowledged when the controller asks for it, then "saved". */
static void save_answered(void)
{
    zassert_true(wait_for(answer_shown, WAIT_MS), "no answer to the save");
    if (modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_ACKNOWLEDGE_TITLE))) {
        tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_ACKNOWLEDGE_CONFIRM), "accept the duration");
        zassert_true(wait_for(answer_shown, WAIT_MS), "no answer to the acknowledged save");
    }
    zassert_true(modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_SAVED)),
                 "the controller did not save the program");
    dismiss();
}

static bool deletion_shown(void)
{
    return modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_DELETED));
}

/*
 * The stage editor's "Save all changes", answering what it asks, back to the
 * program editor, whose Save program is then reachable.
 */
static void save_stage_changes(void)
{
    zassert_not_null(SCREENS.stage_dialog, "no stage editor");
    tap(furnace_hmi_probe_button_with_text(SCREENS.stage_dialog,
                                           text(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_DRAFT)),
        "Save all changes");
    if (SCREENS.modal != NULL) {
        printk("workflow: the stage editor asks '%s'\n", first_text(SCREENS.modal));
        tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_DRAFT), "confirm Save all changes");
    }
    zassert_true(SCREENS.stage_dialog == NULL && SCREENS.modal == NULL,
                 "the stage editor stays open (page %d)", (int)SCREENS.page);
}

static bool stage_kinds(uint8_t count, const uint8_t *kinds)
{
    const furnace_hmi_controller_program_t *p = program_named(long_name);

    if (p == NULL || p->stage_count != count) {
        return false;
    }
    for (uint8_t i = 0U; i < count; i++) {
        if (p->stages[i].kind != kinds[i]) {
            return false;
        }
    }
    return true;
}

ZTEST(operator_workflows, test_1_program_edit_and_save)
{
    go_to(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_NEW_DRAFT), "New program");
    zassert_true(SCREENS.program_editor_active, "no editor");

    /* The name, typed on the screens' keyboard, at the controller's 31 characters. */
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_NEW_PROGRAM_NAME), "the name");
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR), "Clear");
    for (size_t i = 0U; i < strlen(long_name); i++) {
        const char key[2] = {long_name[i], '\0'};

        tap(furnace_hmi_probe_button_with_text(SCREENS.modal, key), key);
    }
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_APPLY), "Apply");
    zassert_str_equal(SCREENS.program_editor_name, long_name, "the name typed");

    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_ADD_STAGE_ACTION), "Add stage");
    save_stage_changes();
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM), "Save");
    save_answered();
    wanted_revision = 1U;
    zassert_true(wait_for(long_name_listed, WAIT_MS), "the new program is not listed by the controller");
    zassert_equal(program_named(long_name)->stage_count, 1U, "the saved stages");
    zassert_equal(SCREENS.page, FURNACE_HMI_OPERATOR_PAGE_PROGRAMS, "a new program does not return to Programs");
    printk("workflow: saved, program %u revision %u\n", program_named(long_name)->program_id,
           program_named(long_name)->program_revision);

    /* Edited and saved again: the controller's revision 2. */
    open_program(long_name);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM), "Edit");
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_ADD_STAGE_ACTION), "Add stage");
    tap(furnace_hmi_probe_button_with_text(SCREENS.stage_dialog,
                                           text(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_HOLD)),
        "Hold");
    save_stage_changes();
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM), "Save");
    save_answered();
    wanted_revision = 2U;
    zassert_true(wait_for(long_name_listed, WAIT_MS), "revision 2 is not listed");
    {
        static const uint8_t heating_hold[] = {FURNACE_HMI_CONTROLLER_STAGE_HEATING,
                                               FURNACE_HMI_CONTROLLER_STAGE_HOLD};

        zassert_true(stage_kinds(2U, heating_hold), "the edited stages are not Heating and Hold");
    }

    /* Deleted. */
    open_program(long_name);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT), "Delete");
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT), "confirm Delete");
    zassert_true(wait_for(long_name_gone, WAIT_MS), "the deleted program is listed");
    zassert_true(wait_for(deletion_shown, WAIT_MS), "no deletion shown");
    dismiss();
}

/* ---- W2 to W5: a hot start, Pause and Resume, contained navigation, Stop and cooling ---- */

static const char post_cure[] = "Sim cure and post-cure";

static bool hot_and_qualified(void)
{
    return connected_and_qualified() && OBS.temperature_decicelsius >= 1050;
}

static bool proposal_shown(void)
{
    return SCREENS.proposal_open;
}

static bool program_running(void)
{
    return OBS.run_state == RUN_RUNNING && OBS.session_kind == SESSION_PROGRAM &&
           OBS.run_id == expected_run && SCREENS.page == FURNACE_HMI_OPERATOR_PAGE_RUNNING;
}

static bool program_paused(void)
{
    return OBS.run_state == RUN_PAUSED && OBS.run_id == expected_run &&
           furnace_hmi_probe_enabled(page_button(FURNACE_HMI_UI_STRING_UI_LAB_RESUME_PREVIEW));
}

static bool program_resumed(void)
{
    return OBS.run_state == RUN_RUNNING && OBS.run_id == expected_run &&
           furnace_hmi_probe_enabled(page_button(FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_PREVIEW));
}

static bool stopped_and_cooling(void)
{
    return !OBS.execution_active && OBS.cooling == COOLING_ACTIVE &&
           furnace_hmi_probe_enabled(page_button(FURNACE_HMI_UI_STRING_UI_LAB_RETURN_HOME));
}

static bool run_started(void)
{
    return OBS.run_id != 0U && OBS.session_kind == SESSION_PROGRAM && OBS.execution_active;
}

/* Verifies: REQ-FUN-024, TEST-012. SIMULATION ONLY. The simulated plant starts
 * at 20 C. A reading at the first target enters Hold instead of the next ramp. */
static bool at_hold_target(void)
{
    return connected_and_qualified() && OBS.temperature_decicelsius == 1000;
}

static bool hold_visible(void)
{
    return OBS.hold.present && SCREENS.page == FURNACE_HMI_OPERATOR_PAGE_RUNNING &&
           page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_HOLD_CREDIT));
}

ZTEST(operator_workflows, test_1b_hot_start_into_hold)
{
    scenario("offset 800");
    zassert_true(wait_for(at_hold_target, WAIT_MS), "reading %d", OBS.temperature_decicelsius);
    open_program(post_cure);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM), "Start");
    if (SCREENS.modal != NULL && !SCREENS.proposal_open) {
        tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM), "confirm Start");
    }
    zassert_true(wait_for(proposal_shown, WAIT_MS), "no proposal");
    zassert_equal(OBS.start_proposal.proposed_stage, 1U, "expected the first Hold");
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM), "Confirm");
    zassert_true(wait_for(hold_visible, WAIT_MS), "no live Hold progress");
    zassert_equal(OBS.hold.credited_s, 0U, "credit at entry");
    zassert_false(page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_HOLD_LEFT)), "countdown at entry");
    printk("workflow: Hold phase %u condition %u credited %u remaining %u\n",
           OBS.hold.phase, OBS.hold.condition, OBS.hold.credited_s, OBS.hold.remaining_s);
    expected_run = OBS.run_id;
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_PREVIEW), "Pause");
    zassert_true(wait_for(program_paused, WAIT_MS), "Hold did not pause");
    zassert_true(OBS.hold.present && OBS.hold.condition == 8U, "no suspended Hold");
    zassert_true(page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_HOLD_SUSPENDED)), "suspension missing");
    zassert_false(page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_HOLD_LEFT)), "countdown during Pause");
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_RESUME_PREVIEW), "Resume");
    zassert_true(wait_for(program_resumed, WAIT_MS), "Hold did not resume");
    zassert_false(page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_HOLD_LEFT)), "countdown before qualification");
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW), "Stop");
    zassert_true(wait_for(stopped_and_cooling, WAIT_MS), "not cooling");
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_RETURN_HOME), "Return Home");
}

static bool run_listed(void)
{
    return host.run_records.state == FURNACE_HMI_RUN_READ_DONE && host.run_records.count > 0U;
}

static bool record_read(void)
{
    return host.run_record.state == FURNACE_HMI_RUN_READ_DONE && !host.run_record.reading;
}

static bool copy_listed(void)
{
    return host.library.state == FURNACE_HMI_LIBRARY_CURRENT && !host.library.updating &&
           program_named(text(FURNACE_HMI_UI_STRING_UI_LAB_NEW_PROGRAM_NAME)) != NULL;
}

/* Verifies: REQ-FUN-012. Reuse the stopped program through the real history and library clients. */
static void copy_stopped_program(void)
{
    const furnace_hmi_controller_program_t *source = program_named(post_cure);
    char row[128];

    zassert_not_null(source);
    const uint32_t id = source->program_id;
    const uint32_t revision = source->program_revision;
    const uint8_t count = source->stage_count;

    go_to(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY), "History");
    zassert_true(wait_for(run_listed, WAIT_MS), "no history");
    (void)snprintf(row, sizeof(row), text(FURNACE_HMI_UI_STRING_UI_LAB_RUN_ROW_FORMAT),
                   post_cure, text(FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_STOPPED), "0 min");
    tap(furnace_hmi_probe_card_with_text(SCREENS.content, row), "stopped run");
    zassert_true(wait_for(record_read, WAIT_MS), "no run details");
    zassert_equal(host.run_record.summary.program_id, id);
    zassert_equal(host.run_record.summary.program_revision, revision);
    printk("workflow: source %u revision %u state %u stages %u/%u\n", id, revision,
           host.run_record.summary.state, host.run_record.stage_count, count);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_RUN_REUSE), "Use as new program");
    zassert_true(SCREENS.program_editor_new);
    zassert_equal(SCREENS.staged_stage_count, count);
    zassert_false(OBS.execution_active);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM), "Save copy");
    save_answered();
    zassert_true(wait_for(copy_listed, WAIT_MS), "no independent copy");

    const furnace_hmi_controller_program_t *copy = program_named(text(FURNACE_HMI_UI_STRING_UI_LAB_NEW_PROGRAM_NAME));

    source = program_named(post_cure);
    zassert_not_null(source);
    zassert_equal(source->program_id, id);
    zassert_equal(source->program_revision, revision);
    zassert_not_equal(copy->program_id, id);
    zassert_not_equal(copy->program_id, 0U);
    zassert_equal(copy->stage_count, count);
    for (uint8_t i = 0U; i < count; ++i) {
        const furnace_hmi_controller_stage_t *a = &source->stages[i];
        const furnace_hmi_controller_stage_t *b = &copy->stages[i];

        zassert_equal(a->kind, b->kind);
        if (a->kind == FURNACE_HMI_CONTROLLER_STAGE_HEATING) {
            zassert_equal(a->target_decicelsius, b->target_decicelsius);
            zassert_equal(a->rate_decicelsius_per_min, b->rate_decicelsius_per_min);
        } else {
            zassert_equal(a->duration_minutes, b->duration_minutes);
        }
    }
    zassert_false(OBS.execution_active);
    printk("workflow: independent copy %u, original %u revision %u\n", copy->program_id, id, revision);
}

ZTEST(operator_workflows, test_2_hot_start_pause_resume_stop)
{
    char skipped[48];

    /* The controller's reading about 110 C: above the program's first Heating target, 100 C. */
    scenario("offset 900");
    zassert_true(wait_for(hot_and_qualified, WAIT_MS), "reading %d", OBS.temperature_decicelsius);

    open_program(post_cure);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM), "Start");
    if (SCREENS.modal != NULL && !SCREENS.proposal_open) {
        tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM), "confirm Start");
    }
    zassert_true(wait_for(proposal_shown, WAIT_MS), "no hot-start proposal (modal %p)",
                 (void *)SCREENS.modal);
    (void)snprintf(skipped, sizeof(skipped),
                   text(FURNACE_HMI_UI_STRING_UI_LAB_START_PROPOSAL_TITLE_FORMAT), post_cure);
    zassert_true(modal_shows(skipped), "the proposal does not name the program");
    (void)snprintf(skipped, sizeof(skipped),
                   text(FURNACE_HMI_UI_STRING_UI_LAB_START_SKIPPED_HEATING_FORMAT), 1U, "100.0");
    zassert_true(modal_shows(skipped), "the skipped stage is not shown: '%s'", skipped);
    zassert_true(OBS.start_proposal.skipped_count > 0U, "the controller skips nothing");
    printk("workflow: proposal stage %u, %u skipped\n", OBS.start_proposal.proposed_stage,
           OBS.start_proposal.skipped_count);
    const uint8_t proposed = OBS.start_proposal.proposed_stage;

    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM), "Confirm");
    zassert_true(wait_for(run_started, WAIT_MS), "the confirmed program does not run");
    expected_run = OBS.run_id;
    zassert_true(wait_for(program_running, WAIT_MS), "Running does not show the run");
    zassert_str_equal(OBS.program_name, post_cure);
    /* Verifies: REQ-FUN-025, REQ-FUN-028, TEST-013, TEST-016. This hot start
     * skips the first Hold and enters the second ramp. Compare actual widgets. */
    zassert_true(OBS.ramp.present && OBS.timing.present && OBS.timing.chamber, "missing ramp data");
    zassert_true(OBS.timing.accepted_s > 0U && OBS.timing.limit_s >= OBS.timing.accepted_s,
                 "missing runtime basis or limit");
    zassert_true(page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHAMBER)), "no chamber reading");
    const uint32_t clocks[] = {OBS.timing.elapsed_s, OBS.timing.nominal_s, OBS.timing.accepted_s,
                               OBS.timing.running_s, OBS.timing.limit_s};
    for (size_t i = 0U; i < ARRAY_SIZE(clocks); ++i) {
        char expected[24];
        (void)snprintf(expected, sizeof(expected), "%02u:%02u:%02u", clocks[i] / 3600U,
                       clocks[i] / 60U % 60U, clocks[i] % 60U);
        zassert_not_null(SCREENS.program_clocks[i]);
        zassert_str_equal(lv_label_get_text(SCREENS.program_clocks[i]), expected);
    }
    printk("workflow: ramp phase %u nominal %u accepted %u limit %u\n",
           OBS.ramp.phase, OBS.timing.nominal_s, OBS.timing.accepted_s, OBS.timing.limit_s);
    zassert_true(OBS.stage_index >= proposed, "the run starts at stage %u, proposed %u",
                 OBS.stage_index, proposed);

    /* W5: the library cannot be reached while the run executes (contained navigation): the rail's
     * Programs is not offered, or a tap on it leaves Running. */
    {
        lv_obj_t *programs = rail_button(FURNACE_HMI_UI_STRING_DASHBOARD_PROGRAMS);

        if (furnace_hmi_probe_enabled(programs)) {
            tap(programs, "Programs during the run");
        }
        pump();
        zassert_equal(SCREENS.page, FURNACE_HMI_OPERATOR_PAGE_RUNNING, "Programs is reachable during a run");
    }

    /* W3: Pause and Resume, each the controller's answer. */
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_PREVIEW), "Pause");
    zassert_true(wait_for(program_paused, WAIT_MS), "not paused: state %u", OBS.run_state);
    const uint32_t used = OBS.timing.running_s;
    const uint32_t elapsed = OBS.timing.elapsed_s;
    pump_for(1500U);
    zassert_true(OBS.timing.elapsed_s > elapsed && OBS.timing.running_s == used,
                 "elapsed and runtime did not diverge during Pause");
    zassert_false(page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_RAMPING)), "progress during Pause");
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_RESUME_PREVIEW), "Resume");
    zassert_true(wait_for(program_resumed, WAIT_MS), "not resumed: state %u", OBS.run_state);

    /* W4: Stop; the run cools on Running; Return Home leaves it cooling. */
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW), "Stop");
    zassert_true(wait_for(stopped_and_cooling, WAIT_MS), "not stopped and cooling: cooling %u",
                 OBS.cooling);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_RETURN_HOME), "Return Home");
    pump_for(500U);
    zassert_equal(SCREENS.page, FURNACE_HMI_OPERATOR_PAGE_HOME, "Return Home does not show Home");
    zassert_equal(OBS.cooling, COOLING_ACTIVE, "Return Home ended the cooling");
    scenario("offset 0");
    copy_stopped_program();
}

/* ---- W9 Manual ---- */

static int32_t wanted_target;

static bool target_followed(void)
{
    return OBS.manual_target_decicelsius == wanted_target && SCREENS.manual_target_c * 10 == wanted_target;
}

static bool manual_paused(void)
{
    return OBS.run_state == RUN_PAUSED && OBS.run_id == expected_run && SCREENS.manual_paused;
}

static bool history_in_progress(void)
{
    return host.history.reading;
}

static bool stop_answered(void)
{
    return OBS.stop.submission == SCREENS.stop_submission &&
           OBS.stop.state == FURNACE_HMI_COMMAND_ACCEPTED;
}

static bool history_complete(void)
{
    return !host.history.reading && host.history.state == FURNACE_HMI_HISTORY_READ;
}

/* Verifies: REQ-NFR-001, REQ-NFR-002, REQ-NFR-003, PROTO-006, TEST-006. SIMULATION ONLY.
 * Inject background demand at the link mailbox without navigating away
 * from Manual. Sample on GUI passes. WAIT_MS is a harness timeout only. */
static void stop_with_history(void)
{
    furnace_hmi_controller_link_read_history(NULL);
    zassert_true(wait_for(history_in_progress, WAIT_MS), "no concurrent history read");
    const uint32_t previous = OBS.stop.submission;
    const int64_t start = k_uptime_get();
    tap(manual(SCREENS.manual_stop_button), "Manual Stop during history");
    const int64_t local = k_uptime_get() - start;
    zassert_true(SCREENS.stop_submission != 0U && SCREENS.stop_submission != previous &&
                 SCREENS.stop_awaiting && !furnace_hmi_probe_enabled(manual(SCREENS.manual_stop_button)),
                 "no fresh Stop submission and disabled control on first GUI pass");
    /* Sample both independently. STATUS and the command reply can arrive in either order. */
    int64_t accepted = -1;
    int64_t cooling = -1;
    bool reading = false;
    while (accepted < 0 || cooling < 0) {
        const int64_t elapsed = k_uptime_get() - start;
        zassert_true(elapsed < WAIT_MS, "missing Stop acceptance or cooling");
        if (accepted < 0 && stop_answered()) {
            accepted = elapsed;
            reading = host.history.reading;
        }
        if (cooling < 0 && manual_cooling_shown()) {
            cooling = elapsed;
        }
        if (accepted < 0 || cooling < 0) {
            pump();
        }
    }
    printk("workflow: Stop during history: first GUI pass %lld ms, accepted %lld ms, "
           "history reading at acceptance %d, cooling shown %lld ms\n",
           (long long)local, (long long)accepted, reading, (long long)cooling);
    zassert_true(wait_for(history_complete, WAIT_MS) && host.history.count > 0U,
                 "history did not finish with entries");
    manual_exit_after_stop();
}

ZTEST(operator_workflows, test_3_manual)
{
    manual_start();
    /* Started for the controller's longest session (owner 2026-11-11). */
    zassert_true(OBS.capabilities_valid && OBS.manual_max_minutes > 0U &&
                     OBS.manual_remaining_s + 60U >= OBS.manual_max_minutes * 60U,
                 "a session of %u s left, maximum %u min", OBS.manual_remaining_s,
                 OBS.manual_max_minutes);
    wanted_target = OBS.manual_target_decicelsius + 10;
    tap(furnace_hmi_probe_button_with_text(manual(SCREENS.manual_steppers),
                                           text(FURNACE_HMI_UI_STRING_UI_LAB_INCREASE)),
        "target +1");
    zassert_true(wait_for(target_followed, WAIT_MS), "the retarget is not the controller's: %d",
                 OBS.manual_target_decicelsius);
    tap(manual(SCREENS.manual_pause_button), "Pause");
    zassert_true(wait_for(manual_paused, WAIT_MS), "not paused: state %u", OBS.run_state);
    tap(manual(SCREENS.manual_pause_button), "Resume");
    zassert_true(wait_for(same_manual_running, WAIT_MS), "not resumed: state %u", OBS.run_state);
    stop_with_history();
}

/* ---- W6 Quality decision and Continue ---- */

static bool decision_shown(void)
{
    return OBS.run_state == RUN_AWAITING_DECISION && SCREENS.decision_open &&
           furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE));
}

static bool continued(void)
{
    return same_manual_running() && !SCREENS.decision_open;
}

ZTEST(operator_workflows, test_4_quality_decision_and_continue)
{
    manual_start();
    /* A reading 30 C below the ramp: LAG, continuable in the link simulation's fixture policy. */
    scenario("offset -300");
    zassert_true(wait_for(decision_shown, 2U * WAIT_MS), "no decision panel: state %u",
                 OBS.run_state);
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE), "Continue");
    zassert_true(wait_for(continued, WAIT_MS), "the session does not continue: state %u",
                 OBS.run_state);
    scenario("offset 0");
    manual_stop_and_exit();
    answer_faults(0U, 0U);
}

/*
 * ---- W6b A recurring quality fault under a Continue's cover (furnace WI-F03, RUN-16, SD-04) ----
 *
 * After a Continue the same fault's repeats are released without a new decision, counted, until
 * the cover's budget is used up; the next repeat asks again. The link simulation's fixture
 * policy covers 3 repeats (furnace sim/link, cover_repeat_limit). Owner 2026-11-30: the counts
 * are in the Faults dialog.
 */
#define COVER_REPEATS 3U

static uint32_t covered_before;

/* WI-H07. Require controller evidence that the displayed list caught up. */
static bool lag_cleared(void)
{
    if (!OBS.faults_valid || OBS.faults_outdated) {
        return false;
    }
    for (uint32_t i = 0U; i < OBS.fault_count; i++) {
        if (OBS.faults[i].fault_id == 10U) { /* LAG */
            return !OBS.faults[i].condition_active;
        }
    }
    return OBS.covered_repeats >= COVER_REPEATS; /* entry retired after exhaustion */
}

/* A repeat released by the cover: counted, no decision asked, the session running. */
static bool repeat_covered(void)
{
    if (!OBS.faults_valid || OBS.faults_outdated || OBS.covered_repeats <= covered_before ||
        !same_manual_running() || SCREENS.decision_open) {
        return false;
    }
    for (uint32_t i = 0U; i < OBS.fault_count; i++) {
        const furnace_hmi_controller_fault_t *f = &OBS.faults[i];

        if (f->fault_id == 10U) { /* LAG */
            return f->condition_active && f->covered_repeats == OBS.covered_repeats;
        }
    }
    return false;
}

static void exercise_covered_repeats(void)
{
    manual_start();
    scenario("offset -300");
    zassert_true(wait_for(decision_shown, 2U * WAIT_MS), "no decision panel: state %u", OBS.run_state);
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE), "Continue");
    zassert_true(wait_for(continued, WAIT_MS), "the session does not continue: state %u", OBS.run_state);
    for (uint32_t repeat = 1U; repeat <= COVER_REPEATS; repeat++) {
        scenario("offset 0");
        zassert_true(wait_for(lag_cleared, 2U * WAIT_MS), "lag clear missing from the fault list");
        covered_before = OBS.covered_repeats;
        scenario("offset -300");
        zassert_true(wait_for(repeat_covered, 2U * WAIT_MS),
                     "repeat %u was not released by the cover: state %u, covered %u, decision %u", repeat,
                     OBS.run_state, OBS.covered_repeats, (unsigned int)SCREENS.decision_open);
    }
}

ZTEST(operator_workflows, test_4b_quality_recurrence_under_cover)
{
    char shown[96];

    exercise_covered_repeats();
    /* The Faults dialog counts the repeats the cover released. */
    close_alert();
    tap(faults_button(), "Faults");
    (void)snprintf(shown, sizeof(shown), text(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVERED_THIS_RUN), COVER_REPEATS);
    if (!modal_shows(shown)) {
        (void)snprintf(shown, sizeof(shown), text(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVERED_EARLIER), COVER_REPEATS);
    }
    zassert_true(modal_shows(shown), "the Faults dialog does not count %u covered repeats", COVER_REPEATS);
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE), "Close");
    /* The budget is used up: the next repeat asks for a decision again. */
    scenario("offset 0");
    zassert_true(wait_for(lag_cleared, 2U * WAIT_MS), "lag clear missing from the fault list");
    scenario("offset -300");
    zassert_true(wait_for(decision_shown, 2U * WAIT_MS), "the repeat after the budget asks nothing: state %u",
                 OBS.run_state);
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE), "Continue");
    zassert_true(wait_for(continued, WAIT_MS), "the session does not continue: state %u", OBS.run_state);
    scenario("offset 0");
    manual_stop_and_exit();
    answer_faults(0U, 0U);
}

static bool refresh_pending(void)
{
    if (!OBS.faults_valid || !OBS.faults_outdated || OBS.snapshot_request != FURNACE_HMI_REQUEST_PENDING ||
        OBS.link != FURNACE_HMI_LINK_CONNECTED || OBS.availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT) {
        return false;
    }
    /* The clear is in the incomplete pages. Keep the last complete entry until the end arrives. */
    for (uint32_t i = 0U; i < OBS.fault_count; i++) {
        const furnace_hmi_controller_fault_t *f = &OBS.faults[i];

        if (f->fault_id == 10U) {
            return f->condition_active && f->covered_repeats == COVER_REPEATS;
        }
    }
    return false;
}

static bool list_recovered(void)
{
    if (!OBS.faults_valid || OBS.faults_outdated || OBS.snapshot_request != FURNACE_HMI_REQUEST_COMPLETED ||
        OBS.execution_active || OBS.heating_requested || !connected_and_qualified()) {
        return false;
    }
    for (uint32_t i = 0U; i < OBS.fault_count; i++) {
        if (OBS.faults[i].fault_id == 10U && OBS.faults[i].condition_active) {
            return false;
        }
    }
    return true;
}

/* SIMULATION ONLY. Verifies: TEST-003, TEST-006, REQ-NFR-002, REQ-FUN-027.
 * Make the refresh incomplete through a retry and Stop. No release to help Stop. */
ZTEST(operator_workflows, test_4c_stop_during_fault_refresh_loss)
{
    channel(relay_fd, "pace");
    exercise_covered_repeats();
    close_alert();
    channel(relay_fd, "lose-end");
    scenario("offset 0");
    zassert_true(wait_for(refresh_pending, WAIT_MS), "no pending refresh after clear");
    const uint32_t first = OBS.snapshot_request_id;
    const int64_t deadline = k_uptime_get() + WAIT_MS;

    while (OBS.snapshot_request_id == first) {
        zassert_true(refresh_pending() && same_manual_running(), "incomplete refresh treated as current");
        zassert_true(k_uptime_get() < deadline, "no retry while snapshot endings lost");
        pump();
    }
    zassert_true(refresh_pending() && same_manual_running(), "no pending retry");
    channel(relay_fd, "check-loss");
    const uint32_t previous = OBS.stop.submission;
    const int64_t start = k_uptime_get();

    tap(manual(SCREENS.manual_stop_button), "Manual Stop during fault refresh");
    zassert_true(SCREENS.stop_submission != 0U && SCREENS.stop_submission != previous &&
                 SCREENS.stop_awaiting && !furnace_hmi_probe_enabled(manual(SCREENS.manual_stop_button)),
                 "no fresh local Stop feedback");
    zassert_true(wait_for(stop_answered, WAIT_MS), "no matching Stop acceptance");
    const int64_t accepted = k_uptime_get() - start;

    zassert_true(wait_for(manual_cooling_shown, WAIT_MS), "cooling missing during snapshot loss");
    zassert_true(refresh_pending() && !OBS.heating_requested, "stale list or stopped state lost");
    printk("workflow: paced Stop accepted %lld ms, cooling observed by %lld ms, refresh still pending\n",
           (long long)accepted, (long long)(k_uptime_get() - start));
    const uint32_t incomplete = OBS.snapshot_request_id;

    channel(relay_fd, "recover");
    zassert_true(wait_for(list_recovered, WAIT_MS), "list did not recover while paced");
    zassert_not_equal(OBS.snapshot_request_id, incomplete, "no fresh snapshot after loss");
    printk("workflow: fault refresh recovered on request %u after %u and %u\n",
           OBS.snapshot_request_id, first, incomplete);
    channel(relay_fd, "release");
    manual_exit_after_stop();
    answer_faults(0U, 0U);
}

/* ---- W7 Faults ---- */

/*
 * A measurement loss pauses the session first (SENS-10, WI-E13): Manual shows it
 * paused, nothing latched, with the assistance countdown (WI-E15) and Stop offered.
 */
static bool manual_loss_paused(void)
{
    return manual_paused() && OBS.latched_class == 0U && OBS.assistance_remaining_s > 0U &&
           SCREENS.pause_notice != NULL && !lv_obj_has_flag(SCREENS.pause_notice, LV_OBJ_FLAG_HIDDEN) &&
           furnace_hmi_probe_enabled(manual(SCREENS.manual_stop_button));
}

ZTEST(operator_workflows, test_5_sensor_fault)
{
    manual_start();
    scenario("sensor not_finite");
    zassert_true(wait_for(manual_loss_paused, WAIT_MS),
                 "no measurement-loss pause with its countdown: state %u latched %u assistance %u",
                 OBS.run_state, OBS.latched_class, OBS.assistance_remaining_s);
    close_alert();
    /* Verifies: REQ-FUN-022 (TEST-011). No implicit restart on a returning sample. */
    zassert_true(OBS.warning_active && !OBS.heating_requested &&
                 page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_MEASUREMENT_WARNING)),
                 "measurement warning %u, heat request %u", OBS.warning_active, OBS.heating_requested);
    scenario("sensor measurement");
    pump_for(1200U);
    zassert_true(manual_paused() && !OBS.heating_requested, "automatic restart after loss");
    /*
     * The operator resumes once the measurement is qualified again (START-17): a
     * refused Resume is shown ("Not accepted"), the operator closes it and taps
     * again a second later.
     */
    for (int taps = 0; taps < 10 && !same_manual_running(); taps++) {
        close_alert();
        if (SCREENS.modal != NULL) {
            tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE), "Close the refusal");
        }
        tap(manual(SCREENS.manual_pause_button), "Resume");
        (void)wait_for(same_manual_running, 1000U);
    }
    zassert_true(same_manual_running(), "not resumed after the measurement returned: state %u",
                 OBS.run_state);
    close_alert();
    zassert_true(SCREENS.modal == NULL, "a dialog '%s' stays open after Resume",
                 first_text(SCREENS.modal));
    zassert_true(lv_obj_has_flag(SCREENS.pause_notice, LV_OBJ_FLAG_HIDDEN),
                 "the countdown stays after Resume");
    manual_stop_and_exit();
    /* The latch after the assistance time is the firmware's host tests'; nothing latched here. */
    answer_faults(0U, 0U);
}

/* ---- W10 Link loss and reconnection during a session ---- */

/* The link-lost alert (UX baseline: the alert dialog), and no command offered. */
static bool link_lost_shown(void)
{
    return OBS.availability != FURNACE_HMI_STATE_AVAILABILITY_CURRENT &&
           SCREENS.page == FURNACE_HMI_OPERATOR_PAGE_MANUAL &&
           modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_LOST_TITLE)) &&
           !furnace_hmi_probe_enabled(manual(SCREENS.manual_stop_button)) &&
           !furnace_hmi_probe_enabled(manual(SCREENS.manual_pause_button));
}

static bool link_back(void)
{
    return OBS.link == FURNACE_HMI_LINK_CONNECTED &&
           OBS.availability == FURNACE_HMI_STATE_AVAILABILITY_CURRENT && same_manual_running() &&
           modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_RESTORED_TITLE)) &&
           furnace_hmi_probe_enabled(manual(SCREENS.manual_stop_button));
}

static void check_window(uint32_t missing)
{
    omit = missing & (GUI_DONE | APP_DONE);
    atomic_set(&observed, -1);
    atomic_set(&completed, 0);
    k_timer_start(&progress_timer, K_MSEC(300), K_NO_WAIT);
    if (missing == (GUI_DONE | APP_DONE)) {
        k_msleep(400); /* Neither half of the GUI thread runs. */
    } else {
        pump_for(400U);
    }
    omit = 0U;
    if ((uint32_t)atomic_get(&observed) != (ALL_DONE & ~missing)) {
        atomic_set(&hold_link, 0);
    }
    zassert_equal(atomic_get(&observed), ALL_DONE & ~missing,
                  "missing mask %u, completed %ld", missing, (long)atomic_get(&observed));
}

/* REQ-NFR-008, ARCH-INV-011. Exercise the real contexts separately.
 * Omission of a subpass isolates it. A blocked GUI thread loses both.
 */
ZTEST(operator_workflows, test_5b_hmi_progress_during_manual)
{
    manual_start();
    const uint32_t sessions = OBS.controller_session_changes;
    const uint32_t initial = OBS.status_sequence;

    check_window(0U);
    check_window(GUI_DONE);
    check_window(APP_DONE);
    check_window(GUI_DONE | APP_DONE);
    check_window(0U);
    zassert_true(same_manual_running());
    zassert_true(OBS.status_sequence > initial);

    atomic_set(&hold_link, 1);
    const int64_t end = k_uptime_get() + 2000;
    while (!atomic_get(&link_held) && k_uptime_get() < end) {
        pump();
    }
    const bool held = atomic_get(&link_held);
    check_window(LINK_DONE);
    const bool stale = wait_for(link_lost_shown, 2000U);
    atomic_set(&hold_link, 0);
    zassert_true(held, "link checkpoint never reached");
    zassert_true(stale && host.watchdog_stale, "stalled owner left current controls");
    zassert_true(wait_for(link_back, WAIT_MS), "no current Manual run after link stall");
    check_window(0U);
    zassert_equal(OBS.controller_session_changes, sessions);
    zassert_true(same_manual_running());
    printk("workflow: WI-H15 independent checkpoints, recovered Manual run %u\n", expected_run);
    close_alert();
    manual_stop_and_exit();
}

ZTEST(operator_workflows, test_6_link_loss_and_reconnection)
{
    uint32_t sessions;

    manual_start();
    sessions = OBS.controller_session_changes;
    channel(relay_fd, "hold");
    zassert_true(wait_for(link_lost_shown, WAIT_MS),
                 "the lost link is not shown: availability %u", OBS.availability);
    /* The link stays lost for 5 s, longer than the controller's 3 s link silence. */
    check_window(0U); /* Healthy owners can still have a disconnected peer. */
    pump_for(5000U);
    zassert_true(link_lost_shown(), "the lost link is not shown throughout");
    channel(relay_fd, "release");
    zassert_true(wait_for(link_back, WAIT_MS),
                 "the session is not shown again: link %u availability %u run %u (was %u)",
                 OBS.link, OBS.availability, OBS.run_id, expected_run);
    printk("workflow: reconnected to run %u, controller session changes %u -> %u\n", OBS.run_id,
           sessions, OBS.controller_session_changes);
    /* The alert turned "Connection restored"; the operator closes it to reach Stop. */
    close_alert();
    manual_stop_and_exit();
}

/* ---- W8 Protective trip: last, because its latch stays for this controller session ---- */

static bool tripped(void)
{
    return OBS.run_state == RUN_FAULTED && OBS.latched_class == CLASS_PROTECTIVE_TRIP;
}

ZTEST(operator_workflows, test_7_protective_trip)
{
    manual_start();
    scenario("protection on");
    zassert_true(wait_for(tripped, WAIT_MS), "no protective trip: state %u class %u",
                 OBS.run_state, OBS.latched_class);
    close_alert();
    manual_stop_and_exit();
    scenario("protection off");
    pump_for(1000U);
    close_alert();
    tap(faults_button(), "Faults");
    zassert_true(modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RESET_EXTERNAL)),
                 "the external reset is not shown");
    zassert_true(furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE)),
                 "the trip cannot be acknowledged");
    for (int i = 0; i < 4 && furnace_hmi_probe_enabled(modal_button(
                                 FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE));
         i++) {
        tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE), "Acknowledge");
        pump_for(500U);
    }
    zassert_equal(OBS.unacknowledged_faults, 0U, "acknowledged, the controller still counts %u",
                  OBS.unacknowledged_faults);
    /* A protective trip is reset outside software: acknowledged, it is not offered for recovery,
     * the external reset is named, and the controller keeps it latched. */
    zassert_is_null(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER),
                    "Recover is offered for a protective trip");
    zassert_true(modal_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RESET_EXTERNAL)),
                 "the external reset is not named after acknowledgement");
    zassert_equal(OBS.latched_class, CLASS_PROTECTIVE_TRIP, "the trip is no longer latched");
    tap(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE), "Close");
}

/* ---- W11 Device log ---- */

static bool history_read(void)
{
    return host.history.state == FURNACE_HMI_HISTORY_READ && !host.history.reading &&
           host.history.count > 0U;
}

ZTEST(operator_workflows, test_8_device_log)
{
    go_to(FURNACE_HMI_OPERATOR_PAGE_DEVICE);
    tap(page_button(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG), "Device log");
    zassert_true(wait_for(history_read, WAIT_MS), "the controller's log is not read");
    pump_for(200U);
    zassert_false(page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_UNAVAILABLE)),
                  "the Device log is shown unavailable");
    zassert_false(page_shows(text(FURNACE_HMI_UI_STRING_CTRL_LOG_EMPTY)) ||
                      page_shows(text(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG_EMPTY)),
                  "the Device log shows no entries though the controller sent %u",
                  host.history.count);
    printk("workflow: Device log, %u entries\n", host.history.count);
}
