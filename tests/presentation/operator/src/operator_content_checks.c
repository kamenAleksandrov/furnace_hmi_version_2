/* SPDX-License-Identifier: Apache-2.0 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <furnace_hmi/dashboard_model.h>
#include <furnace_hmi/operator_content_checks.h>
#include <furnace_hmi/operator_screens.h>
#include <furnace_hmi/screen_probe.h>
#include <furnace_hmi/simulated_program_check.h>
#include <furnace_hmi/ui_strings.h>

static furnace_hmi_operator_screens_t screens;
static furnace_hmi_operator_content_t content;
static furnace_hmi_dashboard_state_t state;

/* The controller's limits and planning reference as the screens receive them (M21-7d): the
 * furnace firmware's fixture profile A, the default reference 23.0 C within 5.0 to 40.0 C. */
static const furnace_hmi_operator_program_limits_t fixture_limits = {
    .known = true, .max_stages = 18U, .hold_allowed = true, .target_min_c = 20, .target_max_c = 180,
    .rate_min_tenths = 1, .rate_max_tenths = 30, .curing_max_minutes = 48 * 60, .name_max_code_points = 31U,
};
static const furnace_hmi_operator_planning_reference_t fixture_reference = {
    .known = true, .decicelsius = 230, .min_decicelsius = 50, .max_decicelsius = 400, .change_permitted = true,
};

/* Content of a controller that has reported its limits and reference. */
static void reported_limits(void)
{
    content.program_limits = fixture_limits;
    content.planning_reference = fixture_reference;
}

static int failed(const char **failure, const char *description, int code)
{
    *failure = description;
    return code;
}

static bool show(furnace_hmi_operator_page_t page)
{
    if (!furnace_hmi_operator_screens_navigate(&screens, page)) {
        return false;
    }
    lv_refr_now(NULL);
    return true;
}

/* Simulated content that must never appear without the controller. */
static int no_simulated_content(const char **failure, int code)
{
    static const furnace_hmi_ui_string_id_t delivered[] = {
        FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_EPOXY_1,
        FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_EPOXY_2,
        FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_EPOXY_3,
    };

    for (size_t index = 0U; index < sizeof(delivered) / sizeof(delivered[0]); ++index) {
        if (furnace_hmi_probe_tree_contains(screens.root, furnace_hmi_ui_string(delivered[index]))) {
            return failed(failure, "A delivered program of the simulation is shown.", code);
        }
    }
    if (furnace_hmi_probe_tree_contains(screens.root, "2026") || furnace_hmi_probe_tree_contains(screens.root, "14:32")) {
        return failed(failure, "The simulation's date or time is shown.", code + 1);
    }
    return 0;
}

static int check_page(furnace_hmi_operator_page_t page, const char **failure, int code)
{
    if (!show(page)) {
        return failed(failure, "A page could not be shown.", code);
    }
    return no_simulated_content(failure, code + 1);
}

int furnace_hmi_operator_content_check(lv_display_t *display, const char **failure)
{
    char fallback_forecast[32];
    int result;

    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    furnace_hmi_dashboard_state_initialize(&state);
    state.availability = FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created without content.", 1);
    }
    lv_refr_now(NULL);

    if ((result = no_simulated_content(failure, 10)) != 0 ||
        (result = check_page(FURNACE_HMI_OPERATOR_PAGE_HOME, failure, 20)) != 0 ||
        (result = check_page(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS, failure, 30)) != 0 ||
        (result = check_page(FURNACE_HMI_OPERATOR_PAGE_DEVICE, failure, 40)) != 0 ||
        (result = check_page(FURNACE_HMI_OPERATOR_PAGE_SETTINGS, failure, 50)) != 0 ||
        (result = check_page(FURNACE_HMI_OPERATOR_PAGE_MANUAL, failure, 60)) != 0) {
        furnace_hmi_operator_screens_destroy(&screens);
        return result;
    }

    /*
     * Manual with no measured temperature: no forecast. With the assumed 25 C,
     * the default draft (120 C at 2.0 C/min) would forecast 48 minutes.
     */
    (void)snprintf(fallback_forecast, sizeof(fallback_forecast),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_HOURS_MINUTES_FORMAT), 0L, 48L);
    if (furnace_hmi_probe_tree_contains(screens.root, fallback_forecast) ||
        !furnace_hmi_probe_tree_contains(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN))) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Manual forecasts from an assumed temperature.", 70);
    }

    /*
     * Start on Manual before the controller is ready to start: disabled, no
     * Start request and no simulated session (M21-5b). Opening Manual asked
     * only for readiness.
     */
    {
        furnace_hmi_operator_request_t request;

        if (screens.manual_start_button == NULL) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "Manual has no Start button.", 71);
        }
        if (!lv_obj_has_state(screens.manual_start_button, LV_STATE_DISABLED)) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "Start is offered before the controller is ready.", 72);
        }
        while (furnace_hmi_operator_screens_take_request(&screens, &request)) {
            if (request.kind != FURNACE_HMI_OPERATOR_REQUEST_START_PREPARE) {
                furnace_hmi_operator_screens_destroy(&screens);
                return failed(failure, "Opening Manual asked for more than readiness.", 73);
            }
        }
        lv_obj_send_event(screens.manual_start_button, LV_EVENT_CLICKED, NULL);
        for (int pass = 0; pass < 3; ++pass) {
            (void)lv_timer_handler();
        }
        if (furnace_hmi_operator_screens_take_request(&screens, &request) || screens.manual_running) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "Start on Manual raised a request or a simulated session.", 74);
        }
    }

    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS) ||
        !furnace_hmi_probe_tree_contains(screens.root,
                       furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_UNAVAILABLE))) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Programs does not say that the library is unavailable.", 80);
    }
    if (!show(FURNACE_HMI_OPERATOR_PAGE_DEVICE) ||
        !furnace_hmi_probe_tree_contains(screens.root,
                       furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_UNAVAILABLE))) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Device does not say that its data are unavailable.", 90);
    }
    /* Settings > Date & time (the screens' second Settings tab): no date without the clock. */
    screens.settings_tab = 1U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS) ||
        !furnace_hmi_probe_tree_contains(screens.root,
                       furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNAVAILABLE)) ||
        furnace_hmi_probe_tree_contains(screens.root, "00:00")) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Date & time shows a clock the controller did not provide.", 95);
    }

    furnace_hmi_operator_screens_destroy(&screens);
    return 0;
}

/* A status as the adapter gives it, with the controller's navigation permission. */
static void controller_status(furnace_hmi_machine_mode_t mode, furnace_hmi_run_state_t run,
                              bool navigation)
{
    furnace_hmi_dashboard_state_initialize(&state);
    state.availability = FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    state.mode = mode;
    state.run_state = run;
    state.program_id = 3U;
    state.stage_count = 2U;
    state.run_phase = (run == FURNACE_HMI_RUN_STATE_RUNNING || run == FURNACE_HMI_RUN_STATE_PAUSED)
                          ? FURNACE_HMI_RUN_PHASE_CURING
                          : FURNACE_HMI_RUN_PHASE_NONE;
    state.navigation_permitted = (furnace_hmi_bool_value_t){
        .value = navigation, .provenance = FURNACE_HMI_VALUE_PROVENANCE_CONFIGURED,
        .validity = FURNACE_HMI_VALUE_VALIDITY_CURRENT};
}

int furnace_hmi_operator_lifecycle_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();

    /* Verifies: REQ-FUN-025, REQ-FUN-028, TEST-013, TEST-016. */
    controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_RUNNING, false);
    state.stage_kind = FURNACE_HMI_STAGE_KIND_HEATING;
    state.timing = (furnace_hmi_program_timing_t){.present = true, .elapsed_s = 4332U, .nominal_s = 3600U,
        .accepted_s = 3900U, .running_s = 4012U, .limit_s = 5400U, .overrun = true,
        .chamber = true, .process_valid = true, .process = 1055, .setpoint_valid = true, .setpoint = 1038};
    state.ramp = (furnace_hmi_ramp_progress_t){.present = true, .phase = 1U, .deviation = -17,
        .elapsed_s = 601U, .nominal_s = 480U, .delay_s = 121U, .holdback_s = 19U, .target_wait_s = 7U};
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "Ramp screen creation failed.", 1300);
    }
    const char *const readings[] = {"01:12:12", "01:00:00", "01:05:00", "01:06:52", "01:30:00",
        "00:10:01", "00:08:00", "00:02:01", "105.5", "103.8", "Overrun", "1 / 2 - Ramping"};
    for (size_t i = 0; i < sizeof(readings) / sizeof(readings[0]); ++i) {
        if (!furnace_hmi_probe_label_with_text(screens.root, readings[i])) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "Missing ramp or program reading.", 1301 + (int)i);
        }
    }
    const char *const phases[] = {"1 / 2 - Holdback 00:00:19 · Deviation -1.7 °C",
        "1 / 2 - Waiting at target 00:00:07", "1 / 2 - Target reached", "1 / 2 - Ramp unavailable"};
    for (size_t i = 0; i < sizeof(phases) / sizeof(phases[0]); ++i) {
        state.ramp.phase = (uint8_t)(2U + i);
        state.timing.overrun = false;
        if (!furnace_hmi_operator_screens_update(&screens, &state) ||
            !furnace_hmi_probe_label_with_text(screens.root, phases[i]) ||
            furnace_hmi_probe_label_with_text(screens.root, "Overrun")) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "Ramp transition or warning did not follow STATUS.", 1320 + (int)i);
        }
    }
    state.run_state = FURNACE_HMI_RUN_STATE_PAUSED;
    state.ramp.phase = 1U;
    if (!furnace_hmi_operator_screens_update(&screens, &state) ||
        furnace_hmi_probe_label_with_text(screens.root, "1 / 2 - Ramping") ||
        !furnace_hmi_probe_label_with_text(screens.root, "01:06:52")) {
        return failed(failure, "Pause advanced or hid the runtime.", 1330);
    }
    state.run_state = FURNACE_HMI_RUN_STATE_COMPLETE;
    state.run_phase = FURNACE_HMI_RUN_PHASE_COOLING;
    state.run_stopped = true;
    state.timing.limit_stop = true;
    if (!furnace_hmi_operator_screens_update(&screens, &state) ||
        !furnace_hmi_probe_label_with_text(screens.root, "Stopped at the runtime limit") ||
        furnace_hmi_probe_button_with_text(screens.root, "Start again")) {
        return failed(failure, "Runtime stop offers an override or hides the cause.", 1331);
    }
    furnace_hmi_operator_screens_destroy(&screens);

    /* Verifies: REQ-FUN-024, TEST-012. Start directly in Hold. Keep the same stage
     * throughout so live transitions cannot depend on navigation or a stage change. */
    controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_RUNNING, false);
    state.stage_kind = FURNACE_HMI_STAGE_KIND_HOLD;
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "Hold screen creation failed.", 1200);
    }
    static const struct {
        uint8_t phase, condition;
        uint32_t credit;
        const char *title, *label, *value;
    } cases[] = {
        {1, 3, 0, "Approaching Hold", "Condition", "Below band"},
        {1, 1, 0, "Waiting for stability", "Condition", "No sample"},
        {2, 2, 0, "Qualifying", "Stable", "00:00:08"},
        {3, 2, 121, "Treating", "Hold left", "00:03:59"},
        {3, 4, 121, "Out of tolerance", "Condition", "Above band"},
        {4, 3, 121, "Interrupted", "Condition", "Below band"},
        {4, 8, 121, "Paused", "Condition", "Suspended"},
        {2, 2, 121, "Requalifying", "Stable", "00:00:08"},
        {3, 2, 121, "Treating", "Hold left", "00:03:59"},
        {3, 6, 121, "Interrupted", "Condition", "Stale"},
        {5, 2, 121, "Hold complete", "Condition", "In band"},
        {99, 2, 121, "Hold unavailable", "Condition", "In band"},
        {3, 2, 121, "Treating", "Hold left", "00:03:59"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        state.run_state = cases[i].condition == 8U ? FURNACE_HMI_RUN_STATE_PAUSED : FURNACE_HMI_RUN_STATE_RUNNING;
        state.hold = (furnace_hmi_hold_progress_t){.present = true, .phase = cases[i].phase,
            .condition = cases[i].condition, .elapsed_s = 401U, .qualification_s = 8U,
            .credited_s = cases[i].credit, .remaining_s = 239U};
        char title[80];
        (void)snprintf(title, sizeof(title), "1 / 2 - %s", cases[i].title);
        if (!furnace_hmi_operator_screens_update(&screens, &state) ||
            !furnace_hmi_probe_label_with_text(screens.root, title) ||
            !furnace_hmi_probe_label_with_text(screens.root, "00:06:41") ||
            !furnace_hmi_probe_label_with_text(screens.root, cases[i].credit ? "00:02:01" : "00:00:00") ||
            !furnace_hmi_probe_label_with_text(screens.root, cases[i].label) ||
            !furnace_hmi_probe_label_with_text(screens.root, cases[i].value) ||
            (strcmp(cases[i].label, "Hold left") != 0 && furnace_hmi_probe_label_with_text(screens.root, "00:03:59"))) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "Incorrect live Hold phase or clocks.", 1201 + (int)i);
        }
    }
    state.hold.present = false;
    if (!furnace_hmi_operator_screens_update(&screens, &state) ||
        furnace_hmi_probe_label_with_text(screens.root, "00:03:59") ||
        !furnace_hmi_probe_label_with_text(screens.root, "1 / 2 - Hold unavailable")) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "A missing report retained the last Hold countdown.", 1219);
    }
    furnace_hmi_operator_screens_destroy(&screens);

    /* A faulted run the controller holds: Running, and nothing leaves it. */
    controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_FAULT, false);
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 101);
    }
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_RUNNING ||
        furnace_hmi_operator_screens_navigate(&screens, FURNACE_HMI_OPERATOR_PAGE_HOME) ||
        !furnace_hmi_operator_screens_update(&screens, &state) ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_RUNNING) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "A run the controller holds could be left.", 102);
    }
    /* It offers Stop, not Return Home, and Stop is a request (owner 2026-11-11). */
    {
        furnace_hmi_operator_request_t request;

        lv_refr_now(NULL);
        lv_obj_t *stop = furnace_hmi_probe_button_with_text(screens.root,
                                          furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW));
        if (stop == NULL ||
            furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RETURN_HOME)) != NULL) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "A faulted run offers Return Home instead of Stop.", 110);
        }
        lv_obj_send_event(stop, LV_EVENT_CLICKED, NULL);
        for (int pass = 0; pass < 3; ++pass) {
            (void)lv_timer_handler();
        }
        if (!furnace_hmi_operator_screens_take_request(&screens, &request) ||
            request.kind != FURNACE_HMI_OPERATOR_REQUEST_STOP) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "Stop on a faulted run is not a request.", 111);
        }
    }

    /* Stopped and cooling, navigation permitted: says so, and Home may be shown. */
    controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_COMPLETE, true);
    state.run_stopped = true;
    state.run_phase = FURNACE_HMI_RUN_PHASE_COOLING;
    if (!furnace_hmi_operator_screens_update(&screens, &state)) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "The cooling status was refused.", 103);
    }
    lv_refr_now(NULL);
    if (furnace_hmi_probe_tree_contains(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_COOLING_COMPLETE)) ||
        !furnace_hmi_probe_tree_contains(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STOPPED_COOLING))) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "A run that still cools is shown as complete.", 104);
    }
    /* Running is left by its Return Home button: during background cooling it shows Home. */
    {
        lv_obj_t *home = furnace_hmi_probe_button_with_text(
            screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RETURN_HOME));

        if (home != NULL) {
            lv_obj_send_event(home, LV_EVENT_CLICKED, NULL);
            for (int pass = 0; pass < 3; ++pass) {
                (void)lv_timer_handler();
            }
        }
        if (home == NULL || screens.page != FURNACE_HMI_OPERATOR_PAGE_HOME) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "Home could not be shown during background cooling.", 105);
        }
    }

    /* Awaiting a decision, held: named as such, on Running. */
    controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_PAUSED, false);
    state.awaiting_decision = true;
    if (!furnace_hmi_operator_screens_update(&screens, &state) ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_RUNNING) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "A run awaiting a decision is not on Running.", 106);
    }
    lv_refr_now(NULL);
    if (!furnace_hmi_probe_tree_contains(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_AWAITING_DECISION))) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Awaiting a decision is not named.", 107);
    }

    /* A Manual session of the controller, held: Manual, its own running screen (M21-5b). */
    controller_status(FURNACE_HMI_MACHINE_MODE_IDLE, FURNACE_HMI_RUN_STATE_IDLE, true);
    if (!furnace_hmi_operator_screens_update(&screens, &state) ||
        !furnace_hmi_operator_screens_navigate(&screens, FURNACE_HMI_OPERATOR_PAGE_MANUAL)) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Manual could not be shown while idle.", 108);
    }
    controller_status(FURNACE_HMI_MACHINE_MODE_MANUAL, FURNACE_HMI_RUN_STATE_RUNNING, false);
    if (!furnace_hmi_operator_screens_update(&screens, &state) ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_MANUAL ||
        furnace_hmi_operator_screens_navigate(&screens, FURNACE_HMI_OPERATOR_PAGE_HOME) ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_MANUAL) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "A controller Manual session does not hold Manual.", 109);
    }

    furnace_hmi_operator_screens_destroy(&screens);
    return 0;
}

/* ---- Manual against a controller (M21-5b) ---- */

/* The controller's idle status, ready to start, with a Manual maximum of 48 h. */
static void ready_status(void)
{
    const furnace_hmi_command_feedback_t command = state.command_feedback;
    const furnace_hmi_command_feedback_t stop = state.stop_feedback;

    controller_status(FURNACE_HMI_MACHINE_MODE_IDLE, FURNACE_HMI_RUN_STATE_IDLE, true);
    state.program_id = 0U;
    state.current_temperature_c = (furnace_hmi_i32_value_t){
        .value = 25, .provenance = FURNACE_HMI_VALUE_PROVENANCE_MEASURED,
        .validity = FURNACE_HMI_VALUE_VALIDITY_CURRENT};
    state.manual_max_minutes = (furnace_hmi_i32_value_t){
        .value = 2880, .provenance = FURNACE_HMI_VALUE_PROVENANCE_CONFIGURED,
        .validity = FURNACE_HMI_VALUE_VALIDITY_CURRENT};
    state.start_ready = (furnace_hmi_bool_value_t){
        .value = true, .provenance = FURNACE_HMI_VALUE_PROVENANCE_CONFIGURED,
        .validity = FURNACE_HMI_VALUE_VALIDITY_CURRENT};
    state.command_feedback = command;
    state.stop_feedback = stop;
}

/* The controller's Manual session 5 at 120 C and 2.0 C/min. */
static void manual_status(furnace_hmi_run_state_t run)
{
    ready_status();
    state.mode = FURNACE_HMI_MACHINE_MODE_MANUAL;
    state.run_state = run;
    state.run_id = 5U;
    state.run_phase = (run == FURNACE_HMI_RUN_STATE_COMPLETE) ? FURNACE_HMI_RUN_PHASE_COOLING
                                                              : FURNACE_HMI_RUN_PHASE_CURING;
    state.navigation_permitted.value = (run == FURNACE_HMI_RUN_STATE_COMPLETE);
    state.manual_target_c = (furnace_hmi_i32_value_t){
        .value = 120, .provenance = FURNACE_HMI_VALUE_PROVENANCE_COMMANDED,
        .validity = FURNACE_HMI_VALUE_VALIDITY_CURRENT};
    state.manual_rate_tenths_c_per_minute = (furnace_hmi_i32_value_t){
        .value = 20, .provenance = FURNACE_HMI_VALUE_PROVENANCE_COMMANDED,
        .validity = FURNACE_HMI_VALUE_VALIDITY_CURRENT};
}

static void answer(furnace_hmi_command_feedback_t *slot, uint32_t submission,
                   furnace_hmi_feedback_state_t outcome, uint8_t reason)
{
    *slot = (furnace_hmi_command_feedback_t){.submission = submission, .state = outcome, .reason = reason};
}

/* The next request is kind; it is handed over as submission. */
static bool next_request(furnace_hmi_operator_request_kind_t kind, uint32_t submission,
                         furnace_hmi_operator_request_t *request)
{
    if (!furnace_hmi_operator_screens_take_request(&screens, request) || request->kind != kind) {
        return false;
    }
    furnace_hmi_operator_screens_request_submitted(&screens, kind, submission);
    return true;
}

static bool no_request(void)
{
    furnace_hmi_operator_request_t request;

    return !furnace_hmi_operator_screens_take_request(&screens, &request);
}

/* A dialog shows title and detail; it is closed. */
static bool dialog_shows(furnace_hmi_ui_string_id_t title, furnace_hmi_ui_string_id_t detail)
{
    lv_refr_now(NULL);
    const bool shown = screens.modal != NULL && furnace_hmi_probe_tree_contains(screens.modal, furnace_hmi_ui_string(title)) &&
                       furnace_hmi_probe_tree_contains(screens.modal, furnace_hmi_ui_string(detail));

    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    return shown && screens.modal == NULL;
}

static bool update(void)
{
    if (!furnace_hmi_operator_screens_update(&screens, &state)) {
        return false;
    }
    furnace_hmi_probe_settle();
    return true;
}

/* WI-A06, SIMULATION ONLY: the controller's answer to a draft, as the labs' simulated controller
 * gives it (pinned to furnace core/program by host.simulated_program_check). */
static void simulated_check(const furnace_hmi_program_draft_t *draft,
                            const furnace_hmi_operator_program_limits_t *limits,
                            const furnace_hmi_operator_planning_reference_t *reference, uint32_t number,
                            furnace_hmi_program_check_answer_t *answer)
{
    const furnace_hmi_sim_program_limits_t simulated = {
        .max_stages = limits->max_stages,
        .target_min_decicelsius = limits->target_min_c * 10,
        .target_max_decicelsius = limits->target_max_c * 10,
        .rate_min_decicelsius_per_min = limits->rate_min_tenths,
        .rate_max_decicelsius_per_min = limits->rate_max_tenths,
        .curing_max_minutes = limits->curing_max_minutes > 0 ? (uint32_t)limits->curing_max_minutes : 0U,
        .recommended_curing_minutes =
            limits->recommended_curing_minutes > 0 ? (uint32_t)limits->recommended_curing_minutes : 0U,
    };

    furnace_hmi_simulator_check_program(draft, &simulated, reference->decicelsius, number, answer);
}

/* The labs' checker: answered at once. */
static void lab_checker(void *context, const furnace_hmi_program_draft_t *draft,
                        const furnace_hmi_operator_program_limits_t *limits,
                        const furnace_hmi_operator_planning_reference_t *reference, uint32_t number,
                        furnace_hmi_program_check_answer_t *answer)
{
    (void)context;
    simulated_check(draft, limits, reference, number, answer);
}

static uint32_t checks_asked;

/* The host's part with a controller (WI-A06): every draft the editors hand over is checked and the
 * answer given back as the newest draft's, until the editors have nothing more to check. */
static bool answer_checks(void)
{
    furnace_hmi_program_draft_t draft;

    while (furnace_hmi_operator_screens_take_program_check(&screens, &draft)) {
        furnace_hmi_program_check_t check;

        (void)memset(&check, 0, sizeof(check));
        check.asked = ++checks_asked;
        check.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED;
        check.answer_known = true;
        simulated_check(&draft, &screens.program_limits, &screens.planning_reference, check.asked, &check.answer);
        if (!furnace_hmi_operator_screens_set_program_check(&screens, &check, true)) {
            return false;
        }
    }
    furnace_hmi_probe_settle();
    return true;
}

static int manual_commands(const char **failure)
{
    furnace_hmi_operator_request_t request;

    /* Opening Manual asks for readiness; Start waits for its answer. */
    if (!furnace_hmi_operator_screens_navigate(&screens, FURNACE_HMI_OPERATOR_PAGE_MANUAL) ||
        !next_request(FURNACE_HMI_OPERATOR_REQUEST_START_PREPARE, 1U, &request) || !no_request()) {
        return failed(failure, "Opening Manual does not ask for start readiness.", 201);
    }
    answer(&state.command_feedback, 1U, FURNACE_HMI_FEEDBACK_PENDING, 0U);
    if (!update() || furnace_hmi_probe_enabled(screens.manual_start_button)) {
        return failed(failure, "Start is offered while a command is pending.", 202);
    }
    answer(&state.command_feedback, 1U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    state.start_ready.value = false; /* PREPARING */
    if (!update() || furnace_hmi_probe_enabled(screens.manual_start_button) ||
        !furnace_hmi_probe_tree_contains(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_MANUAL_NOT_READY_NOTE))) {
        return failed(failure, "Start is offered before the controller is ready.", 230);
    }
    state.start_ready.value = true;
    if (!update() || !furnace_hmi_probe_enabled(screens.manual_start_button)) {
        return failed(failure, "Start is not offered when the controller is ready.", 203);
    }

    /* Start asks for the controller's longest session; a refusal is shown with its reason. */
    furnace_hmi_probe_click(screens.manual_start_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_MANUAL_START, 2U, &request) ||
        request.target_c != 120 || request.rate_tenths_c_per_minute != 20 ||
        request.session_minutes != 2880 || !no_request()) {
        return failed(failure, "Start does not ask for target, rate and the longest session.", 204);
    }
    if (furnace_hmi_probe_enabled(screens.manual_start_button) || screens.manual_running) {
        return failed(failure, "Start is offered twice, or a session is assumed.", 205);
    }
    answer(&state.command_feedback, 2U, FURNACE_HMI_FEEDBACK_REJECTED, 9U);
    if (!update() || !dialog_shows(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_REJECTED_TITLE,
                                   FURNACE_HMI_UI_STRING_UI_LAB_REASON_START_CONDITIONS) ||
        !furnace_hmi_probe_enabled(screens.manual_start_button) || !no_request()) {
        return failed(failure, "A rejected Start is not shown, or is sent again.", 206);
    }
    furnace_hmi_probe_click(screens.manual_start_button);
    answer(&state.command_feedback, 3U, FURNACE_HMI_FEEDBACK_REFUSED, 10U);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_MANUAL_START, 3U, &request) || !update() ||
        !dialog_shows(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_REJECTED_TITLE,
                      FURNACE_HMI_UI_STRING_UI_LAB_REASON_STORE_NOT_READY) || !no_request()) {
        return failed(failure, "A Start refused as not ready is not shown, or is sent again.", 207);
    }

    /* Accepted: the session follows the controller and holds Manual. */
    furnace_hmi_probe_click(screens.manual_start_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_MANUAL_START, 4U, &request)) {
        return failed(failure, "Start is not sent again when pressed again.", 208);
    }
    answer(&state.command_feedback, 4U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    manual_status(FURNACE_HMI_RUN_STATE_RUNNING);
    if (!update() || screens.page != FURNACE_HMI_OPERATOR_PAGE_MANUAL || !screens.manual_running ||
        !furnace_hmi_probe_enabled(screens.manual_pause_button) || !furnace_hmi_probe_enabled(screens.manual_stop_button) ||
        furnace_hmi_operator_screens_navigate(&screens, FURNACE_HMI_OPERATOR_PAGE_HOME)) {
        return failed(failure, "The controller's Manual session is not shown and held.", 209);
    }

    /* Retarget: one request at a time; taps while it is pending are merged. */
    lv_obj_t *increase = furnace_hmi_probe_button_with_text(screens.manual_steppers,
                                          furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_INCREASE));
    furnace_hmi_probe_click(increase);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET, 5U, &request) ||
        request.target_c != 121 || request.rate_tenths_c_per_minute != 20) {
        return failed(failure, "A target change is not sent as a retarget.", 210);
    }
    answer(&state.command_feedback, 5U, FURNACE_HMI_FEEDBACK_PENDING, 0U);
    (void)update();
    furnace_hmi_probe_click(increase);
    furnace_hmi_probe_click(increase);
    if (!no_request() || screens.manual_target_c != 123) {
        return failed(failure, "Taps while a retarget is pending are not merged.", 211);
    }
    state.manual_target_c.value = 121;
    answer(&state.command_feedback, 5U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    if (!update() || !next_request(FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET, 6U, &request) ||
        request.target_c != 123 || !no_request()) {
        return failed(failure, "The merged target is not sent after the answer.", 212);
    }
    /* A tap while it is pending is dropped with it: nothing is sent after a refusal. */
    furnace_hmi_probe_click(increase);
    answer(&state.command_feedback, 6U, FURNACE_HMI_FEEDBACK_REJECTED, 19U);
    if (!update() || !dialog_shows(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_REJECTED_TITLE,
                                   FURNACE_HMI_UI_STRING_UI_LAB_REASON_MANUAL_REQUEST) ||
        screens.manual_target_c != 121 || !no_request()) {
        return failed(failure, "A rejected retarget does not return to the controller's target.", 213);
    }

    /*
     * A Pause tap means Pause: when the controller pauses the session before the
     * tap is handled, nothing is sent, never a Resume (review F1).
     */
    lv_obj_send_event(screens.manual_pause_button, LV_EVENT_CLICKED, NULL);
    manual_status(FURNACE_HMI_RUN_STATE_PAUSED);
    if (!update() || !no_request()) {
        return failed(failure, "A Pause tap became a Resume when the state changed.", 240);
    }
    manual_status(FURNACE_HMI_RUN_STATE_RUNNING);
    (void)update();

    /*
     * A tap merged behind a pending retarget is dropped by Stop: nothing pressed
     * before Stop goes out after it, and nothing ordinary while it is pending
     * (review F2).
     */
    furnace_hmi_probe_click(increase);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET, 30U, &request)) {
        return failed(failure, "A target change is not sent.", 241);
    }
    answer(&state.command_feedback, 30U, FURNACE_HMI_FEEDBACK_PENDING, 0U);
    (void)update();
    furnace_hmi_probe_click(increase);
    /* A Stop tap behind a tap not yet handled is never lost. */
    lv_obj_send_event(increase, LV_EVENT_CLICKED, NULL);
    furnace_hmi_probe_click(screens.manual_stop_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_STOP, 31U, &request) || request.run_id != 5U) {
        return failed(failure, "Stop is lost behind another tap, or does not name the session.", 242);
    }
    if (furnace_hmi_probe_enabled(increase) || furnace_hmi_probe_enabled(screens.manual_pause_button)) {
        return failed(failure, "Steppers or Pause are offered while Stop is pending.", 243);
    }
    answer(&state.command_feedback, 30U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    if (!update() || !no_request()) {
        return failed(failure, "A tap from before Stop is sent after it.", 244);
    }
    /* Even a Pause event that reaches the screens sends nothing while Stop is pending. */
    furnace_hmi_probe_click(screens.manual_pause_button);
    if (!no_request()) {
        return failed(failure, "An ordinary command goes out while Stop is pending.", 253);
    }
    answer(&state.stop_feedback, 31U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    state.manual_target_c.value = 121;
    if (!update() || !no_request() || screens.manual_target_c != 121 || !furnace_hmi_probe_enabled(increase)) {
        return failed(failure, "After Stop the controller's target is not shown again.", 245);
    }

    /* Pause and Resume are requests for the run shown; the state is the controller's. */
    furnace_hmi_probe_click(screens.manual_pause_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PAUSE, 7U, &request) || screens.manual_paused ||
        request.run_id != 5U) {
        return failed(failure, "Pause is not a request for the session shown.", 214);
    }
    answer(&state.command_feedback, 7U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    manual_status(FURNACE_HMI_RUN_STATE_PAUSED);
    if (!update() || !screens.manual_paused) {
        return failed(failure, "The controller's pause is not shown.", 215);
    }
    furnace_hmi_probe_click(screens.manual_pause_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_RESUME, 8U, &request)) {
        return failed(failure, "Resume is not a request.", 216);
    }
    answer(&state.command_feedback, 8U, FURNACE_HMI_FEEDBACK_UNRESOLVED, 2U);
    if (!update() || !dialog_shows(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_UNRESOLVED_TITLE,
                                   FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_UNRESOLVED_DETAIL)) {
        return failed(failure, "An unresolved Resume is not shown.", 217);
    }

    /* Not handed over: shown, nothing assumed. */
    furnace_hmi_probe_click(screens.manual_pause_button);
    if (!furnace_hmi_operator_screens_take_request(&screens, &request) ||
        request.kind != FURNACE_HMI_OPERATOR_REQUEST_RESUME) {
        return failed(failure, "Resume is not asked for again.", 218);
    }
    furnace_hmi_operator_screens_request_submitted(&screens, request.kind, 0U);
    furnace_hmi_probe_settle();
    if (!dialog_shows(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_NOT_SENT_TITLE,
                      FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_BUSY_DETAIL) ||
        !furnace_hmi_probe_enabled(screens.manual_pause_button)) {
        return failed(failure, "A command the host could not hand over is not shown.", 219);
    }

    /* Stop has its own slot: sent while an ordinary command is pending. */
    furnace_hmi_probe_click(screens.manual_pause_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_RESUME, 9U, &request)) {
        return failed(failure, "Resume is not sent.", 220);
    }
    answer(&state.command_feedback, 9U, FURNACE_HMI_FEEDBACK_PENDING, 0U);
    (void)update();
    furnace_hmi_probe_click(screens.manual_stop_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_STOP, 10U, &request) || furnace_hmi_probe_enabled(screens.manual_stop_button)) {
        return failed(failure, "Stop waits for an ordinary command, or is offered twice.", 221);
    }
    answer(&state.stop_feedback, 10U, FURNACE_HMI_FEEDBACK_UNRESOLVED, 5U);
    if (!update() || !dialog_shows(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_UNRESOLVED_TITLE,
                                   FURNACE_HMI_UI_STRING_UI_LAB_STOP_UNRESOLVED_DETAIL) ||
        !furnace_hmi_probe_enabled(screens.manual_stop_button)) {
        return failed(failure, "An unresolved Stop is not shown, or Stop is not offered again.", 222);
    }

    /* The session ended: it cools; Exit leaves it and Manual is offered anew. */
    answer(&state.command_feedback, 9U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    furnace_hmi_probe_click(screens.manual_stop_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_STOP, 11U, &request)) {
        return failed(failure, "Stop is not sent again when pressed again.", 223);
    }
    answer(&state.stop_feedback, 11U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    manual_status(FURNACE_HMI_RUN_STATE_COMPLETE);
    if (!update() || !screens.manual_cooling || screens.manual_running ||
        !furnace_hmi_probe_enabled(screens.manual_exit_button)) {
        return failed(failure, "The ended session is not shown cooling.", 224);
    }
    furnace_hmi_probe_click(screens.manual_exit_button);
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_HOME || !update() ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_HOME) {
        return failed(failure, "Exit does not leave the ended session.", 225);
    }
    if (!furnace_hmi_operator_screens_navigate(&screens, FURNACE_HMI_OPERATOR_PAGE_MANUAL) ||
        screens.manual_cooling || !next_request(FURNACE_HMI_OPERATOR_REQUEST_START_PREPARE, 12U, &request)) {
        return failed(failure, "Manual is not offered anew after the session.", 226);
    }
    answer(&state.command_feedback, 12U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    if (!update() || !furnace_hmi_probe_enabled(screens.manual_start_button)) {
        return failed(failure, "Start is not offered anew after the session.", 227);
    }

    /* A tap not sent when the session ends is dropped, never sent to the next session (review F3). */
    manual_status(FURNACE_HMI_RUN_STATE_RUNNING);
    state.run_id = 6U;
    (void)update();
    increase = furnace_hmi_probe_button_with_text(screens.manual_steppers, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_INCREASE));
    furnace_hmi_probe_click(increase);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_MANUAL_RETARGET, 13U, &request) || request.run_id != 6U) {
        return failed(failure, "A target change is not sent for session 6.", 246);
    }
    answer(&state.command_feedback, 13U, FURNACE_HMI_FEEDBACK_PENDING, 0U);
    (void)update();
    furnace_hmi_probe_click(increase);
    answer(&state.command_feedback, 13U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    manual_status(FURNACE_HMI_RUN_STATE_COMPLETE);
    state.run_id = 6U;
    if (!update() || !no_request() || screens.manual_retarget_wanted) {
        return failed(failure, "A tap outlives its session.", 247);
    }

    /* Faulted: Stop only; awaiting a decision: no Pause or Resume (M21-5c decides). */
    manual_status(FURNACE_HMI_RUN_STATE_FAULT);
    state.run_id = 7U;
    if (!update() || screens.page != FURNACE_HMI_OPERATOR_PAGE_MANUAL || !furnace_hmi_probe_enabled(screens.manual_stop_button) ||
        furnace_hmi_probe_enabled(screens.manual_pause_button) || furnace_hmi_probe_enabled(increase)) {
        return failed(failure, "A faulted session offers more than Stop.", 248);
    }
    manual_status(FURNACE_HMI_RUN_STATE_PAUSED);
    state.run_id = 7U;
    state.awaiting_decision = true;
    if (!update() || furnace_hmi_probe_enabled(screens.manual_pause_button)) {
        return failed(failure, "Resume is offered while the controller awaits a decision.", 249);
    }
    state.awaiting_decision = false;

    /* A run ID seen again after the controller left Manual is a new session (review L1). */
    furnace_hmi_probe_click(screens.manual_stop_button);
    answer(&state.stop_feedback, 32U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_STOP, 32U, &request)) {
        return failed(failure, "Stop is not sent.", 250);
    }
    manual_status(FURNACE_HMI_RUN_STATE_COMPLETE);
    state.run_id = 7U;
    (void)update();
    furnace_hmi_probe_click(screens.manual_exit_button);
    ready_status();
    (void)update();
    if (!furnace_hmi_operator_screens_navigate(&screens, FURNACE_HMI_OPERATOR_PAGE_MANUAL)) {
        return failed(failure, "Manual is not offered after the session.", 251);
    }
    manual_status(FURNACE_HMI_RUN_STATE_COMPLETE);
    state.run_id = 7U;
    if (!update() || !screens.manual_cooling) {
        return failed(failure, "A later session with a repeated run ID is not shown.", 252);
    }
    return 0;
}

int furnace_hmi_operator_manual_command_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 200);
    }
    const int result = manual_commands(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* ---- Faults and the decision against a controller (M21-5c) ---- */

static bool shows(lv_obj_t *root, furnace_hmi_ui_string_id_t id)
{
    lv_refr_now(NULL);
    return root != NULL && furnace_hmi_probe_tree_contains(root, furnace_hmi_ui_string(id));
}

static lv_obj_t *modal_button(furnace_hmi_ui_string_id_t id)
{
    return furnace_hmi_probe_button_with_text(screens.modal, furnace_hmi_ui_string(id));
}

static void fault_entry(uint8_t index, uint8_t id, bool active, bool latched, bool acknowledged,
                        furnace_hmi_fault_recovery_t recovery)
{
    state.faults[index] = (furnace_hmi_fault_entry_t){
        .fault_id = id, .source = 0U, .active = active, .latched = latched,
        .acknowledged = acknowledged, .recovery = recovery};
}

/* A faulted Manual session 7 with a sensor fault and a protective trip. */
static void faulted_status(void)
{
    manual_status(FURNACE_HMI_RUN_STATE_FAULT);
    state.run_id = 7U;
    state.faults_known = true;
    state.fault_count = 2U;
    state.fault_total = 2U;
    fault_entry(0U, 1U, true, true, false, FURNACE_HMI_FAULT_RECOVERY_OPERATOR);
    fault_entry(1U, 7U, false, true, true, FURNACE_HMI_FAULT_RECOVERY_PROTECTIVE_EXTERNAL);
}

static bool modal_contains(const char *text)
{
    lv_refr_now(NULL);
    return screens.modal != NULL && furnace_hmi_probe_tree_contains(screens.modal, text);
}

static int fault_commands(const char **failure)
{
    furnace_hmi_operator_request_t request;
    char text[48];

    /* The Faults button opens the controller's entries; a protective trip has no Recover. */
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BUTTON_FORMAT), 2U);
    lv_refr_now(NULL);
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, text));
    if (screens.modal == NULL || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_TITLE) ||
        !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_1) ||
        !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_7) ||
        !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RESET_EXTERNAL)) {
        return failed(failure, "The Faults dialog does not show the controller's entries.", 301);
    }
    if (modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER) != NULL) {
        return failed(failure, "Recover is offered before acknowledgement or for a trip.", 302);
    }

    /* Verifies: REQ-FUN-022, TEST-011. A new sensor entry replaces the process fault. */
    state.faults[0].fault_id = 3U;
    state.faults[0].source = 5U;
    state.faults[0].fault_class = 3U;
    state.heating_inhibited = true;
    if (!update() || !modal_contains("Sensor channel 5") || !modal_contains("critical, latched") ||
        !modal_contains("Heating inhibited") || !modal_contains("Acknowledgement does not clear the fault.")) {
        return failed(failure, "Sensor source, class, inhibition or guidance missing.", 1501);
    }
    state.faults[0].fault_class = 2U;
    state.faults[0].latched = false;
    state.faults[0].recovery = FURNACE_HMI_FAULT_RECOVERY_AWAIT_CLEAR;
    if (!update() || !modal_contains("recoverable") || !modal_contains("Wait for the condition to clear.")) {
        return failed(failure, "Sensor classification and recovery did not refresh.", 1502);
    }
    state.faults[0].fault_class = 1U;
    state.faults[0].recovery = FURNACE_HMI_FAULT_RECOVERY_NOT_REQUIRED;
    state.heating_inhibited = false;
    if (!update() || !modal_contains("warning") || modal_contains("Heating inhibited")) {
        return failed(failure, "Sensor warning shown as an inhibit.", 1503);
    }
    state.faults_outdated = true;
    if (!update() || !modal_contains("Waiting for current fault information.")) {
        return failed(failure, "Outdated fault presented as current.", 1504);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE));
    if (!no_request()) { return failed(failure, "A stale tap sent a fault command.", 1505); }
    state.fault_count = 0U;
    if (!update() || shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_NONE)) {
        return failed(failure, "A stale empty list claimed there were no faults.", 1510);
    }
    faulted_status();
    if (!update() || modal_contains("Sensor channel 5") || !no_request()) {
        return failed(failure, "Fault replacement sent a command or kept a channel.", 1506);
    }

    /* While a Stop is pending, no fault command is offered (review F6). */
    furnace_hmi_probe_click(screens.manual_stop_button);
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_STOP, 38U, &request) ||
        furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE))) {
        return failed(failure, "Acknowledge is offered while a Stop is pending.", 313);
    }
    answer(&state.stop_feedback, 38U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    if (!update() || !furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE))) {
        return failed(failure, "Acknowledge does not come back after the Stop.", 314);
    }

    /* A tap names the entry it was drawn for, also when the list moves first (review L1). */
    lv_obj_send_event(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE), LV_EVENT_CLICKED, NULL);
    state.fault_count = 3U;
    state.fault_total = 3U;
    state.faults[2] = state.faults[1];
    state.faults[1] = state.faults[0];
    fault_entry(0U, 2U, true, false, false, FURNACE_HMI_FAULT_RECOVERY_AWAIT_CLEAR);
    if (!furnace_hmi_operator_screens_update(&screens, &state)) {
        return failed(failure, "The status was refused.", 310);
    }
    furnace_hmi_probe_settle();
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_FAULT_ACKNOWLEDGE, 39U, &request) || request.fault_id != 1U) {
        return failed(failure, "A tap acknowledged another entry after the list moved.", 311);
    }
    answer(&state.command_feedback, 39U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    faulted_status();
    if (!update()) {
        return failed(failure, "The status was refused.", 312);
    }

    /* Acknowledge is a request; the entry changes only when the controller says so. */
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_FAULT_ACKNOWLEDGE, 40U, &request) ||
        request.fault_id != 1U || request.source != 0U || screens.modal == NULL) {
        return failed(failure, "Acknowledge is not a request for the entry.", 303);
    }
    answer(&state.command_feedback, 40U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    state.faults[0].acknowledged = true;
    if (!update() || modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER) == NULL ||
        modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_ACKNOWLEDGE) != NULL) {
        return failed(failure, "An acknowledged latched fault does not offer Recover.", 304);
    }

    /* Recover: the controller's reply is shown in the dialog, nothing is assumed. */
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_FAULT_RECOVERY, 41U, &request) || request.fault_id != 1U) {
        return failed(failure, "Recover is not a request for the entry.", 305);
    }
    answer(&state.command_feedback, 41U, FURNACE_HMI_FEEDBACK_REJECTED, 2U);
    if (!update() || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_2) ||
        !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_TITLE)) {
        return failed(failure, "A refused recovery is not shown in the Faults dialog.", 306);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_FAULT_RECOVERY, 42U, &request)) {
        return failed(failure, "Recover is not offered again.", 307);
    }
    answer(&state.command_feedback, 42U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    state.fault_count = 1U;
    state.fault_total = 1U;
    state.faults[0] = state.faults[1];
    if (!update() || shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_1) ||
        !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_7)) {
        return failed(failure, "The Faults dialog does not follow the controller's list.", 308);
    }

    /* WI-F08: a latch whose rule needs the service path says so and offers no Recover. */
    state.fault_count = 2U;
    state.fault_total = 2U;
    fault_entry(1U, 15U, false, true, true, FURNACE_HMI_FAULT_RECOVERY_SERVICE);
    if (!update() || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_15) ||
        !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_SERVICE_NEEDED) ||
        modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER) != NULL) {
        return failed(failure, "A service-only latch does not say service is needed, or offers Recover.", 315);
    }
    /* An observation still running is a wait; a service-only answer names the service. */
    fault_entry(1U, 17U, false, true, true, FURNACE_HMI_FAULT_RECOVERY_OPERATOR);
    if (!update() || shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_SERVICE_NEEDED)) {
        return failed(failure, "The service note stays on an entry the operator may recover.", 316);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_FAULT_RECOVERY, 43U, &request) || request.fault_id != 17U) {
        return failed(failure, "Recover is not a request for the entry.", 317);
    }
    answer(&state.command_feedback, 43U, FURNACE_HMI_FEEDBACK_REJECTED, 10U);
    if (!update() || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_10)) {
        return failed(failure, "An observation still running is not shown as a wait.", 318);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_RECOVER));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_FAULT_RECOVERY, 44U, &request)) {
        return failed(failure, "Recover is not offered again.", 319);
    }
    answer(&state.command_feedback, 44U, FURNACE_HMI_FEEDBACK_REJECTED, 9U);
    if (!update() || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_RECOVERY_REPLY_9)) {
        return failed(failure, "A refusal that needs the service path is not explained.", 319);
    }
    state.fault_count = 1U;
    state.fault_total = 1U;
    if (!update()) {
        return failed(failure, "The status was refused.", 312);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE));
    if (screens.modal != NULL) {
        return failed(failure, "The Faults dialog cannot be closed.", 309);
    }
    return 0;
}

static int decision_commands(const char **failure)
{
    furnace_hmi_operator_request_t request;
    char title[96];

    /* The decision panel opens by itself, names the fault and cannot be closed. */
    manual_status(FURNACE_HMI_RUN_STATE_PAUSED);
    state.run_id = 7U;
    state.awaiting_decision = true;
    state.decision_fault_id = 10U;
    state.decision_remaining_seconds = (furnace_hmi_i32_value_t){
        .value = 95, .provenance = FURNACE_HMI_VALUE_PROVENANCE_MEASURED,
        .validity = FURNACE_HMI_VALUE_VALIDITY_CURRENT};
    (void)snprintf(title, sizeof(title), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_TITLE_FORMAT),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_10));
    if (!update() || screens.modal == NULL || !furnace_hmi_probe_tree_contains(screens.modal, title) ||
        !furnace_hmi_probe_tree_contains(screens.modal, "1:35") || modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE) != NULL ||
        modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE) == NULL ||
        modal_button(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW) == NULL) {
        return failed(failure, "The decision panel does not show the decision with Continue and Stop.", 320);
    }
    /* The countdown follows the controller without rebuilding the panel. */
    lv_obj_t *panel = screens.modal;
    state.decision_remaining_seconds.value = 94;
    if (!update() || screens.modal != panel || !furnace_hmi_probe_tree_contains(screens.modal, "1:34")) {
        return failed(failure, "The decision countdown does not follow the controller.", 321);
    }
    /* The buttons follow the link: a stale link offers neither, and both come back (review H1). */
    state.availability = FURNACE_HMI_STATE_AVAILABILITY_STALE;
    state.decision_remaining_seconds.validity = FURNACE_HMI_VALUE_VALIDITY_STALE;
    if (!update() || screens.modal != panel || furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE)) ||
        furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW)) || furnace_hmi_probe_tree_contains(screens.modal, "1:34")) {
        return failed(failure, "A stale decision looks live or offers commands.", 326);
    }
    state.availability = FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    state.decision_remaining_seconds.validity = FURNACE_HMI_VALUE_VALIDITY_CURRENT;
    if (!update() || !furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE)) ||
        !furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW))) {
        return failed(failure, "Continue and Stop do not come back with the link.", 327);
    }
    /* Continue is a request for the run; a rejection is shown in the panel and Continue is offered again. */
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_CONTINUE, 50U, &request) || request.run_id != 7U ||
        furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE))) {
        return failed(failure, "Continue is not a single request for the run.", 322);
    }
    answer(&state.command_feedback, 50U, FURNACE_HMI_FEEDBACK_REJECTED, 16U);
    if (!update() || screens.modal == NULL || !furnace_hmi_probe_tree_contains(screens.modal, title) ||
        !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_REASON_CONTINUE_BLOCKED) ||
        !furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DECISION_CONTINUE))) {
        return failed(failure, "A rejected Continue is not shown in the decision panel.", 323);
    }
    /* Stop from the panel uses the Stop slot. */
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_STOP_PREVIEW));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_STOP, 51U, &request) || request.run_id != 7U) {
        return failed(failure, "Stop from the decision panel is not a Stop request.", 324);
    }
    /* A decision with no fault named has a plain title. */
    state.decision_fault_id = 0U;
    char unnamed[64];
    (void)snprintf(unnamed, sizeof(unnamed), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_TITLE_FORMAT), 0U);
    if (!update() || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_DECISION_TITLE) ||
        furnace_hmi_probe_tree_contains(screens.modal, title) || furnace_hmi_probe_tree_contains(screens.modal, unnamed)) {
        return failed(failure, "A decision without a fault is not titled plainly.", 328);
    }
    /* A decision that becomes a fault closes, and the fault's alert is shown (review M1). */
    answer(&state.stop_feedback, 51U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    state.awaiting_decision = false;
    state.run_state = FURNACE_HMI_RUN_STATE_FAULT;
    state.fault_id = 16U;
    state.fault_kind = FURNACE_HMI_FAULT_KIND_OVER_TEMPERATURE;
    if (!update() || screens.decision_open || screens.alert_open == 0U ||
        !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_ALERT_OVER_TEMPERATURE_TITLE)) {
        return failed(failure, "The fault after a decision is not alerted.", 329);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE));
    state.fault_id = 0U;
    state.fault_kind = FURNACE_HMI_FAULT_KIND_NONE;
    /* The panel closes when the controller leaves the decision. */
    state.awaiting_decision = false;
    state.run_state = FURNACE_HMI_RUN_STATE_COMPLETE;
    state.run_phase = FURNACE_HMI_RUN_PHASE_COOLING;
    state.navigation_permitted.value = true;
    if (!update() || screens.modal != NULL) {
        return failed(failure, "The decision panel stays after the decision.", 325);
    }
    return 0;
}

/* ---- WI-E15 and WI-F03 (wire 0.17, owner 2026-11-30): the pause countdown and the cover counts ---- */

/* The label with exactly this text, and no hidden object around it. */
static bool label_shown(lv_obj_t *root, const char *text)
{
    lv_refr_now(NULL);
    lv_obj_t *object = furnace_hmi_probe_label_with_text(root, text);
    if (object == NULL) {
        return false;
    }
    for (; object != NULL; object = lv_obj_get_parent(object)) {
        if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) {
            return false;
        }
    }
    return true;
}

static void notice_text(char *text, size_t capacity, const char *clock)
{
    (void)snprintf(text, capacity, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PAUSE_ASSISTANCE_NOTICE), clock);
}

static void set_count(furnace_hmi_i32_value_t *value, int32_t number, furnace_hmi_value_validity_t validity)
{
    *value = (furnace_hmi_i32_value_t){
        .value = number, .provenance = FURNACE_HMI_VALUE_PROVENANCE_MEASURED, .validity = validity};
}

/* A paused run counting its assistance time: the countdown follows without a rebuild, the unknown text
 * replaces a live time that is not current, and nothing shows when no time counts. */
static int assistance_countdown(const char **failure, int code)
{
    char text[160];
    char unknown[160];

    notice_text(unknown, sizeof(unknown), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_DASHBOARD_UNKNOWN));
    set_count(&state.assistance_remaining_seconds, 299, FURNACE_HMI_VALUE_VALIDITY_CURRENT);
    notice_text(text, sizeof(text), "4:59");
    if (!update() || !label_shown(screens.root, text) || label_shown(screens.root, unknown)) {
        return failed(failure, "A paused run does not show its assistance countdown.", code);
    }
    lv_obj_t *notice = screens.pause_notice;
    state.assistance_remaining_seconds.value = 298;
    notice_text(text, sizeof(text), "4:58");
    if (!update() || screens.pause_notice != notice || notice == NULL || !label_shown(screens.root, text)) {
        return failed(failure, "The assistance countdown does not follow the controller without a rebuild.", code + 1);
    }
    state.assistance_remaining_seconds.validity = FURNACE_HMI_VALUE_VALIDITY_STALE;
    if (!update() || !label_shown(screens.root, unknown) || label_shown(screens.root, text)) {
        return failed(failure, "A countdown that is not current looks live.", code + 2);
    }
    state.assistance_remaining_seconds.validity = FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE;
    if (!update() || label_shown(screens.root, unknown) || label_shown(screens.root, text) ||
        (screens.pause_notice != NULL && !lv_obj_has_flag(screens.pause_notice, LV_OBJ_FLAG_HIDDEN))) {
        return failed(failure, "A countdown is shown when no time counts.", code + 3);
    }
    set_count(&state.assistance_remaining_seconds, 120, FURNACE_HMI_VALUE_VALIDITY_CURRENT);
    notice_text(text, sizeof(text), "2:00");
    if (!update() || !label_shown(screens.root, text) || screens.pause_notice != notice) {
        return failed(failure, "The countdown does not come back.", code + 4);
    }
    return 0;
}

/* A finished run says how many repeats a Continue covered, only when there were some. */
static int covered_summary(const char **failure, int code)
{
    char text[64];

    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_COVERED_REPEATS), 4);
    set_count(&state.covered_repeats, 4, FURNACE_HMI_VALUE_VALIDITY_CURRENT);
    if (!update() || !label_shown(screens.root, text)) {
        return failed(failure, "A finished run does not show its covered repeats.", code);
    }
    set_count(&state.covered_repeats, 0, FURNACE_HMI_VALUE_VALIDITY_CURRENT);
    if (!update() || label_shown(screens.root, text) || furnace_hmi_probe_tree_contains(screens.root, "Covered repeats")) {
        return failed(failure, "A run without covered repeats says so.", code + 1);
    }
    set_count(&state.covered_repeats, 4, FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE);
    if (!update() || label_shown(screens.root, text)) {
        return failed(failure, "Covered repeats are shown without a value.", code + 2);
    }
    return 0;
}

static int cover_manual(const char **failure)
{
    int result;

    /* Manual, paused: the countdown. */
    manual_status(FURNACE_HMI_RUN_STATE_PAUSED);
    state.run_id = 7U;
    if ((result = assistance_countdown(failure, 350)) != 0) {
        return result;
    }
    /* Manual, finished: the covered repeats, not the countdown. */
    state.assistance_remaining_seconds.validity = FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE;
    manual_status(FURNACE_HMI_RUN_STATE_COMPLETE);
    state.run_id = 7U;
    return covered_summary(failure, 360);
}

/* The Faults dialog tells what a Continue covered, per entry. */
static int cover_dialog(const char **failure)
{
    char text[128];
    char used[160];
    const char *separator = furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LIST_SEPARATOR);

    faulted_status();
    state.fault_count = 3U;
    state.fault_total = 3U;
    fault_entry(0U, 1U, true, false, false, FURNACE_HMI_FAULT_RECOVERY_RESUME);
    state.faults[0].covered = true;
    state.faults[0].covered_repeats = 3U;
    fault_entry(1U, 2U, false, false, true, FURNACE_HMI_FAULT_RECOVERY_RESUME);
    state.faults[1].covered_repeats = 2U;
    state.faults[1].cover_exhaustions = 1U;
    fault_entry(2U, 7U, false, true, true, FURNACE_HMI_FAULT_RECOVERY_PROTECTIVE_EXTERNAL);
    if (!update()) {
        return failed(failure, "The status was refused.", 370);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BUTTON_FORMAT), 3U);
    lv_refr_now(NULL);
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, text));
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVERED_THIS_RUN), 3U);
    if (screens.modal == NULL || !label_shown(screens.modal, text)) {
        return failed(failure, "A covered entry does not say it was continued, with its repeats.", 371);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVERED_EARLIER), 2U);
    (void)snprintf(used, sizeof(used), "%s%s%s", text, separator,
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVER_USED_UP));
    if (!label_shown(screens.modal, used)) {
        return failed(failure, "An entry with earlier covers and a used-up cover does not say so.", 372);
    }
    /* The entry with a cover left says nothing of a used-up cover. */
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVERED_THIS_RUN), 3U);
    (void)snprintf(used, sizeof(used), "%s%s%s", text, separator,
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_COVER_USED_UP));
    if (label_shown(screens.modal, used)) {
        return failed(failure, "An entry with a cover left says it is used up.", 373);
    }
    /* The dialog follows a change of the counts. */
    state.faults[0].cover_exhaustions = 2U;
    if (!update()) {
        return failed(failure, "The status was refused.", 374);
    }
    if (!label_shown(screens.modal, used)) {
        return failed(failure, "The Faults dialog does not follow the cover counts.", 375);
    }
    /* Neither covered nor earlier covers: no line. */
    state.faults[0].covered = false;
    state.faults[0].covered_repeats = 0U;
    state.faults[0].cover_exhaustions = 0U;
    state.faults[1].covered_repeats = 0U;
    state.faults[1].cover_exhaustions = 0U;
    if (!update() || furnace_hmi_probe_tree_contains(screens.modal, " repeats")) {
        return failed(failure, "A cover line is shown for an entry never covered.", 376);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE));
    /* Back to the finished session the next check starts from. */
    manual_status(FURNACE_HMI_RUN_STATE_COMPLETE);
    state.run_id = 7U;
    state.fault_count = 0U;
    state.fault_total = 0U;
    (void)update();
    return 0;
}

/* A program run on Running: the countdown while paused, the covered repeats when it ended. */
static int cover_running(const char **failure)
{
    int result;
    char text[160];

    controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_PAUSED, false);
    set_count(&state.assistance_remaining_seconds, 299, FURNACE_HMI_VALUE_VALIDITY_CURRENT);
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 380);
    }
    furnace_hmi_probe_settle();
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_RUNNING) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "A paused program run is not on Running.", 381);
    }
    /* Already counting when the screens are created: shown at once, before any observation. */
    notice_text(text, sizeof(text), "4:59");
    if (!label_shown(screens.root, text)) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "A countdown running at creation is not shown.", 396);
    }
    result = assistance_countdown(failure, 382);
    if (result == 0) {
        state.assistance_remaining_seconds.validity = FURNACE_HMI_VALUE_VALIDITY_UNAVAILABLE;
        controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_COMPLETE, false);
        state.run_phase = FURNACE_HMI_RUN_PHASE_COOLING;
        result = covered_summary(failure, 390);
    }
    if (result == 0) {
        /* A run still going does not summarise. */
        controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_RUNNING, false);
        set_count(&state.covered_repeats, 4, FURNACE_HMI_VALUE_VALIDITY_CURRENT);
        if (!update() || furnace_hmi_probe_tree_contains(screens.root, "Covered repeats: 4") ||
            (screens.covered_notice != NULL && !lv_obj_has_flag(screens.covered_notice, LV_OBJ_FLAG_HIDDEN))) {
            result = failed(failure, "A run still going shows a summary.", 395);
        }
    }
    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* Home after the run: a banner opens the Faults dialog. */
static int fault_banner(const char **failure)
{
    char text[64];

    /* The trip stays latched after the session. */
    state.faults_known = true;
    state.fault_count = 1U;
    state.fault_total = 1U;
    fault_entry(0U, 7U, false, true, true, FURNACE_HMI_FAULT_RECOVERY_PROTECTIVE_EXTERNAL);
    (void)update();
    furnace_hmi_probe_click(screens.manual_exit_button);
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BANNER_FORMAT), 1U);
    lv_refr_now(NULL);
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_HOME || furnace_hmi_probe_button_with_text(screens.root, text) == NULL) {
        return failed(failure, "Home has no faults banner while faults remain.", 330);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, text));
    if (screens.modal == NULL || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_7)) {
        return failed(failure, "The faults banner does not open the Faults dialog.", 331);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE));
    state.fault_count = 0U;
    state.fault_total = 0U;
    if (!update() || furnace_hmi_probe_button_with_text(screens.root, text) != NULL) {
        return failed(failure, "The faults banner stays without faults.", 332);
    }
    return 0;
}

int furnace_hmi_operator_fault_check(lv_display_t *display, const char **failure)
{
    int result;

    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    faulted_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 300);
    }
    furnace_hmi_probe_settle();
    /* Verifies: REQ-FUN-022, TEST-011. Status warnings must leave Stop accessible. */
    state.degraded = true;
    state.restrictions_unknown = true;
    state.measurement_warning = true;
    if (!update() || !furnace_hmi_probe_tree_contains(screens.root, "Degraded operation") ||
        !furnace_hmi_probe_tree_contains(screens.root, "Unrecognized restrictions") ||
        !furnace_hmi_probe_tree_contains(screens.root, "Measurement warning") ||
        !furnace_hmi_probe_enabled(screens.manual_stop_button)) {
        return failed(failure, "Degraded warning missing or Stop inaccessible.", 1507);
    }
    state.degraded = false;
    state.restrictions_unknown = false;
    if (!update() || furnace_hmi_probe_tree_contains(screens.root, "Degraded operation") ||
        !furnace_hmi_probe_tree_contains(screens.root, "Measurement warning") || !no_request()) {
        return failed(failure, "Mode and warning were conflated or sent a request.", 1508);
    }
    state.measurement_warning = false;
    if (!update() || furnace_hmi_probe_tree_contains(screens.root, "Measurement warning") || !no_request()) {
        return failed(failure, "Clearing the warning changed the run.", 1509);
    }
    /* Manual's Faults button lasts through many observations (review M2), with LVGL's timers run
     * between them as the application's GUI loop does. No observation restarts animations: the
     * steppers of a faulted session were enabled and disabled again on each one. */
    (void)update();
    const uint32_t animations = lv_anim_count_running();
    for (int pass = 0; pass < 70; ++pass) {
        (void)update();
    }
    if (lv_anim_count_running() > animations) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Observations restart animations on a faulted session.", 346);
    }
    char faults_text[32];
    (void)snprintf(faults_text, sizeof(faults_text),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BUTTON_FORMAT), 2U);
    lv_refr_now(NULL);
    if (!furnace_hmi_probe_enabled(furnace_hmi_probe_button_with_text(screens.root, faults_text))) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Manual's Faults button does not last.", 340);
    }
    if (screens.page_action_count >= 64U) {
        furnace_hmi_operator_screens_destroy(&screens);
        return failed(failure, "Manual uses up its button slots.", 343);
    }
    if ((result = fault_commands(failure)) == 0 && (result = decision_commands(failure)) == 0 &&
        (result = cover_manual(failure)) == 0 && (result = cover_dialog(failure)) == 0) {
        result = fault_banner(failure);
    }
    furnace_hmi_operator_screens_destroy(&screens);
    if (result == 0) {
        result = cover_running(failure);
    }

    /* On Running, held by the controller, the Faults dialog stays open as the run moves (review F5). */
    if (result == 0) {
        controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_FAULT, false);
        state.faults_known = true;
        state.fault_count = 1U;
        state.fault_total = 1U;
        fault_entry(0U, 3U, true, true, false, FURNACE_HMI_FAULT_RECOVERY_OPERATOR);
        /* A controller fault the screens have no kind for is alerted by its name (review M4). */
        state.fault_id = 6U;
        if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
            return failed(failure, "The operator screens could not be created.", 341);
        }
        furnace_hmi_probe_settle();
        if (screens.alert_open == 0U || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULT_6)) {
            furnace_hmi_operator_screens_destroy(&screens);
            return failed(failure, "A fault without a kind is not alerted by its name.", 344);
        }
        furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE));
        (void)snprintf(faults_text, sizeof(faults_text),
                       furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_BUTTON_FORMAT), 1U);
        lv_refr_now(NULL);
        furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, faults_text));
        state.stage_index = 1U;
        if (screens.modal == NULL || !update() || !screens.faults_open || screens.modal == NULL) {
            result = failed(failure, "The Faults dialog closes as the run moves.", 342);
        }
        /* No list is not "no faults" (review F4). */
        state.faults_known = false;
        state.fault_count = 0U;
        state.fault_total = 0U;
        if (result == 0 && (!update() || !shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_UNAVAILABLE) ||
                            shows(screens.modal, FURNACE_HMI_UI_STRING_UI_LAB_FAULTS_NONE))) {
            result = failed(failure, "An unavailable fault list reads as no faults.", 345);
        }
        furnace_hmi_operator_screens_destroy(&screens);
        return result;
    }
    return result;
}

/* M21-7b: the controller's library on the screens. */
static furnace_hmi_operator_library_t library;

/* A controller program: Heating and Hold in turn, from 40 C up in 5 C steps. */
static void library_program(uint8_t slot, uint32_t id, const char *name, uint8_t stages)
{
    furnace_hmi_operator_program_t *program = &library.programs[slot];

    (void)memset(program, 0, sizeof(*program));
    program->present = true;
    program->id = id;
    program->revision = 1U;
    (void)snprintf(program->name, sizeof(program->name), "%s", name);
    program->stage_count = stages;
    for (uint8_t index = 0U; index < stages; ++index) {
        const int32_t target = 40 + (int32_t)(index / 2U) * 5;
        program->stages[index] = (index % 2U == 0U)
            ? (furnace_hmi_operator_program_stage_t){FURNACE_HMI_OPERATOR_STAGE_HEATING, target, 10, 5}
            : (furnace_hmi_operator_program_stage_t){FURNACE_HMI_OPERATOR_STAGE_HOLD, target, 0, 10};
    }
}

static bool give_library(furnace_hmi_operator_library_state_t library_state, uint8_t count,
                         bool updating)
{
    library.state = library_state;
    library.count = count;
    library.updating = updating;
    if (!furnace_hmi_operator_screens_set_library(&screens, &library)) {
        return false;
    }
    furnace_hmi_probe_settle();
    lv_refr_now(NULL);
    return true;
}

static bool page_says(furnace_hmi_ui_string_id_t id)
{
    return furnace_hmi_probe_tree_contains(screens.root, furnace_hmi_ui_string(id));
}

static int library_checks(const char **failure)
{
    (void)memset(&library, 0, sizeof(library));
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_LOADING, 0U, false) ||
        !show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS) || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_LOADING) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_EMPTY_LIBRARY)) {
        return failed(failure, "A library being read is not shown as being read.", 401);
    }
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_UNAVAILABLE, 0U, false) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_STORAGE_UNAVAILABLE)) {
        return failed(failure, "An unavailable library is not shown as unavailable.", 402);
    }
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_TOO_LARGE, 0U, false) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_TOO_LARGE) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_EMPTY_LIBRARY)) {
        return failed(failure, "A library too large to list is not said to be.", 403);
    }
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 0U, false) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_EMPTY_LIBRARY)) {
        return failed(failure, "An empty library is not shown as empty.", 404);
    }

    library_program(0U, 7U, "Controller cure 7", 4U);
    library_program(1U, 9U, "Eighteen stages", 18U);
    library_program(2U, 11U, "Unreadable", 0U);
    library.programs[2].damaged = true;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, true) ||
        !furnace_hmi_probe_tree_contains(screens.root, "Controller cure 7") || !furnace_hmi_probe_tree_contains(screens.root, "Eighteen stages")) {
        return failed(failure, "The controller's programs are not listed by their names.", 405);
    }
    if (!page_says(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_UPDATING)) {
        return failed(failure, "A library being read again is not marked as updating.", 406);
    }
    if (!page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_DAMAGED) ||
        furnace_hmi_probe_enabled(furnace_hmi_probe_button_with_text(screens.root, "Unreadable"))) {
        return failed(failure, "A damaged program is not shown as damaged, or can be opened.", 407);
    }
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_UPDATING)) {
        return failed(failure, "A current library is still marked as updating.", 408);
    }

    /* Eighteen stages: nine to a page, on two pages. */
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, "Eighteen stages"));
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL || screens.selected_program != 1U ||
        !show(FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES) || !furnace_hmi_probe_tree_contains(screens.root, "1 / 2")) {
        return failed(failure, "A program of 18 stages is not shown on two stage pages.", 409);
    }
    /* Values the editors cannot show exactly: not offered for editing. */
    library.programs[1].inexact = true;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false) ||
        !show(FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL) ||
        furnace_hmi_probe_enabled(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM))) ||
        !furnace_hmi_probe_enabled(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM)))) {
        return failed(failure, "A program the editors would round can be edited, or not started.", 410);
    }

    /* The open program and the favourites follow the controller's IDs, not the places. */
    screens.quick_launch_favourites[0] = 1U;
    screens.favourite_count = 1U;
    const furnace_hmi_operator_program_t first = library.programs[0];
    library.programs[0] = library.programs[1];
    library.programs[1] = first;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false) || screens.selected_program != 0U ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL || screens.favourite_count != 1U ||
        screens.quick_launch_favourites[0] != 0U || !furnace_hmi_probe_tree_contains(screens.root, "Eighteen stages")) {
        return failed(failure, "The open program or a favourite does not follow its controller ID.", 411);
    }
    /* Deleted on the controller: its page closes, and it is no favourite. */
    library.programs[0] = library.programs[1];
    library.programs[1] = library.programs[2];
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 2U, false) ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAMS || screens.favourite_count != 0U ||
        furnace_hmi_probe_tree_contains(screens.root, "Eighteen stages")) {
        return failed(failure, "A program deleted on the controller stays open or a favourite.", 412);
    }
    /* No longer listed: nothing of the previous listing is shown. */
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_UNAVAILABLE, 0U, false) ||
        furnace_hmi_probe_tree_contains(screens.root, "Controller cure 7")) {
        return failed(failure, "An unavailable library still shows the previous listing.", 413);
    }
    return 0;
}

int furnace_hmi_operator_library_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 400);
    }
    furnace_hmi_probe_settle();
    const int result = library_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* M21-7b: saves and deletes go to the controller, and only its answer changes anything. */
static bool modal_says(furnace_hmi_ui_string_id_t id)
{
    lv_refr_now(NULL);
    return screens.modal != NULL && furnace_hmi_probe_tree_contains(screens.modal, furnace_hmi_ui_string(id));
}

/* The ordinary slot's answer to submission, as the next observation carries it, with the
 * error fields and estimate the test set before. */
static bool library_answer(uint32_t submission, furnace_hmi_feedback_state_t outcome, uint8_t reason)
{
    const furnace_hmi_command_feedback_t details = state.command_feedback;

    answer(&state.command_feedback, submission, outcome, reason);
    state.command_feedback.error_field = details.error_field;
    state.command_feedback.error_reason = details.error_reason;
    state.command_feedback.error_stage = details.error_stage;
    state.command_feedback.curing_estimate_s = details.curing_estimate_s;
    return update();
}

static int library_command_checks(const char **failure)
{
    furnace_hmi_operator_request_t request;

    (void)memset(&library, 0, sizeof(library));
    library_program(0U, 7U, "Controller cure 7", 4U);
    library_program(1U, 9U, "Second cure", 2U);
    library.programs[0].revision = 3U;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 2U, false) ||
        !show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "The library could not be shown.", 501);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, "Controller cure 7"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM)));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!screens.program_editor_active || !next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 21U, &request) ||
        request.program_id != 7U || request.program_revision != 3U || request.acknowledged_duration_s != 0U ||
        strcmp(request.program_name, "Controller cure 7") != 0 || request.program.stage_count != 4U ||
        request.program.stages[1].kind != FURNACE_HMI_OPERATOR_STAGE_HOLD || request.program.stages[1].minutes != 10) {
        return failed(failure, "Save does not send the edited program with its ID and revision.", 502);
    }
    if (!modal_says(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_SENDING_TITLE) || !no_request()) {
        return failed(failure, "A save being answered is not shown as sent, or sends more.", 503);
    }

    /* Refused as invalid: the first error is named, and the draft stays open. */
    state.command_feedback.error_field = 6U;  /* target */
    state.command_feedback.error_reason = 11U; /* not increasing */
    state.command_feedback.error_stage = 2U;
    if (!library_answer(21U, FURNACE_HMI_FEEDBACK_REJECTED, 1U) || !screens.program_editor_active ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_NOT_ACCEPTED) ||
        !furnace_hmi_probe_tree_contains(screens.modal, "Stage 3, Target: must be higher than the previous target.")) {
        return failed(failure, "An invalid program is not explained, or the draft is closed.", 504);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));

    /* Longer than advised: saved only after the operator acknowledges the controller's estimate. */
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 22U, &request)) {
        return failed(failure, "Save cannot be sent again after a refusal.", 505);
    }
    state.command_feedback.curing_estimate_s = 36000U;
    if (!library_answer(22U, FURNACE_HMI_FEEDBACK_REJECTED, 9U) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_ACKNOWLEDGE_TITLE) || !furnace_hmi_probe_tree_contains(screens.modal, "600 min") ||
        !no_request()) {
        return failed(failure, "A save needing acknowledgement does not ask for it, or sends by itself.", 506);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_ACKNOWLEDGE_CONFIRM));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 23U, &request) ||
        request.acknowledged_duration_s != 36000U || request.program_id != 7U) {
        return failed(failure, "The acknowledged save does not carry the controller's estimate.", 507);
    }
    state.command_feedback.curing_estimate_s = 0U;
    if (!library_answer(23U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) || screens.program_editor_active ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_SAVED)) {
        return failed(failure, "A saved program does not close the editor on its details.", 508);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));

    /* Not known whether it was saved: said so, and the draft stays. */
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM)));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 24U, &request) ||
        !library_answer(24U, FURNACE_HMI_FEEDBACK_UNRESOLVED, 0U) || !screens.program_editor_active ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_COMMAND_UNRESOLVED_TITLE) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_UNRESOLVED_DETAIL)) {
        return failed(failure, "An unresolved save is not said to be unresolved, or the draft is closed.", 509);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL)));
    if (screens.program_editor_active) {
        return failed(failure, "The editor does not close.", 510);
    }

    /* A new program is sent without an ID. */
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "Programs could not be shown.", 511);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NEW_DRAFT)));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_ADD_STAGE_ACTION)));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 25U, &request) || request.program_id != 0U ||
        request.program_revision != 0U || request.program.stage_count != 1U) {
        return failed(failure, "A new program is not sent as new.", 512);
    }
    if (!library_answer(25U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) || screens.program_editor_active ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAMS) {
        return failed(failure, "A saved new program does not return to Programs.", 513);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));

    /* Delete: by ID and revision; refused, it stays; deleted, Programs is shown. */
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, "Controller cure 7"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT)));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE, 26U, &request) || request.program_id != 7U ||
        request.program_revision != 3U) {
        return failed(failure, "Delete does not name the program and revision shown.", 514);
    }
    if (!library_answer(26U, FURNACE_HMI_FEEDBACK_REJECTED, 3U) ||
        screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_LIBRARY_RESULT_3)) {
        return failed(failure, "A refused delete is not explained, or leaves the program.", 515);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT)));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DELETE_DRAFT));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE, 27U, &request) ||
        !library_answer(27U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) || screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAMS ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_DELETED)) {
        return failed(failure, "A deleted program does not return to Programs.", 516);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));

    /* Settings > Delete programs: one at a time, by ID, while the library changes. */
    screens.settings_tab = 3U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS)) {
        return failed(failure, "Settings could not be shown.", 517);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_PROGRAMS)));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_ALL));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE, 28U, &request) || request.program_id != 7U) {
        return failed(failure, "Delete programs does not start with the first program.", 518);
    }
    /* The library is listed again before the answer: the second program moves to the first place. */
    library.programs[0] = library.programs[1];
    library.programs[0].revision = 4U;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false) ||
        !library_answer(28U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) ||
        !next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE, 29U, &request) || request.program_id != 9U ||
        request.program_revision != 4U) {
        return failed(failure, "Delete programs does not follow the next program by its ID.", 519);
    }
    char deleted[96];
    (void)snprintf(deleted, sizeof(deleted),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_PROGRAMS_DELETED_DETAIL_FORMAT), 2U);
    if (!library_answer(29U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) || !no_request() || screens.settings_deleting ||
        !furnace_hmi_probe_tree_contains(screens.root, deleted)) {
        return failed(failure, "Delete programs does not report what the controller deleted.", 520);
    }
    return 0;
}


/* M21-7b: names of 31 characters (PROG-09, REQ-FUN-020): whole in the editor and the save,
 * however many bytes they take, and never longer from the keyboard. */
static int name_checks(const char **failure)
{
    furnace_hmi_operator_request_t request;
    char name[80];
    size_t used = 0U;

    for (int character = 0; character < 31; ++character) {
        name[used++] = '\xD0'; /* U+0416, two bytes */
        name[used++] = '\x96';
    }
    name[used] = '\0';
    if (screens.modal != NULL) {
        furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal)); /* the previous checks' last message */
    }
    (void)memset(&library, 0, sizeof(library));
    library_program(0U, 20U, name, 2U);
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false)) {
        return failed(failure, "The library could not be shown.", 701);
    }
    screens.selected_program = 0U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL)) {
        return failed(failure, "The program could not be shown.", 702);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM)));
    if (!screens.program_editor_active || strcmp(screens.program_editor_name, name) != 0) {
        return failed(failure, "A name of 31 two-byte characters is cut in the editor.", 703);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 41U, &request) ||
        strcmp(request.program_name, name) != 0 || !library_answer(41U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U)) {
        return failed(failure, "A name of 31 two-byte characters is cut in the save.", 704);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));

    /* The keyboard stops at 31 characters. */
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "Programs could not be shown.", 705);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NEW_DRAFT)));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NEW_PROGRAM_NAME)));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR));
    lv_obj_t *key = NULL;
    for (int press = 0; press < 32 && screens.modal != NULL; ++press) {
        key = furnace_hmi_probe_button_with_text(screens.modal, "1");
        furnace_hmi_probe_click(key);
    }
    if (key == NULL || screens.keyboard_length != 31U ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_MAXIMUM_LENGTH)) {
        return failed(failure, "The keyboard takes more than 31 characters.", 706);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_APPLY));
    if (screens.modal != NULL || strlen(screens.program_editor_name) != 31U) {
        return failed(failure, "A name of 31 characters is not applied.", 707);
    }
    return 0;
}

/* WI-H10: Cyrillic program names and the BDS keyboard (REQ-FUN-020). The build configuration
 * (CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD) sets the field at create; the checks set it either way. */
static void utf8_text(char *out, uint32_t code)
{
    if (code < 0x80U) {
        out[0] = (char)code;
        out[1] = '\0';
    }
    else {
        out[0] = (char)(0xC0U | (code >> 6));
        out[1] = (char)(0x80U | (code & 0x3FU));
        out[2] = '\0';
    }
}

static lv_obj_t *keyboard_key(uint32_t code)
{
    char text[4];

    utf8_text(text, code);
    return furnace_hmi_probe_button_with_text(screens.modal, text);
}

static bool type_character(uint32_t code, bool capital)
{
    if (capital) {
        furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CAPS));
    }
    lv_obj_t *key = keyboard_key(code);
    if (key == NULL) {
        return false;
    }
    furnace_hmi_probe_click(key);
    return true;
}

/* The glyph is drawn by the font, or by its fallback chain, not as the placeholder. */
static bool glyph_drawn(const lv_font_t *font, uint32_t code)
{
    lv_font_glyph_dsc_t glyph;

    return lv_font_get_glyph_dsc(font, &glyph, code, 0U) && !glyph.is_placeholder &&
           glyph.resolved_font != NULL && glyph.adv_w > 0U;
}

static bool opens_name_keyboard(void)
{
    if (screens.modal != NULL) {
        furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL));
    }
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return false;
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NEW_DRAFT)));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NEW_PROGRAM_NAME)));
    return screens.modal != NULL;
}

static int cyrillic_checks(const char **failure)
{
    /* "Българскиѝ Ѝ" without the space: Б ъ л г а р с к и ѝ Ѝ. */
    static const uint32_t typed[] = {0x411U, 0x44AU, 0x43BU, 0x433U, 0x430U, 0x440U, 0x441U,
                                     0x43AU, 0x438U, 0x45DU, 0x40DU};
    char expected[3U * sizeof(typed) / sizeof(typed[0]) + 1U];
    size_t used = 0U;

    for (size_t index = 0U; index < sizeof(typed) / sizeof(typed[0]); ++index) {
        utf8_text(expected + used, typed[index]);
        used += strlen(expected + used);
    }

    /* Off: no switch key, no Cyrillic keys, and the Latin keys are as they were. */
    screens.keyboard_cyrillic_enabled = false;
    if (!opens_name_keyboard() || furnace_hmi_probe_button_with_text(screens.modal, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CYRILLIC)) != NULL ||
        keyboard_key(0x443U) != NULL || keyboard_key((uint32_t)'q') == NULL) {
        return failed(failure, "The keyboard offers Cyrillic with the toggle off.", 801);
    }

    /* On: the switch key appears, shows the Cyrillic rows and returns to the Latin ones. */
    screens.keyboard_cyrillic_enabled = true;
    if (!opens_name_keyboard()) {
        return failed(failure, "The name keyboard could not be opened.", 802);
    }
    lv_obj_t *to_cyrillic = modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CYRILLIC);
    if (to_cyrillic == NULL || keyboard_key(0x443U) != NULL || keyboard_key((uint32_t)'q') == NULL) {
        return failed(failure, "The switch key is missing with the toggle on, or the keyboard does not start Latin.", 803);
    }
    furnace_hmi_probe_click(to_cyrillic);
    if (!screens.keyboard_cyrillic || keyboard_key(0x443U) == NULL || keyboard_key((uint32_t)'q') != NULL ||
        modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ABC) == NULL ||
        modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CYRILLIC) != NULL) {
        return failed(failure, "The switch key does not show the Cyrillic rows.", 804);
    }

    /* Typing: the right UTF-8, the capital through Caps, and the counter counts characters. */
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR));
    for (size_t index = 0U; index < sizeof(typed) / sizeof(typed[0]); ++index) {
        const bool capital = typed[index] == 0x411U || typed[index] == 0x40DU;
        if (!type_character(typed[index], capital)) {
            return failed(failure, "A Cyrillic key is missing from the layout.", 805);
        }
    }
    char count[16];
    (void)snprintf(count, sizeof(count), "%u / 31", (unsigned int)(sizeof(typed) / sizeof(typed[0])));
    lv_refr_now(NULL);
    if (strcmp(screens.keyboard_value, expected) != 0 || screens.keyboard_length != used ||
        used != 2U * (sizeof(typed) / sizeof(typed[0])) || !furnace_hmi_probe_tree_contains(screens.modal, count)) {
        return failed(failure, "Typing Cyrillic does not give the UTF-8 name, or the counter counts bytes.", 806);
    }

    /*
     * Every letter of the modern Cyrillic block (U+0400-045F, which holds the Bulgarian names and
     * the BDS layout) is drawn by the font in use (Tomorrow HMI with its Tektur fallback).
     */
    const lv_font_t *font = lv_obj_get_style_text_font(lv_textarea_get_label(screens.keyboard_input), LV_PART_MAIN);
    for (uint32_t code = 0x400U; code <= 0x45FU; ++code) {
        if (!glyph_drawn(font, code)) {
            return failed(failure, "A Cyrillic character has no glyph.", 807);
        }
    }
    if (!glyph_drawn(font, (uint32_t)'a') || glyph_drawn(font, 0x394U)) {
        return failed(failure, "The glyph check does not tell a drawn character from a missing one.", 808);
    }

    /* 31 characters fit (62 bytes) and the 32nd is refused. */
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR));
    for (int press = 0; press < 32 && screens.modal != NULL; ++press) {
        furnace_hmi_probe_click(keyboard_key(0x443U));
    }
    if (screens.keyboard_length != 62U || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_MAXIMUM_LENGTH) ||
        !furnace_hmi_probe_tree_contains(screens.modal, "31 / 31")) {
        return failed(failure, "A name of 31 Cyrillic characters is not taken whole, or a 32nd is.", 809);
    }

    /* Back to Latin. */
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_ABC));
    if (screens.keyboard_cyrillic || keyboard_key((uint32_t)'q') == NULL) {
        return failed(failure, "The switch key does not return to the Latin rows.", 810);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL));

    /* A Cyrillic program name on the Programs list and the Running page has every glyph. */
    static const uint32_t shown[] = {0x42DU, 0x41AU, 0x419U, 0x40DU, 0x45DU, 0x429U, 0x44FU};
    char name[3U * sizeof(shown) / sizeof(shown[0]) + 1U];
    used = 0U;
    for (size_t index = 0U; index < sizeof(shown) / sizeof(shown[0]); ++index) {
        utf8_text(name + used, shown[index]);
        used += strlen(name + used);
    }
    (void)memset(&library, 0, sizeof(library));
    library_program(0U, 20U, name, 2U);
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false) || !show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "The library could not be shown.", 811);
    }
    lv_obj_t *listed = furnace_hmi_probe_label_with_text(screens.root, name);
    if (listed == NULL) {
        return failed(failure, "A Cyrillic program name is not listed.", 812);
    }
    for (size_t index = 0U; index < sizeof(shown) / sizeof(shown[0]); ++index) {
        if (!glyph_drawn(lv_obj_get_style_text_font(listed, LV_PART_MAIN), shown[index])) {
            return failed(failure, "The Programs list cannot draw a Cyrillic program name.", 813);
        }
    }
    controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_RUNNING, false);
    (void)snprintf(state.program_name, sizeof(state.program_name), "%s", name);
    if (!update() || !show(FURNACE_HMI_OPERATOR_PAGE_RUNNING)) {
        return failed(failure, "The Running page could not be shown.", 814);
    }
    listed = furnace_hmi_probe_label_with_text(screens.root, name);
    if (listed == NULL) {
        return failed(failure, "The Running page does not show a Cyrillic program name.", 815);
    }
    for (size_t index = 0U; index < sizeof(shown) / sizeof(shown[0]); ++index) {
        if (!glyph_drawn(lv_obj_get_style_text_font(listed, LV_PART_MAIN), shown[index])) {
            return failed(failure, "The Running page cannot draw a Cyrillic program name.", 816);
        }
    }
    return 0;
}

int furnace_hmi_operator_library_command_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 500);
    }
    furnace_hmi_probe_settle();
    int result = library_command_checks(failure);

    if (result == 0) {
        result = name_checks(failure);
    }
    if (result == 0) {
        result = cyrillic_checks(failure);
    }
    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* M21-7b: program Start against a controller: the proposal panel, Confirm, Cancel, and a
 * transaction this display has no proposal for. */
static void proposal(uint32_t transaction, uint32_t revision, bool measured_valid)
{
    furnace_hmi_start_proposal_view_t *p = &state.start_proposal;

    (void)memset(p, 0, sizeof(*p));
    p->state = FURNACE_HMI_START_PROPOSAL_OPEN;
    p->transaction_id = transaction;
    p->proposal_revision = revision;
    p->program_id = 7U;
    p->program_revision = 3U;
    p->measured_valid = measured_valid;
    p->measured_decicelsius = 824;
    p->proposed_stage = 2U;
    p->skipped_count = 2U;
    p->skipped[0] = (furnace_hmi_skipped_stage_t){0U, false, 850, 0U};
    p->skipped[1] = (furnace_hmi_skipped_stage_t){1U, true, 0, 30U};
    p->remaining_curing_s = 11400U;
    p->duration_ack_required = true;
    p->recommended_s = 10800U;
    p->maximum_s = 36000U;
    p->warnings_count = 2U;
    p->warnings[0] = 1U;
    p->warnings[1] = 2U;
    state.start_pending_transaction_id = transaction;
    state.start_pending_revision = revision;
}

/* Start on the program's details, through the screens' own confirmation. */
static bool start_from_details(void)
{
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return false;
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, "Controller cure 7"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM)));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM));
    return true;
}

static int start_checks(const char **failure)
{
    furnace_hmi_operator_request_t request;

    (void)memset(&library, 0, sizeof(library));
    library_program(0U, 7U, "Controller cure 7", 6U);
    library.programs[0].revision = 3U;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false) || !start_from_details() ||
        !next_request(FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM, 31U, &request) || request.program_id != 7U ||
        request.program_revision != 3U || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_SENDING_TITLE)) {
        return failed(failure, "Start does not ask the controller for the program and revision shown.", 601);
    }

    /* Proposed: every skipped stage, the estimate, the duration to accept and the warnings. */
    proposal(12U, 2U, true);
    if (!library_answer(31U, FURNACE_HMI_FEEDBACK_PROPOSED, 0U) || !screens.proposal_open ||
        !modal_contains("Start Controller cure 7?") || !modal_contains("82.4") || !modal_contains("stage 3") ||
        !modal_contains("stage 1, Heating to 85.0") || !modal_contains("stage 2, Hold 30 min") ||
        !modal_contains("190 min") || !modal_contains("180 min") || !modal_contains("600 min") ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_WARNING_1) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_WARNING_2) || !no_request()) {
        return failed(failure, "The proposal panel does not show the controller's proposal.", 602);
    }
    if (screens.page == FURNACE_HMI_OPERATOR_PAGE_RUNNING) {
        return failed(failure, "A proposal is shown as a run.", 603);
    }
    /* Verifies: REQ-FUN-018, REQ-FUN-021, TEST-011. A cached valid reading is not live. */
    state.availability = FURNACE_HMI_STATE_AVAILABILITY_STALE;
    if (!update() || !screens.proposal_open ||
        furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM)) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_ALERT_LINK_LOST_DETAIL)) {
        return failed(failure, "A stale proposal still offers Confirm or shows a live reading.", 1101);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM));
    if (!no_request()) {
        return failed(failure, "A late Confirm tap escaped after telemetry went stale.", 1102);
    }
    state.availability = FURNACE_HMI_STATE_AVAILABILITY_UNAVAILABLE;
    if (!update() || !screens.proposal_open ||
        furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM)) || !no_request()) {
        return failed(failure, "Unavailable data permits confirmation.", 1103);
    }
    state.availability = FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    if (!update() || !screens.proposal_open || !modal_contains("82.4") ||
        !furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM)) || !no_request()) {
        return failed(failure, "Restoring live data must wait for an explicit new tap.", 1104);
    }
    state.start_pending_revision = 3U;
    if (!update() || !screens.proposal_open ||
        furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM)) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_10)) {
        return failed(failure, "A replacement announced before its details must block Confirm.", 1105);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM));
    if (!no_request()) {
        return failed(failure, "A superseded proposal was confirmed.", 1106);
    }
    /* A new revision with an invalid temperature: shown as it now is, and Confirm is off. */
    proposal(12U, 3U, false);
    if (!update() || !screens.proposal_open ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_PROPOSAL_MEASURED_INVALID) ||
        furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM)) ||
        !furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CANCEL))) {
        return failed(failure, "A proposal without a valid temperature can be confirmed.", 604);
    }
    proposal(12U, 3U, true);
    if (!update()) {
        return failed(failure, "The proposal could not follow the controller.", 605);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_START_CONFIRM, 32U, &request) || request.transaction_id != 12U ||
        request.proposal_revision != 3U || request.proposed_stage != 2U || request.program_id != 7U ||
        request.program_revision != 3U || request.accepted_duration_s != 11400U) {
        return failed(failure, "Confirm does not name exactly the proposal shown and the duration accepted.", 606);
    }
    /* Refused because the proposal changed: the newest one is shown again, with why. */
    proposal(12U, 4U, true);
    if (!library_answer(32U, FURNACE_HMI_FEEDBACK_REJECTED, 10U) || !screens.proposal_open ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_10) || !no_request()) {
        return failed(failure, "A refused Confirm does not show the proposal again with the reason.", 607);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CANCEL));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_START_CANCEL, 33U, &request) || request.transaction_id != 12U) {
        return failed(failure, "Cancel does not name the transaction.", 608);
    }
    state.start_proposal.state = FURNACE_HMI_START_PROPOSAL_CANCELLED;
    state.start_pending_transaction_id = 0U;
    if (!library_answer(33U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) || screens.modal != NULL || !no_request()) {
        return failed(failure, "A cancelled proposal stays on screen or sends more.", 609);
    }

    /* Withdrawn by the controller: the panel closes and says why. */
    if (!start_from_details() || !next_request(FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM, 34U, &request)) {
        return failed(failure, "Start cannot be asked for again.", 610);
    }
    proposal(14U, 1U, true);
    if (!library_answer(34U, FURNACE_HMI_FEEDBACK_PROPOSED, 0U) || !screens.proposal_open) {
        return failed(failure, "The second proposal is not shown.", 611);
    }
    state.start_proposal.state = FURNACE_HMI_START_PROPOSAL_INVALIDATED;
    state.start_proposal.invalidation_reason = 20U;
    state.start_pending_transaction_id = 0U;
    if (!update() || screens.proposal_open || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_INVALIDATED_TITLE) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_REASON_20)) {
        return failed(failure, "A withdrawn proposal is not said to be withdrawn, with its reason.", 612);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));

    /* A transaction this display has no proposal for: pointed out once, and cancelled on request. */
    (void)memset(&state.start_proposal, 0, sizeof(state.start_proposal));
    state.start_pending_transaction_id = 15U;
    if (!update() || !screens.start_waiting_open || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_WAITING_TITLE) ||
        !no_request()) {
        return failed(failure, "A waiting transaction is not pointed out, or is cancelled by itself.", 613);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_WAITING_CANCEL));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_START_CANCEL, 35U, &request) || request.transaction_id != 15U) {
        return failed(failure, "Cancel of a waiting transaction does not name it.", 614);
    }
    state.start_pending_transaction_id = 0U;
    if (!library_answer(35U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) || screens.modal != NULL) {
        return failed(failure, "The waiting transaction's notice stays after its Cancel.", 615);
    }
    state.start_pending_transaction_id = 16U;
    if (!update() || !screens.start_waiting_open) {
        return failed(failure, "A second waiting transaction is not pointed out.", 616);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_WAITING_KEEP));
    if (!update() || screens.modal != NULL || !no_request()) {
        return failed(failure, "A kept waiting transaction is pointed out again, or cancelled.", 617);
    }
    /* A Start refused because of it: pointed out again. */
    if (!start_from_details() || !next_request(FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM, 36U, &request) ||
        !library_answer(36U, FURNACE_HMI_FEEDBACK_REJECTED, 6U) || !screens.start_waiting_open) {
        return failed(failure, "A Start refused because of a waiting transaction does not point it out.", 618);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_WAITING_KEEP));

    /* Accepted at once (nothing to confirm): the program is the most recent. */
    state.start_pending_transaction_id = 0U;
    if (!start_from_details() || !next_request(FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM, 37U, &request) ||
        !library_answer(37U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) || screens.modal != NULL ||
        screens.recent_count == 0U || screens.quick_launch_recent[0] != 0U) {
        return failed(failure, "An accepted Start does not close, or is not the most recent program.", 619);
    }
    return 0;
}

int furnace_hmi_operator_start_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 600);
    }
    furnace_hmi_probe_settle();
    const int result = start_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* M21-7b review: the controller's library changing under an open editor, dialog or panel. */
static bool open_editor_on(const char *name)
{
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return false;
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, name));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM)));
    return screens.program_editor_active && answer_checks();
}

static void three_programs(void)
{
    (void)memset(&library, 0, sizeof(library));
    library_program(0U, 7U, "Controller cure 7", 4U);
    library_program(1U, 9U, "Second cure", 2U);
    library_program(2U, 11U, "Third cure", 2U);
    library.programs[0].revision = 3U;
}

static int review_checks(const char **failure)
{
    furnace_hmi_operator_request_t request;

    /* The editor holds the program it opened: another revision listed meanwhile changes nothing,
     * and the save names the revision it was edited from (review H2). */
    three_programs();
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false) || !open_editor_on("Controller cure 7")) {
        return failed(failure, "The editor could not be opened.", 801);
    }
    library.programs[0].revision = 4U;
    library.programs[0].stages[0].target_c = 99;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false)) {
        return failed(failure, "The library could not change.", 802);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 51U, &request) || request.program_id != 7U ||
        request.program_revision != 3U || request.program.stages[0].target_c != 40) {
        return failed(failure, "A save names a revision or stages the draft was not made from.", 803);
    }
    if (!library_answer(51U, FURNACE_HMI_FEEDBACK_REJECTED, 3U) || !screens.program_editor_active) {
        return failed(failure, "A save refused for a newer revision closes the draft.", 804);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    /* The library being read again (a new controller session) turns no draft into a new program (H3). */
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_LOADING, 0U, false) ||
        !give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false)) {
        return failed(failure, "The library could not be read again.", 805);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 52U, &request) || request.program_id != 7U ||
        request.program_revision != 3U) {
        return failed(failure, "A draft becomes a new program after the library is read again.", 806);
    }
    /* The answer belongs to that draft: one opened after it stays open (M7). */
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL)));
    if (screens.modal != NULL) {
        furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES));
    }
    if (screens.program_editor_active || !open_editor_on("Second cure") ||
        !library_answer(52U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) || !screens.program_editor_active) {
        return failed(failure, "A save's answer closes another draft.", 807);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL)));

    /* An inexact program is edited from no page (review H4). */
    library.programs[1].inexact = true;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false)) {
        return failed(failure, "The library could not change.", 808);
    }
    screens.selected_program = 1U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES)) {
        return failed(failure, "The stages could not be shown.", 809);
    }
    lv_obj_t *edit = furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM));
    const bool offered = furnace_hmi_probe_enabled(edit);
    furnace_hmi_probe_click(edit);
    if (offered || screens.program_editor_active) {
        return failed(failure, "An inexact program can be edited from its stages.", 810);
    }
    library.programs[1].inexact = false;

    /* Delete programs deletes exactly the programs it named (review H1). */
    three_programs();
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false)) {
        return failed(failure, "The library could not change.", 811);
    }
    screens.settings_tab = 3U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS)) {
        return failed(failure, "Settings could not be shown.", 812);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_PROGRAMS)));
    /* Before Confirm, another display deletes the first and saves a fourth. */
    library.programs[0] = library.programs[1];
    library.programs[1] = library.programs[2];
    library_program(2U, 13U, "Fourth cure", 2U);
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false)) {
        return failed(failure, "The library could not change.", 813);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DELETE_ALL));
    uint32_t deleted[4] = {0U, 0U, 0U, 0U};
    for (uint32_t step = 0U; step < 4U; ++step) {
        if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_DELETE, 53U + step, &request)) {
            break;
        }
        deleted[step] = request.program_id;
        (void)library_answer(53U + step, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    }
    if (deleted[0] != 9U || deleted[1] != 11U || deleted[2] != 0U) {
        return failed(failure, "Delete programs deletes a program it did not name.", 814);
    }
    if (screens.modal != NULL) {
        furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    }

    /* Favourites last through a library briefly unavailable (M5). */
    three_programs();
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false)) {
        return failed(failure, "The library could not change.", 815);
    }
    screens.quick_launch_favourites[0] = 1U;
    screens.favourite_count = 1U;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_UNAVAILABLE, 0U, false) ||
        !give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false) || screens.favourite_count != 1U ||
        screens.quick_launch_favourites[0] != 1U) {
        return failed(failure, "A favourite is lost while the library is unavailable.", 816);
    }

    /* The controller's estimate is the duration shown, not one from an assumed start (PROG-14). */
    library.programs[2].curing_estimate_s = 6000U;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false) || !show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS) ||
        !furnace_hmi_probe_tree_contains(screens.root, "100 min")) {
        return failed(failure, "A program's duration is not the controller's estimate.", 817);
    }

    /* A Start dialog for a revision no longer listed closes (M2). */
    screens.selected_program = 0U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL)) {
        return failed(failure, "The program could not be shown.", 818);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM)));
    library.programs[0].revision = 5U;
    if (screens.modal == NULL || !give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false) ||
        screens.modal != NULL || !no_request()) {
        return failed(failure, "A Start dialog stays open for a revision no longer listed.", 819);
    }

    /* Confirm acts only on the proposal on screen (M1). */
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM)));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_PROGRAM));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_START_PROGRAM, 60U, &request) || request.program_revision != 5U) {
        return failed(failure, "Start does not name the revision shown.", 820);
    }
    proposal(21U, 2U, true);
    if (!library_answer(60U, FURNACE_HMI_FEEDBACK_PROPOSED, 0U) || !screens.proposal_open) {
        return failed(failure, "The proposal is not shown.", 821);
    }
    screens.observation.start_proposal.proposal_revision = 3U; /* newer, not drawn yet */
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_START_CONFIRM));
    if (!no_request()) {
        return failed(failure, "Confirm names a proposal revision that was not on screen.", 822);
    }
    /* Every skipped stage is listed, also eighteen (M3). */
    state.start_proposal.proposal_revision = 4U;
    state.start_proposal.skipped_count = 18U;
    for (uint8_t index = 0U; index < 18U; ++index) {
        state.start_proposal.skipped[index] = (furnace_hmi_skipped_stage_t){index, index % 2U == 1U, 1855, 600U};
    }
    if (!update() || !screens.proposal_open || !modal_contains("stage 18, Hold 600 min")) {
        return failed(failure, "Skipped stages are dropped from the proposal.", 823);
    }
    /* A library change does not close the proposal panel (audit 15). */
    library.programs[0].revision = 6U;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 3U, false) || !screens.proposal_open) {
        return failed(failure, "A library change closes the proposal panel.", 824);
    }
    /* Ended by a session change: said so (M4). */
    state.start_proposal.state = FURNACE_HMI_START_PROPOSAL_ENDED;
    state.start_pending_transaction_id = 0U;
    if (!update() || screens.proposal_open || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_START_ENDED_DETAIL)) {
        return failed(failure, "A proposal ended by a session change disappears without a word.", 825);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    return 0;
}

int furnace_hmi_operator_library_review_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 800);
    }
    furnace_hmi_probe_settle();
    const int result = review_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* ---- M21-7c: the controller's Device log and health ---------------------------------------- */

static furnace_hmi_controller_health_t health_fixture;
static furnace_hmi_controller_history_t history_fixture;

/* Entry `index` of the history fixture, with up to four parameters. */
static void history_entry(uint16_t index, uint8_t log, uint32_t boot, uint64_t mono_ms,
                          uint16_t event, uint8_t severity, uint8_t category, uint8_t params,
                          uint32_t p0, uint32_t p1, uint32_t p2, uint32_t p3)
{
    furnace_hmi_controller_history_entry_t *e = &history_fixture.entries[index];
    const uint32_t values[4] = {p0, p1, p2, p3};

    (void)memset(e, 0, sizeof(*e));
    e->log = log;
    e->log_sequence = 100U + index;
    e->boot_id = boot;
    e->mono_ms = mono_ms;
    e->event_id = event;
    e->severity = severity;
    e->category = category;
    e->param_count = params;
    for (uint8_t i = 0U; i < params && i < 4U; ++i) {
        e->param_types[i] = 6U;
        e->param_values[i] = values[i];
    }
}

static bool give_diagnostics(void)
{
    if (!furnace_hmi_operator_screens_set_diagnostics(&screens, &health_fixture, &history_fixture)) {
        return false;
    }
    furnace_hmi_probe_settle();
    lv_refr_now(NULL);
    return true;
}

static bool open_device_tab(furnace_hmi_ui_string_id_t tab)
{
    if (!show(FURNACE_HMI_OPERATOR_PAGE_DEVICE)) {
        return false;
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(tab)));
    lv_refr_now(NULL);
    return true;
}

/* The Device page's body, beside its category rail (whose names a filter may share). */
static lv_obj_t *device_body(void)
{
    return lv_obj_get_child(screens.content, 1);
}

/* The Device log shows text on one of its pages; it is left on the first page. */
static bool log_shows(const char *text)
{
    bool found = false;

    for (uint8_t page = 0U; page < 4U && !found; ++page) {
        screens.device_page = page;
        found = give_diagnostics() && furnace_hmi_probe_tree_contains(screens.root, text);
    }
    screens.device_page = 0U;
    return give_diagnostics() && found;
}

/* "<format>" filled with one unsigned number, as the screens write it. */
static const char *formatted(furnace_hmi_ui_string_id_t format, unsigned int value)
{
    static char text[96];

    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(format), value);
    return text;
}

static int diagnostics_checks(const char **failure)
{
    char text[128];

    (void)memset(&health_fixture, 0, sizeof(health_fixture));
    (void)memset(&history_fixture, 0, sizeof(history_fixture));
    if (!give_diagnostics() || !open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HEALTH)) {
        return failed(failure, "The Device page has no Health category.", 900);
    }
    if (!page_says(FURNACE_HMI_UI_STRING_HEALTH_NOT_REPORTED)) {
        return failed(failure, "Health not yet reported is not said to be.", 901);
    }
    if (furnace_hmi_operator_screens_take_history_read(&screens, NULL)) {
        return failed(failure, "Health asks for a history read.", 902);
    }
    if (!open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG) ||
        !furnace_hmi_operator_screens_take_history_read(&screens, NULL) ||
        furnace_hmi_operator_screens_take_history_read(&screens, NULL)) {
        return failed(failure, "Opening the Device log does not ask once for the controller's history.", 903);
    }
    if (!page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_NOT_READ) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_UNAVAILABLE)) {
        return failed(failure, "A history not read yet is not said to be.", 904);
    }
    history_fixture.reading = true;
    if (!give_diagnostics() || !page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_READING)) {
        return failed(failure, "A history being read is not said to be.", 905);
    }

    /* Newest first: start 3 (a run and a fault), then start 2. */
    history_fixture.state = FURNACE_HMI_HISTORY_READ;
    history_fixture.reading = false;
    history_fixture.count = 8U;
    history_entry(0U, 2U, 3U, 3723000U, 11U, 0U, 3U, 4U, 1U, 0U, 0U, 12U);
    history_entry(1U, 2U, 3U, 3000000U, 11U, 0U, 3U, 4U, 5U, 1U, 0U, 12U);
    history_entry(2U, 1U, 3U, 2000000U, 12U, 2U, 4U, 4U, 1U, 0U, 3U, 1U); /* class 3, transition 1 */
    history_entry(3U, 1U, 3U, 1000000U, 99U, 0U, 1U, 0U, 0U, 0U, 0U, 0U);
    history_entry(4U, 1U, 2U, 5000U, 30U, 0U, 1U, 1U, 2U, 0U, 0U, 0U);
    history_entry(5U, 1U, 2U, 4000U, 11U, 3U, 3U, 4U, 20U, 0U, 0U, 9U);  /* a faulted run: an alarm */
    history_entry(6U, 1U, 1U, 1000U, 10U, 0U, 1U, 1U, 1U, 0U, 0U, 0U);   /* on a valid clock */
    history_fixture.entries[6].wall_state = 1U;
    history_fixture.entries[6].wall_ms = INT64_C(1795163400000);         /* 2026-11-20 08:30 */
    history_entry(7U, 1U, 1U, 500U, 77U, 7U, 1U, 0U, 0U, 0U, 0U, 0U);    /* unknown event and severity */
    history_fixture.logs[0].truncated = true;
    history_fixture.logs[0].state = FURNACE_HMI_HISTORY_LOG_READ;
    history_fixture.logs[1].state = FURNACE_HMI_HISTORY_LOG_READ;
    history_fixture.logs[2].state = FURNACE_HMI_HISTORY_LOG_UNAVAILABLE;
    if (!give_diagnostics()) {
        return failed(failure, "The history could not be shown.", 906);
    }
    if (!log_shows("Run 12: started") || !log_shows("Run 12, stage 2: target reached") ||
        !log_shows(formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_BOOT_FORMAT, 2U))) {
        return failed(failure, "The controller's entries are not listed with their texts.", 907);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_UNKNOWN_FORMAT), 99U,
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_SEVERITY_0));
    if (!log_shows(text)) {
        return failed(failure, "An unknown event is not listed by its number and severity.", 924);
    }
    (void)snprintf(text, sizeof(text), "%s: %s", furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_1),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_1));
    if (!log_shows(text)) {
        return failed(failure, "A fault entry is not named by the fault and its transition.", 908);
    }
    if (!log_shows(formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_START_HEADING_FORMAT, 3U)) ||
        !log_shows(formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_START_HEADING_FORMAT, 2U)) ||
        !log_shows("+1:02:03")) {
        return failed(failure, "Entries without a clock are not grouped by start with their time since it.", 909);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_UNAVAILABLE_FORMAT),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_NAME_3));
    if (!furnace_hmi_probe_tree_contains(screens.root, text) || !page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_OLDER_NOT_SHOWN)) {
        return failed(failure, "An unavailable log, or older entries not shown, are not said.", 910);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_UNKNOWN_FORMAT), 77U,
                   formatted(FURNACE_HMI_UI_STRING_CTRL_SEVERITY_FORMAT, 7U));
    if (!log_shows(text) || !log_shows("Controller ready") ||
        log_shows("+0:00:01")) { /* on a valid clock: its clock time, not the time since its start */
        return failed(failure, "An unknown severity, or an entry on a valid clock, is not shown as it is.", 922);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LOG_FILTER_ALARMS)));
    lv_refr_now(NULL);
    if (log_shows("Run 12: started") || !log_shows(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_1)) ||
        !log_shows("Run 9: faulted, heating stopped")) {
        return failed(failure, "Alarms does not list only the alarms.", 911);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LOG_FILTER_PROGRAMS)));
    lv_refr_now(NULL);
    /* A faulted run is both a run and an alarm (owner 2026-11-20). */
    if (!log_shows("Run 12: started") || !log_shows("Run 9: faulted, heating stopped") ||
        log_shows(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_1))) {
        return failed(failure, "Programs does not list every run, a faulted one included, or lists more.", 923);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_LOG_FILTER_MAINTENANCE)));
    lv_refr_now(NULL);
    if (!page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_MAINTENANCE_NOT_RECORDED)) {
        return failed(failure, "Maintenance does not say that the controller does not record it.", 912);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_ALL)));
    lv_refr_now(NULL);
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "Run 12: started"));
    if (screens.modal == NULL || !modal_contains(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_NAME_2)) ||
        !modal_contains("+1:02:03")) {
        return failed(failure, "An entry's details do not name its log and time.", 913);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    history_fixture.interrupted = true;
    if (!give_diagnostics() || !page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_NOT_CURRENT)) {
        return failed(failure, "A history not current is not said to be.", 914);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_REFRESH)));
    if (!furnace_hmi_operator_screens_take_history_read(&screens, NULL)) {
        return failed(failure, "Refresh does not ask for the history.", 915);
    }

    /* The health dashboard has its own check (furnace_hmi_operator_health_check, WI-H13-c2). */

    /* M21-7e: the controller's audit of a clock setting and of a refusal, by name. */
    history_fixture.count = 2U;
    history_entry(0U, 3U, 4U, 2000U, 31U, 1U, 4U, 3U, 14U, (uint32_t)-34, 1U, 0U);
    history_entry(1U, 3U, 4U, 1000U, 31U, 0U, 4U, 3U, 13U, 0U, 0U, 0U);
    if (!open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG) || !give_diagnostics() ||
        !log_shows(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_13)) ||
        !log_shows(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_CONFIG_14))) {
        return failed(failure, "A clock setting or its refusal is not listed by name.", 925);
    }

    /*
     * Furnace WI-J12-c: a repeat summary (3) names its source and the changes counted; a storage
     * write class that fails or works again (34) and a log's lost entries (35) by name.
     */
    history_fixture.count = 5U;
    history_entry(0U, 1U, 4U, 5000U, 3U, 2U, 5U, 3U, 14U, 2U, 40U, 0U);
    history_entry(1U, 1U, 4U, 4000U, 3U, 3U, 4U, 3U, 12U, (0U << 16) | 1U, 7U, 0U);
    history_entry(2U, 1U, 4U, 3000U, 34U, 2U, 1U, 3U, 4U, 1U, (uint32_t)-5, 0U);
    history_entry(3U, 1U, 4U, 2000U, 34U, 0U, 1U, 3U, 4U, 0U, 0U, 0U);
    history_entry(4U, 1U, 4U, 1000U, 35U, 1U, 2U, 2U, 9U, 12U, 0U, 0U);
    {
        char source[64];
        char fault[96];
        char saving[96];
        char store_class[64];

        (void)snprintf(source, sizeof(source), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEAT_SENSOR_FORMAT), 2U);
        (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEATS_FORMAT), source, 40U);
        (void)snprintf(fault, sizeof(fault), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_REPEATS_FORMAT),
                       furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_1), 7U);
        if (!give_diagnostics() || !log_shows(text) || !log_shows(fault)) {
            return failed(failure, "A repeat summary does not name its source and the changes counted.", 926);
        }
        (void)snprintf(store_class, sizeof(store_class), "%s", furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_4));
        (void)snprintf(saving, sizeof(saving), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_STORAGE_FAILING_FORMAT), store_class);
        (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_STORAGE_OK_FORMAT), store_class);
        if (!log_shows(saving) || !log_shows(text)) {
            return failed(failure, "A failing or recovered storage write is not listed by its class.", 927);
        }
        (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_LOG_LOST_FORMAT), 12U,
                       furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_STORE_CLASS_8));
        if (!log_shows(text)) {
            return failed(failure, "A log's lost entries are not listed with the log's name.", 928);
        }
    }
    return 0;
}

int furnace_hmi_operator_diagnostics_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 899);
    }
    furnace_hmi_probe_settle();
    const int result = diagnostics_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* ---- WI-H13-c2: the health dashboard -------------------------------------------------------- */

static furnace_hmi_controller_conditions_t conditions_fixture;

static bool give_health(void)
{
    if (!furnace_hmi_operator_screens_set_conditions(&screens, &conditions_fixture)) {
        return false;
    }
    return give_diagnostics();
}

/* "<part>: <state>", as a section names its worst part. */
static const char *part_state(furnace_hmi_ui_string_id_t part, furnace_hmi_ui_string_id_t health_state)
{
    static char text[96];

    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_PART_FORMAT),
                   furnace_hmi_ui_string(part), furnace_hmi_ui_string(health_state));
    return text;
}

static bool says(const char *text)
{
    lv_refr_now(NULL);
    return furnace_hmi_probe_tree_contains(screens.root, text);
}

/* The first label whose text contains `text`. */
static const lv_obj_t *label_containing(const lv_obj_t *object, const char *text)
{
    if (lv_obj_check_type(object, &lv_label_class) && strstr(lv_label_get_text(object), text) != NULL) {
        return object;
    }
    for (uint32_t i = 0U; i < lv_obj_get_child_count(object); ++i) {
        const lv_obj_t *found = label_containing(lv_obj_get_child(object, (int32_t)i), text);

        if (found != NULL) {
            return found;
        }
    }
    return NULL;
}

/* Opens a section from the dashboard by its name. */
static bool open_section(furnace_hmi_ui_string_id_t section)
{
    /* In the body: "Maintenance" also names a Device category. */
    lv_obj_t *card = furnace_hmi_probe_card_with_text(device_body(), furnace_hmi_ui_string(section));

    if (card == NULL) {
        return false;
    }
    furnace_hmi_probe_click(card);
    lv_refr_now(NULL);
    return true;
}

static bool section_back(void)
{
    lv_obj_t *back = furnace_hmi_probe_button_with_text(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK));

    if (back == NULL) {
        return false;
    }
    furnace_hmi_probe_click(back);
    lv_refr_now(NULL);
    return true;
}

/* Every subsystem the controller reports, with a FAULT in Runtime and WARNINGs elsewhere. */
static void health_dashboard_fixture(void)
{
    (void)memset(&health_fixture, 0, sizeof(health_fixture));
    health_fixture.valid = true;
    health_fixture.current = true;
    health_fixture.overall = FURNACE_HMI_HEALTH_FAULT;
    health_fixture.uptime_ms = 3723000U;
    health_fixture.boot_count = 7U;
    health_fixture.reset_cause_known = true;
    health_fixture.reset_cause = 0x2U;
    health_fixture.subsystem_count = 14U; /* wire 0.18 (furnace WI-J12) */
    health_fixture.subsystems[0] = (furnace_hmi_controller_subsystem_t){1U, FURNACE_HMI_HEALTH_WARNING, 3U};
    health_fixture.subsystems[1] = (furnace_hmi_controller_subsystem_t){2U, FURNACE_HMI_HEALTH_OK, 0x5U};
    health_fixture.subsystems[2] = (furnace_hmi_controller_subsystem_t){3U, FURNACE_HMI_HEALTH_UNKNOWN, 0U};
    health_fixture.subsystems[3] = (furnace_hmi_controller_subsystem_t){4U, FURNACE_HMI_HEALTH_WARNING, 0xDU};
    health_fixture.subsystems[4] = (furnace_hmi_controller_subsystem_t){5U, FURNACE_HMI_HEALTH_FAULT, 0x3U};
    health_fixture.subsystems[5] = (furnace_hmi_controller_subsystem_t){6U, FURNACE_HMI_HEALTH_OK, 0U};
    health_fixture.subsystems[6] = (furnace_hmi_controller_subsystem_t){7U, FURNACE_HMI_HEALTH_WARNING, 0x4U};
    health_fixture.subsystems[7] = (furnace_hmi_controller_subsystem_t){8U, FURNACE_HMI_HEALTH_OK, 0x201U};
    health_fixture.subsystems[8] = (furnace_hmi_controller_subsystem_t){9U, FURNACE_HMI_HEALTH_OK, 0U};
    health_fixture.subsystems[9] = (furnace_hmi_controller_subsystem_t){10U, FURNACE_HMI_HEALTH_WARNING, 0x01000002U};
    /* Sensor channels valid; contactor commanded on, 5 closes; the fan's writes failed twice; an unusual reset. */
    health_fixture.subsystems[10] = (furnace_hmi_controller_subsystem_t){11U, FURNACE_HMI_HEALTH_OK, 0x2U};
    health_fixture.subsystems[11] = (furnace_hmi_controller_subsystem_t){12U, FURNACE_HMI_HEALTH_UNKNOWN, 0x2U | (5U << 16)};
    health_fixture.subsystems[12] = (furnace_hmi_controller_subsystem_t){13U, FURNACE_HMI_HEALTH_FAULT, 0x5U | (2U << 16)};
    health_fixture.subsystems[13] = (furnace_hmi_controller_subsystem_t){14U, FURNACE_HMI_HEALTH_WARNING, 0x6U};
    health_fixture.faults_active = 1U;
    health_fixture.faults_latched = 2U;
    health_fixture.faults_unacknowledged = 3U;
    health_fixture.service_valid = true;
    health_fixture.service_s = 7200U;
    health_fixture.retries = 4U;
    health_fixture.uart_available = true;
    health_fixture.uart_rx_dropped = 7U;
    health_fixture.uart_tx_dropped = 5U;
    health_fixture.uart_line_errors = 3U;

    (void)memset(&conditions_fixture, 0, sizeof(conditions_fixture));
    conditions_fixture.status_known = true;
    conditions_fixture.measurement_state = 1U; /* QUALIFIED */
    conditions_fixture.storage = 1U;
    conditions_fixture.log_persistent = true;
    conditions_fixture.store_readiness = 3U; /* READY */
    conditions_fixture.link = FURNACE_HMI_STATE_AVAILABILITY_CURRENT;
    conditions_fixture.protocol_known = true;
    conditions_fixture.protocol_minor = 20U;
    conditions_fixture.frames_dropped = 2U;
    conditions_fixture.frames_ignored = 1U;
}

static int health_checks(const char **failure)
{
    char text[160];

    health_dashboard_fixture();
    if (!give_health() || !open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HEALTH)) {
        return failed(failure, "The Device page has no Health category.", 1100);
    }
    (void)snprintf(text, sizeof(text), "%s: %s", furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_TITLE),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_STATE_3));
    if (!says(text) || !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_FAULTS_FORMAT, 1U))) {
        return failed(failure, "The overall state or the fault counts are not shown.", 1101);
    }
    for (furnace_hmi_ui_string_id_t s = FURNACE_HMI_UI_STRING_HEALTH_SECTION_1; s <= FURNACE_HMI_UI_STRING_HEALTH_SECTION_6;
         s++) {
        if (furnace_hmi_probe_card_with_text(device_body(), furnace_hmi_ui_string(s)) == NULL) {
            return failed(failure, "A section of the dashboard is missing.", 1102);
        }
    }
    if (page_says(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_8)) {
        return failed(failure, "The dashboard lists every subsystem instead of its sections.", 1103);
    }
    /* A section is its worst part, ranked FAULT, WARNING, UNKNOWN, OK, and names it. */
    if (!says(part_state(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_5, FURNACE_HMI_UI_STRING_HEALTH_STATE_3)) ||
        !says(part_state(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_7, FURNACE_HMI_UI_STRING_HEALTH_STATE_2))) {
        return failed(failure, "A section does not name its worst part.", 1104);
    }
    if (!page_says(FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_1) ||
        !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_SERVICE_FORMAT, 2U))) {
        return failed(failure, "Sensors or Maintenance do not show the measurement or the service hours.", 1105);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_CONNECTED_FORMAT), 0U, 20U);
    if (!says(text)) {
        return failed(failure, "Communication does not show this display's connection.", 1106);
    }

    /* Runtime: every part with its decoded detail, the uptime and the reset cause. */
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_2)) {
        return failed(failure, "Runtime is not a card on the dashboard.", 1124);
    }
    if (furnace_hmi_probe_button_with_text(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK)) == NULL) {
        return failed(failure, "Runtime does not open its details with Back.", 1107);
    }
    if (!page_says(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_1) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_8) ||
        !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_DETAIL_SKIPPED_FORMAT, 3U)) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_THREAD_STALLED) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_THREAD_NOT_JUDGED)) {
        return failed(failure, "Runtime does not list its parts with their details.", 1108);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_STACK_LOW_FORMAT),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_THREAD_RUNNING));
    if (!says(text)) {
        return failed(failure, "A low stack margin is not said.", 1109);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_LIST_FORMAT),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_CONFIG_1),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_SETTINGS_2));
    if (!says(text)) {
        return failed(failure, "The configuration detail is not decoded.", 1110);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_UPTIME_FORMAT), 1U, 2U);
    if (!says(text) || !says("0x2")) {
        return failed(failure, "Runtime does not show the uptime or the reset cause.", 1111);
    }
    /* Wire 0.18 (furnace WI-J12): the watchdog row with this start's reset cause, in place of the fact. */
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_WATCHDOG_RESET_UNUSUAL_FORMAT), 0x2U);
    if (!page_says(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_14) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_WATCHDOG_NONE) ||
        !says(text)) {
        return failed(failure, "Runtime does not show the watchdog with an unusual reset.", 1132);
    }
    if (!section_back() || furnace_hmi_probe_card_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_SECTION_1)) == NULL) {
        return failed(failure, "Back does not return to the dashboard.", 1112);
    }

    /* Outputs: its worst part on the card; commanded outputs, contactor closes, failed fan writes, no feedback. */
    if (!says(part_state(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_13, FURNACE_HMI_UI_STRING_HEALTH_STATE_3))) {
        return failed(failure, "The Outputs card does not name its worst part.", 1133);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_ACTUATOR_COMMANDED_FORMAT),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_OFF), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_ON));
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_6) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_12) ||
        !says(text) || !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_ACTUATOR_CLOSES_FORMAT, 5U)) ||
        !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_FAN_FAILURES_FORMAT, 2U)) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_NO_FEEDBACK)) {
        return failed(failure, "Outputs does not decode the heater outputs and the fan.", 1134);
    }
    (void)section_back();

    /* Sensors: the controller's sensor channels; a trip under a qualified measurement is never shown as fine. */
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_1) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_11) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_SENSORS_STATE_2)) {
        return failed(failure, "Sensors does not show the controller's sensor channels.", 1135);
    }
    (void)section_back();
    health_fixture.subsystems[10] = (furnace_hmi_controller_subsystem_t){11U, FURNACE_HMI_HEALTH_FAULT,
                                                                         0x2U | (0x8U << 8) | (1UL << 24)};
    if (!give_health() || !says(part_state(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_11, FURNACE_HMI_UI_STRING_HEALTH_STATE_3))) {
        return failed(failure, "A sensor-channel fault under a qualified measurement leaves the Sensors card fine.", 1136);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_SENSORS_FAULTED_FORMAT), "3");
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_1) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_SENSORS_TRIPPED) ||
        !says(text)) {
        return failed(failure, "Sensors does not decode a trip and the faulted channels.", 1137);
    }
    (void)section_back();
    health_fixture.subsystems[10] = (furnace_hmi_controller_subsystem_t){11U, FURNACE_HMI_HEALTH_OK, 0x2U};

    /* Communication: the controller's view of the link apart from this display's. */
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_LINK_DETAIL_FORMAT), 2U, 0U, 0U, 1U);
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_3) || !says(text) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_CONNECTION)) {
        return failed(failure, "Communication does not decode the controller's link counts or show this display.", 1113);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_DISPLAY_ERRORS_FORMAT), 2U, 1U, 0U, 0U);
    if (!says(text) || !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_COUNT_FORMAT, 4U))) {
        return failed(failure, "This display's link errors or repeated reads are not shown.", 1114);
    }
    (void)section_back();

    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_UART_FORMAT), 7U, 5U, 3U);
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_3) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_UART) || !says(text)) {
        return failed(failure, "Controller UART support counts missing or conflated with LINK.", 1191);
    }
    (void)section_back();

    /* Storage and recording: decoded flags, the fault record store, recording not yet read. */
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_4) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_2) ||
        !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_DETAIL_LOST_FORMAT, 0U)) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_STORE_3) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_RECORDING_NOT_READ)) {
        return failed(failure, "Storage and recording does not show its parts, the store or the recording.", 1115);
    }
    if (!furnace_hmi_operator_screens_take_recording_read(&screens)) {
        return failed(failure, "Storage and recording does not ask for recording settings not read.", 1116);
    }
    (void)section_back();

    /* Maintenance: facts only, the service interval said not reported. */
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_5) || !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_COUNT_FORMAT, 7U)) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_SERVICE_INTERVAL_NOT_REPORTED)) {
        return failed(failure, "Maintenance does not show the starts or say the interval is not reported.", 1117);
    }
    (void)section_back();

    /* Review F1: a qualified measurement with the controller's warning still active is no OK. */
    conditions_fixture.warning_active = true;
    if (!give_health() || !page_says(FURNACE_HMI_UI_STRING_HEALTH_WARNING_ACTIVE) ||
        furnace_hmi_probe_label_with_text(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_1)) != NULL) {
        return failed(failure, "A qualified measurement under an active warning is shown as qualified.", 1127);
    }
    conditions_fixture.warning_active = false;

    /* Review F2: Sensors follows the status, not only the next health report. */
    if (!give_health() || !open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_1)) {
        return failed(failure, "Sensors does not open.", 1128);
    }
    state.current_temperature_c.value = 87;
    if (!furnace_hmi_operator_screens_update(&screens, &state) ||
        !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_TEMPERATURE_FORMAT, 87U))) {
        return failed(failure, "Sensors keeps the temperature of the last health report.", 1129);
    }
    state.current_temperature_c.value = 25;
    (void)furnace_hmi_operator_screens_update(&screens, &state);
    (void)section_back();

    /* Review F3: a FAULT-level storage flag is named before the warnings, so it is never cut off. */
    health_fixture.subsystems[6].detail = 0x7FU;
    if (!give_health() || !open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_4)) {
        return failed(failure, "Storage and recording does not open.", 1130);
    }
    {
        const lv_obj_t *label = label_containing(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_0));
        const char *flags = label != NULL ? lv_label_get_text(label) : "";

        const char *fault = strstr(flags, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_4));
        const char *warning = strstr(flags, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_STORAGE_FLAG_2));

        /* The warnings may be cut off; the FAULT-level flags may not. */
        if (fault == NULL || (warning != NULL && warning < fault)) {
            return failed(failure, "A FAULT-level storage flag is not named before the warnings.", 1131);
        }
    }
    health_fixture.subsystems[6].detail = 0x4U;
    (void)section_back();

    /* Sensors: the measurement state; per-sensor data not reported, never healthy. */
    conditions_fixture.measurement_state = 4U; /* INVALID */
    if (!give_health() || !page_says(FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_4) ||
        !open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_1) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_EACH_SENSOR_NOT_REPORTED)) {
        return failed(failure, "Sensors do not show an invalid measurement, or call per-sensor data known.", 1118);
    }
    /* A sensor-channel fault is a current measurement fault (fault 3, the client's sensor kind). */
    state.faults_known = true;
    state.fault_count = 1U;
    state.fault_total = 1U;
    state.faults[0].fault_id = 3U;
    state.faults[0].active = true;
    if (!furnace_hmi_operator_screens_update(&screens, &state) || !give_health() ||
        !says(formatted(FURNACE_HMI_UI_STRING_HEALTH_SENSOR_FAULTS_FORMAT, 1U))) {
        return failed(failure, "A current sensor fault is not counted.", 1125);
    }
    state.fault_total = 3U;
    state.faults[0].fault_id = 16U;
    if (!furnace_hmi_operator_screens_update(&screens, &state) || !give_health() ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_NOT_KNOWN)) {
        return failed(failure, "Measurement faults are called none from part of the fault list.", 1126);
    }
    state.faults_known = false;
    state.fault_count = 0U;
    state.fault_total = 0U;
    (void)furnace_hmi_operator_screens_update(&screens, &state);
    (void)section_back();
    conditions_fixture.status_known = false;
    if (!give_health() || !page_says(FURNACE_HMI_UI_STRING_HEALTH_MEASUREMENT_0)) {
        return failed(failure, "A measurement without a status is not shown as not known.", 1119);
    }

    /* A part the controller did not report is unknown, never healthy. */
    health_fixture.subsystem_count = 3U;
    health_fixture.subsystems[2] = (furnace_hmi_controller_subsystem_t){9U, FURNACE_HMI_HEALTH_OK, 0U};
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_PART_MORE_FORMAT),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_SUBSYSTEM_7),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_STATE_0), 1U);
    if (!give_health() || !says(text)) { /* Storage and Recorder not reported, the event log OK */
        return failed(failure, "A part not reported is not shown as unknown.", 1120);
    }
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_4) || !page_says(FURNACE_HMI_UI_STRING_HEALTH_PART_NOT_REPORTED)) {
        return failed(failure, "A part not reported is not said to be in its section.", 1121);
    }
    (void)section_back();

    /* Stale and unknown service hours. */
    health_fixture.current = false;
    health_fixture.service_valid = false;
    if (!give_health() || !page_says(FURNACE_HMI_UI_STRING_HEALTH_STALE) ||
        !page_says(FURNACE_HMI_UI_STRING_HEALTH_SERVICE_UNKNOWN)) {
        return failed(failure, "Stale health, or unknown service hours, are not said.", 1122);
    }
    /* Leaving the tab closes a section. */
    if (!open_section(FURNACE_HMI_UI_STRING_HEALTH_SECTION_2) || !open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG) ||
        !open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_HEALTH) ||
        furnace_hmi_probe_card_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_HEALTH_SECTION_1)) == NULL) {
        return failed(failure, "A section stays open after leaving Health.", 1123);
    }
    return 0;
}

int furnace_hmi_operator_health_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content));
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 1099);
    }
    furnace_hmi_probe_settle();
    const int result = health_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* ---- WI-H13-c: the Device log's filters, summary and fault details --------------------------- */

#define FILTER_NOW_MS INT64_C(1796040000000) /* 2026-11-30 12:00 UTC */
#define FILTER_HOUR_MS INT64_C(3600000)

/* A run entry (event 11) of run `run` with event code `code`, dated `hours_ago` before now. */
static void filter_run_entry(uint16_t index, uint32_t boot, uint64_t mono_ms, uint32_t code, uint32_t run,
                             uint8_t severity, int64_t hours_ago)
{
    history_entry(index, severity >= 2U ? 1U : 2U, boot, mono_ms, 11U, severity, 3U, 4U, code, 0U, 0U, run);
    history_fixture.entries[index].wall_state = 1U;
    history_fixture.entries[index].wall_ms = FILTER_NOW_MS - hours_ago * FILTER_HOUR_MS;
}

/* A fault entry (event 12): sensor fault 3 of channel 1 became active, critical, heating stopped, 123.4. */
static void filter_fault_entry(uint16_t index, uint64_t mono_ms, int64_t hours_ago)
{
    static const uint32_t values[8] = {3U, 1U, 3U, 1U, 1U, 2U, 1234U, 17U};
    furnace_hmi_controller_history_entry_t *e = &history_fixture.entries[index];

    history_entry(index, 1U, 3U, mono_ms, 12U, 2U, 4U, 0U, 0U, 0U, 0U, 0U);
    e->param_count = 8U;
    for (uint8_t i = 0U; i < 8U; ++i) {
        e->param_types[i] = 6U;
        e->param_values[i] = values[i];
    }
    e->wall_state = 1U;
    e->wall_ms = FILTER_NOW_MS - hours_ago * FILTER_HOUR_MS;
}

/* Newest first: start 3 (run 12 with a sensor fault twice, run 11), then start 2 (run 9 faulted). */
static void filter_history(void)
{
    (void)memset(&history_fixture, 0, sizeof(history_fixture));
    history_fixture.state = FURNACE_HMI_HISTORY_READ;
    for (uint8_t log = 0U; log < 3U; ++log) {
        history_fixture.logs[log].state = FURNACE_HMI_HISTORY_LOG_READ;
    }
    history_fixture.count = 8U;
    filter_run_entry(0U, 3U, 9000000U, 18U, 12U, 0U, 1);  /* Run 12: completed */
    filter_fault_entry(1U, 8000000U, 2);
    filter_fault_entry(2U, 7000000U, 3);
    filter_run_entry(3U, 3U, 6000000U, 1U, 12U, 0U, 4);   /* Run 12: started */
    filter_run_entry(4U, 3U, 5000000U, 1U, 11U, 0U, 72);  /* Run 11: started, three days ago */
    filter_run_entry(5U, 2U, 4000U, 20U, 9U, 3U, 240);    /* Run 9: faulted, ten days ago */
    filter_run_entry(6U, 2U, 3000U, 1U, 9U, 0U, 240);     /* Run 9: started */
    history_entry(7U, 1U, 2U, 1000U, 30U, 0U, 1U, 1U, 2U, 0U, 0U, 0U); /* a boot record, no date */
    (void)memset(&health_fixture, 0, sizeof(health_fixture));
    health_fixture.valid = true;
    health_fixture.current = true;
    health_fixture.boot_count = 3U;
}

static bool click_in(lv_obj_t *parent, const char *text)
{
    lv_obj_t *button = parent != NULL ? furnace_hmi_probe_button_with_text(parent, text) : NULL;

    if (button == NULL) {
        return false;
    }
    furnace_hmi_probe_click(button);
    lv_refr_now(NULL);
    return true;
}

static bool click_text(lv_obj_t *parent, furnace_hmi_ui_string_id_t id)
{
    return click_in(parent, furnace_hmi_ui_string(id));
}

/* Open Filters, tap each choice given (NULL ends), Apply; the read asked for is in *asked. */
static bool apply_filters(furnace_hmi_history_filter_t *asked, const char *first, const char *second)
{
    (void)furnace_hmi_operator_screens_take_history_read(&screens, NULL);
    if (!click_text(device_body(), FURNACE_HMI_UI_STRING_CTRL_LOG_FILTERS) || screens.modal == NULL ||
        (first != NULL && !click_in(screens.modal, first)) || (second != NULL && !click_in(screens.modal, second)) ||
        !click_text(screens.modal, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_APPLY) || screens.modal != NULL) {
        return false;
    }
    (void)memset(asked, 0xA5, sizeof(*asked));
    return furnace_hmi_operator_screens_take_history_read(&screens, asked) && give_diagnostics();
}

static bool clear_filters(furnace_hmi_history_filter_t *asked)
{
    (void)furnace_hmi_operator_screens_take_history_read(&screens, NULL);
    if (!click_text(device_body(), FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_CLEAR)) {
        return false;
    }
    (void)memset(asked, 0xA5, sizeof(*asked));
    return furnace_hmi_operator_screens_take_history_read(&screens, asked) && give_diagnostics();
}

static bool filter_is(const furnace_hmi_history_filter_t *f, uint8_t severity, uint32_t boot, uint64_t from_ms,
                      uint64_t to_ms)
{
    return f->min_severity == severity && f->boot_id == boot && f->from_ms == from_ms && f->to_ms == to_ms;
}

static int log_filter_checks(const char **failure)
{
    static const furnace_hmi_operator_controller_clock_t clock = {.reported = true, .set = true, .wall_ms = FILTER_NOW_MS};
    furnace_hmi_history_filter_t asked;
    char text[160];
    char fault[96];

    filter_history();
    if (!furnace_hmi_operator_screens_set_clock(&screens, &clock) || !give_diagnostics() ||
        !open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG) || !give_diagnostics()) {
        return failed(failure, "The Device log could not be opened.", 1400);
    }
    if (!log_shows("Run 12: started") || !log_shows("Run 9: started") ||
        page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_CLEAR)) {
        return failed(failure, "Without filters, every entry is not listed, or Clear is offered.", 1401);
    }

    /* Severity: asked of the controller and judged on what is shown. */
    if (!apply_filters(&asked, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_SEVERITY_2), NULL) ||
        !filter_is(&asked, 2U, 0U, 0U, 0U)) {
        return failed(failure, "Error or above does not ask the controller for errors and above.", 1402);
    }
    (void)snprintf(fault, sizeof(fault), "%s: %s", furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_3),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_1));
    if (!log_shows(fault) || !log_shows("Run 9: faulted, heating stopped") || log_shows("Run 12: started")) {
        return failed(failure, "Error or above does not list only errors and critical entries.", 1403);
    }
    if (!page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_CLEAR) ||
        !furnace_hmi_probe_tree_contains(device_body(), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_SEVERITY_2))) {
        return failed(failure, "The filters in use are not named above the list, with Clear.", 1404);
    }
    if (!clear_filters(&asked) || !filter_is(&asked, 0U, 0U, 0U, 0U) || !log_shows("Run 12: started") ||
        page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_CLEAR)) {
        return failed(failure, "Clear does not read the whole history again and list everything.", 1405);
    }

    /* Controller start: this one and an earlier one, by the starts the history holds. */
    if (!apply_filters(&asked, formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_START_FORMAT, 2U), NULL) ||
        !filter_is(&asked, 0U, 2U, 0U, 0U)) {
        return failed(failure, "An earlier controller start is not asked of the controller.", 1406);
    }
    if (!log_shows("Run 9: started") || log_shows("Run 12: started")) {
        return failed(failure, "A controller start does not list only its entries.", 1407);
    }
    if (!clear_filters(&asked) ||
        !apply_filters(&asked, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_START_THIS), NULL) ||
        !filter_is(&asked, 0U, 3U, 0U, 0U) || log_shows("Run 9: started") || !log_shows("Run 11: started")) {
        return failed(failure, "This start is not the start the controller reports.", 1408);
    }

    /* Run: from its first entry until the next run starts, in its controller start. */
    if (!clear_filters(&asked) ||
        !apply_filters(&asked, formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_RUN_FORMAT, 11U), NULL) ||
        !filter_is(&asked, 0U, 3U, 5000000U, 5999999U)) {
        return failed(failure, "A run is not asked as its start and its time until the next run.", 1409);
    }
    if (!log_shows("Run 11: started") || log_shows("Run 12: started") || log_shows(fault)) {
        return failed(failure, "A run does not list only its entries.", 1410);
    }
    if (!clear_filters(&asked) ||
        !apply_filters(&asked, formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_RUN_FORMAT, 12U), NULL) ||
        !filter_is(&asked, 0U, 3U, 6000000U, UINT64_MAX) || !log_shows(fault) || !log_shows("Run 12: completed")) {
        return failed(failure, "The newest run does not reach to the newest entries.", 1411);
    }

    /* Period: judged by the screens on the controller's clock; undated entries left out and said. */
    if (!clear_filters(&asked) ||
        !apply_filters(&asked, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_PERIOD_1), NULL) ||
        !filter_is(&asked, 0U, 0U, 0U, 0U)) {
        return failed(failure, "A period is asked of the controller, which knows only monotonic ranges.", 1412);
    }
    if (!log_shows("Run 12: started") || log_shows("Run 11: started") ||
        log_shows(formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_BOOT_FORMAT, 2U)) ||
        !page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_UNDATED)) {
        return failed(failure, "The last 24 hours do not list only the last day's entries, undated ones said.", 1413);
    }

    /* Summary: each event once with its count; its entries on a tap. */
    if (!clear_filters(&asked) || !click_text(device_body(), FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY)) {
        return failed(failure, "The Device log has no Summary.", 1414);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY_ROW_FORMAT), fault, 2U);
    if (!log_shows(text) || log_shows("Run 12: started")) {
        return failed(failure, "Summary does not count repeats of one event, or names a run.", 1415);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, text));
    lv_refr_now(NULL);
    if (screens.modal == NULL || !modal_contains(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_SEVERITY_2)) ||
        !click_text(screens.modal, FURNACE_HMI_UI_STRING_CTRL_LOG_SUMMARY_SHOW) || !give_diagnostics()) {
        return failed(failure, "A summarized event's details do not offer its entries.", 1416);
    }
    if (!log_shows(fault) || log_shows("Run 12: started") || !page_says(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_CLEAR)) {
        return failed(failure, "Show entries does not list only that event's entries, with Clear.", 1417);
    }

    /* Fault details: class, consequence, the recorded value, and whether it is a current fault. */
    state.faults_known = true;
    state.fault_count = 1U;
    state.fault_total = 1U;
    state.faults[0] = (furnace_hmi_fault_entry_t){.fault_id = 3U, .source = 1U, .active = true, .occurrences = 4U};
    if (!furnace_hmi_operator_screens_update(&screens, &state) || !clear_filters(&asked)) {
        return failed(failure, "The fault list could not be given.", 1418);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, fault));
    lv_refr_now(NULL);
    if (screens.modal == NULL || !modal_contains(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_FAULT_CLASS_3)) ||
        !modal_contains(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_FAULT_CONSEQUENCE_1)) ||
        !modal_contains(formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_ACTIVE_FORMAT, 4U))) {
        return failed(failure, "A fault entry's details do not give its class, consequence and current state.", 1419);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    /* Review 1: an outdated list, or one this HMI holds only in part, cannot say the fault is not current. */
    state.faults_outdated = true;
    if (!furnace_hmi_operator_screens_update(&screens, &state) || !give_diagnostics()) {
        return failed(failure, "The fault list could not be marked outdated.", 1422);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, fault));
    lv_refr_now(NULL);
    if (screens.modal == NULL || !modal_contains(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_UNKNOWN))) {
        return failed(failure, "An outdated fault list is used for a fault's current state.", 1423);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    state.faults_outdated = false;
    state.faults[0].fault_id = 7U; /* the listed entry is another fault; the controller lists more */
    state.fault_total = 20U;
    if (!furnace_hmi_operator_screens_update(&screens, &state) || !give_diagnostics()) {
        return failed(failure, "The partial fault list could not be given.", 1424);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, fault));
    lv_refr_now(NULL);
    if (screens.modal == NULL || !modal_contains(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_UNKNOWN))) {
        return failed(failure, "A fault missing from a partial list is called not current.", 1425);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    state.fault_count = 0U;
    state.fault_total = 0U;
    if (!furnace_hmi_operator_screens_update(&screens, &state) || !give_diagnostics()) {
        return failed(failure, "The fault list could not be emptied.", 1420);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, fault));
    lv_refr_now(NULL);
    if (screens.modal == NULL || !modal_contains(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_NOW_NONE))) {
        return failed(failure, "A fault no longer current is not said to be historical.", 1421);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    return 0;
}

/* The labs' content: simulated answers, a valid clock and a short simulated log, newest first. */
static void lab_content(void)
{
    static const furnace_hmi_operator_clock_t now = {2026U, 11U, 30U, 12U, 0U};
    const int32_t minute = furnace_hmi_operator_clock_minute(&now);
    static const struct {
        int32_t ago;
        uint8_t type;
        uint8_t fault;
    } events[] = {
        {60, FURNACE_HMI_OPERATOR_LOG_PROGRAM_COMPLETED, 0U},
        {200, FURNACE_HMI_OPERATOR_LOG_PROGRAM_STARTED, 0U},
        {3000, FURNACE_HMI_OPERATOR_LOG_ALARM, FURNACE_HMI_FAULT_KIND_OVER_TEMPERATURE},
        {3100, FURNACE_HMI_OPERATOR_LOG_PROGRAM_STARTED, 0U},
        {20000, FURNACE_HMI_OPERATOR_LOG_LINK_LOST, 0U},
    };

    (void)memset(&content, 0, sizeof(content));
    content.simulated_responses = true;
    content.clock = now;
    content.clock_known = true;
    content.log_known = true;
    for (size_t i = 0U; i < sizeof(events) / sizeof(events[0]); ++i) {
        furnace_hmi_operator_log_event_t *e = &content.log_events[content.log_count++];

        e->minute = minute - events[i].ago;
        e->type = events[i].type;
        e->fault = events[i].fault;
        e->program = UINT8_MAX;
        (void)snprintf(e->name, sizeof(e->name), "Lab program");
    }
}

/* The labs: the simulated history has fault entries and two controller starts to filter by. */
static int log_filter_lab_checks(const char **failure)
{
    char fault[96];

    if (!open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG) ||
        !click_text(device_body(), FURNACE_HMI_UI_STRING_CTRL_LOG_FILTERS) || screens.modal == NULL ||
        !modal_contains(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_START_THIS)) ||
        !modal_contains(formatted(FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_START_FORMAT, 41U))) {
        return failed(failure, "The labs' Filters do not offer the simulated controller starts.", 1430);
    }
    if (!click_text(screens.modal, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_SEVERITY_2) ||
        !click_text(screens.modal, FURNACE_HMI_UI_STRING_CTRL_LOG_FILTER_APPLY)) {
        return failed(failure, "The labs' Filters could not be applied.", 1431);
    }
    (void)snprintf(fault, sizeof(fault), "%s: %s", furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_FAULT_16),
                   furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_CTRL_LOG_FAULT_TRANSITION_1));
    if (!log_shows(fault)) {
        return failed(failure, "The labs' simulated alarm has no controller fault entry.", 1432);
    }
    return 0;
}

int furnace_hmi_operator_log_filters_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content)); /* a controller */
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 1399);
    }
    furnace_hmi_probe_settle();
    int result = log_filter_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    if (result != 0) {
        return result;
    }
    lab_content();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The lab screens could not be created.", 1429);
    }
    furnace_hmi_probe_settle();
    result = log_filter_lab_checks(failure);
    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* ---- M21-7d: the controller's limits and the planning reference ---------------------------- */

/* One program of the given Heating targets (whole degrees) at 1.0 C/min, and a Hold when hold > 0. */
static void program_of_targets(uint8_t slot, uint32_t id, const char *name, const int32_t *targets,
                               uint8_t count, int32_t hold)
{
    furnace_hmi_operator_program_t *program = &library.programs[slot];

    (void)memset(program, 0, sizeof(*program));
    program->present = true;
    program->id = id;
    program->revision = 1U;
    (void)snprintf(program->name, sizeof(program->name), "%s", name);
    for (uint8_t index = 0U; index < count; ++index) {
        program->stages[index] = (furnace_hmi_operator_program_stage_t){
            FURNACE_HMI_OPERATOR_STAGE_HEATING, targets[index], 10, 10};
    }
    program->stage_count = count;
    if (hold > 0) {
        program->stages[count] = (furnace_hmi_operator_program_stage_t){
            FURNACE_HMI_OPERATOR_STAGE_HOLD, targets[count - 1U], 0, hold};
        program->stage_count = (uint8_t)(count + 1U);
    }
}

/* Save from the program editor of the named program: whether its dialog says text; nothing sent. */
static bool save_says(const char *name, const char *text)
{
    if (!open_editor_on(name)) {
        return false;
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    const bool said = modal_contains(text);
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    return said && no_request();
}

/* Save the named program: whether the editor sends it (answered as saved). */
static bool save_sends(const char *name, uint32_t submission)
{
    furnace_hmi_operator_request_t request;

    if (!open_editor_on(name)) {
        return false;
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, submission, &request) ||
        !library_answer(submission, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U)) {
        furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
        return false;
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    return true;
}

/*
 * Limits unlike the HMI's old constants, so a check passes only with the controller's: 40 to
 * 90 C, 0.5 to 2.0 C/min, 3 stages, 60 min of curing, a reference of 23.4 C. From 23.4 C to
 * 90 C at 1.8 C/min is 2220 s exactly (from 23 C it would be 2234 s): with a Hold of 23 min the
 * estimate is 3600 s, the longest; 24 min is one minute too long.
 */
static int unusual_limits_checks(const char **failure)
{
    static const furnace_hmi_operator_program_limits_t unusual = {
        .known = true, .max_stages = 3U, .hold_allowed = true, .target_min_c = 40, .target_max_c = 90,
        .rate_min_tenths = 5, .rate_max_tenths = 20, .curing_max_minutes = 60, .name_max_code_points = 31U,
    };
    static const furnace_hmi_operator_planning_reference_t reference = {
        .known = true, .decicelsius = 234, .min_decicelsius = 50, .max_decicelsius = 400,
        .change_permitted = true, .storable = true,
    };
    static const int32_t ninety[] = {90};
    static const int32_t equal[] = {60, 60};
    static const int32_t below_reference[] = {40};
    static const int32_t four[] = {50, 60, 70, 80};
    char text[96];

    (void)memset(&library, 0, sizeof(library));
    program_of_targets(0U, 40U, "Exactly longest", ninety, 1U, 23);
    program_of_targets(1U, 41U, "Minute too long", ninety, 1U, 24);
    program_of_targets(2U, 42U, "Equal targets", equal, 2U, 0);
    program_of_targets(3U, 43U, "Slow rate", below_reference, 1U, 0);
    program_of_targets(4U, 44U, "Four stages", four, 4U, 0);
    for (uint8_t slot = 0U; slot < 5U; ++slot) {
        for (uint8_t stage = 0U; stage < library.programs[slot].stage_count; ++stage) {
            if (library.programs[slot].stages[stage].kind == FURNACE_HMI_OPERATOR_STAGE_HEATING) {
                library.programs[slot].stages[stage].rate_tenths_c_per_minute = 18;
            }
        }
    }
    library.programs[3].stages[0].rate_tenths_c_per_minute = 4;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 5U, false) ||
        !furnace_hmi_operator_screens_set_program_limits(&screens, &unusual, &reference)) {
        return failed(failure, "The unusual limits could not be given.", 1030);
    }
    furnace_hmi_probe_settle();
    if (!save_sends("Exactly longest", 71U)) {
        return failed(failure, "Curing of exactly the controller's longest, from 23.4 C, is refused.", 1031);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_TOTAL_FORMAT),
                   1L, 0L);
    if (!save_says("Minute too long", text)) {
        return failed(failure, "Curing one minute beyond the controller's longest is not refused.", 1032);
    }
    if (!save_says("Equal targets", formatted(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_START_FORMAT, 2U))) {
        return failed(failure, "A Heating target equal to the previous one is not refused.", 1033);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_RATE_FORMAT),
                   1U, "0.5", "2.0");
    if (!save_says("Slow rate", text)) {
        return failed(failure, "A rate below the controller's minimum is not refused with its range.", 1034);
    }
    if (!save_says("Four stages", formatted(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_STAGES, 3U))) {
        return failed(failure, "More stages than the controller allows are not refused.", 1035);
    }
    return 0;
}

/* The check's state as the host gives it, of the newest draft. */
static bool give_check(uint8_t check_state, bool current)
{
    static furnace_hmi_program_check_t check;

    check.asked = checks_asked;
    check.state = check_state;
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &check, current)) {
        return false;
    }
    furnace_hmi_probe_settle();
    return true;
}

static bool page_has(const char *text)
{
    return furnace_hmi_probe_tree_contains(screens.root, text);
}

/* Type `typed` into the stage dialog's field now showing exactly `shown`. */
static bool stage_field_entry(const char *shown, const char *typed)
{
    lv_obj_t *label = furnace_hmi_probe_label_with_text(screens.stage_dialog, shown);

    if (label == NULL) {
        return false;
    }
    furnace_hmi_probe_click(lv_obj_get_parent(label));
    if (screens.modal == NULL || screens.keyboard_apply == NULL) {
        return false;
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR));
    for (const char *digit = typed; *digit != '\0'; ++digit) {
        const char key[2] = {*digit, '\0'};
        furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.modal, key));
    }
    furnace_hmi_probe_click(screens.keyboard_apply);
    furnace_hmi_probe_settle();
    return true;
}

static bool save_offered(void)
{
    return furnace_hmi_probe_enabled(furnace_hmi_probe_button_with_text(
        screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
}

/*
 * WI-A06 (owner 2026-12-02): the editors' errors, estimate and Heating durations are the
 * controller's check of the draft; while it is pending, unanswered or refused the editor says so
 * and stays usable; a typed Heating duration asks for the rate, and the closer of the two nearest
 * rates is applied with a note. One Heating stage to 120 C at 1.0 C/min from the planning
 * reference 23.0 C: 5820 s, "1 h 37 min". For 60 min the controller offers 1.7 C/min (3424 s)
 * and 1.6 C/min (3638 s, 61 min); 1.6 is closer.
 */
static int program_check_checks(const char **failure)
{
    static const int32_t one[] = {120};
    furnace_hmi_program_draft_t draft;
    static furnace_hmi_program_check_t answered;
    char estimate[32];
    char text[128];

    (void)memset(&library, 0, sizeof(library));
    program_of_targets(0U, 50U, "Check one", one, 1U, 0);
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false) ||
        !furnace_hmi_operator_screens_set_program_limits(&screens, &fixture_limits, &fixture_reference)) {
        return failed(failure, "The library or the limits could not be given.", 1060);
    }
    furnace_hmi_probe_settle();
    screens.program_editor_active = false;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "Programs could not be shown.", 1061);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, "Check one"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM)));
    if (!screens.program_editor_active || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECKING) || !save_offered()) {
        return failed(failure, "An editor waiting for the check does not say so, or refuses Save.", 1062);
    }
    if (!furnace_hmi_operator_screens_take_program_check(&screens, &draft) || draft.stage_count != 1U ||
        draft.stages[0].kind != FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING || draft.stages[0].target_decicelsius != 1200 ||
        draft.stages[0].rate_decicelsius_per_min != 10 || draft.stages[0].duration_minutes != 0U ||
        draft.fill_stage != FURNACE_HMI_PROGRAM_CHECK_NO_FILL || strcmp(draft.name, "Check one") != 0 ||
        furnace_hmi_operator_screens_take_program_check(&screens, &draft)) {
        return failed(failure, "The editor does not hand its draft over once, in the controller's form.", 1063);
    }
    ++checks_asked;
    if (!give_check((uint8_t)FURNACE_HMI_PROGRAM_CHECK_PENDING, true) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECKING)) {
        return failed(failure, "A pending check is not said to be pending.", 1064);
    }
    if (!give_check((uint8_t)FURNACE_HMI_PROGRAM_CHECK_UNANSWERED, true) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECK_UNANSWERED) || !save_offered()) {
        return failed(failure, "A controller not answering is not said, or it stops the editor.", 1065);
    }
    if (!give_check((uint8_t)FURNACE_HMI_PROGRAM_CHECK_REFUSED, true) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECK_REFUSED)) {
        return failed(failure, "A refused check is not said.", 1066);
    }
    (void)memset(&answered, 0, sizeof(answered));
    answered.asked = checks_asked;
    answered.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED;
    answered.answer_known = true;
    simulated_check(&draft, &fixture_limits, &fixture_reference, checks_asked, &answered.answer);
    (void)snprintf(estimate, sizeof(estimate), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_HOURS_MINUTES_LONG_FORMAT), 1, 37);
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ESTIMATE_FORMAT), estimate);
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &answered, true) || !page_has(text)) {
        return failed(failure, "The controller's estimate is not shown.", 1067);
    }
    /* The same answer for a draft the host has not handed over is an older draft's. */
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &answered, false) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECKING) || page_has(text)) {
        return failed(failure, "An older draft's answer is shown as the current one.", 1068);
    }
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &answered, true)) {
        return failed(failure, "The answer could not be given again.", 1069);
    }

    /* The stage dialog: the duration is the controller's plan; a typed one asks for the rate. */
    screens.selected_stage = 0U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_STAGE_EDITOR) || !answer_checks() ||
        furnace_hmi_probe_button_with_text(screens.stage_dialog, "97") == NULL) {
        return failed(failure, "The stage dialog does not show the controller's planned duration.", 1070);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.stage_dialog, "97"));
    if (screens.modal == NULL || screens.keyboard_apply == NULL) {
        return failed(failure, "The duration keypad does not open.", 1076);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.modal, "6"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.modal, "0"));
    furnace_hmi_probe_click(screens.keyboard_apply);
    furnace_hmi_probe_settle();
    if (!furnace_hmi_operator_screens_take_program_check(&screens, &draft) || draft.fill_stage != 0U ||
        draft.fill_minutes != 60U || draft.stages[0].rate_decicelsius_per_min != 10) {
        return failed(failure, "A typed Heating duration does not ask the controller for its rate.", 1071);
    }
    (void)memset(&answered, 0, sizeof(answered));
    answered.asked = ++checks_asked;
    answered.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED;
    answered.answer_known = true;
    simulated_check(&draft, &fixture_limits, &fixture_reference, checks_asked, &answered.answer);
    if (answered.answer.fill_result != (uint8_t)FURNACE_HMI_PROGRAM_FILL_NEAREST ||
        !furnace_hmi_operator_screens_set_program_check(&screens, &answered, true) ||
        !furnace_hmi_operator_screens_take_program_check(&screens, &draft) ||
        draft.fill_stage != FURNACE_HMI_PROGRAM_CHECK_NO_FILL || draft.stages[0].rate_decicelsius_per_min != 16) {
        return failed(failure, "The closer of the two nearest rates is not applied and checked.", 1072);
    }
    (void)memset(&answered, 0, sizeof(answered));
    answered.asked = ++checks_asked;
    answered.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED;
    answered.answer_known = true;
    simulated_check(&draft, &fixture_limits, &fixture_reference, checks_asked, &answered.answer);
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_FILL_NEAREST_FORMAT),
                   60L, "1.6", 61L);
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &answered, true) || !page_has(text) ||
        furnace_hmi_probe_button_with_text(screens.stage_dialog, "61") == NULL ||
        furnace_hmi_probe_button_with_text(screens.stage_dialog, "1.6") == NULL) {
        return failed(failure, "The applied rate, its duration and the note are not shown.", 1073);
    }
    /* Equally close (HMI-A06-FILL-TIE, recommended): 27 C from 23.0 C in 9 min is 0.5 C/min
     * (8 min) or 0.4 C/min (10 min); the slower is applied. */
    if (!stage_field_entry("120", "27") || !answer_checks() || !stage_field_entry("3", "9") || !answer_checks()) {
        return failed(failure, "The target or the duration could not be typed.", 1077);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_FILL_NEAREST_FORMAT),
                   9L, "0.4", 10L);
    if (!page_has(text) || furnace_hmi_probe_label_with_text(screens.stage_dialog, "0.4") == NULL ||
        furnace_hmi_probe_label_with_text(screens.stage_dialog, "10") == NULL) {
        return failed(failure, "Of two equally close rates the slower is not applied.", 1078);
    }
    /* A fill still unanswered goes when the operator then sets the rate (review D1): the rate the
     * operator chose is the one checked, never overwritten by the later answer. */
    if (!stage_field_entry("10", "20") || !furnace_hmi_operator_screens_take_program_check(&screens, &draft) ||
        draft.fill_stage != 0U || !stage_field_entry("0.4", "1") ||
        !furnace_hmi_operator_screens_take_program_check(&screens, &draft) ||
        draft.fill_stage != FURNACE_HMI_PROGRAM_CHECK_NO_FILL || draft.stages[0].rate_decicelsius_per_min != 10) {
        return failed(failure, "A rate set after a typed duration is overwritten by the fill.", 1079);
    }
    (void)memset(&answered, 0, sizeof(answered));
    answered.asked = ++checks_asked;
    answered.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED;
    answered.answer_known = true;
    simulated_check(&draft, &fixture_limits, &fixture_reference, checks_asked, &answered.answer);
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &answered, true) || !answer_checks() ||
        furnace_hmi_probe_label_with_text(screens.stage_dialog, "1") == NULL) {
        return failed(failure, "The operator's rate is not kept.", 1080);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES)));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.modal, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_DISCARD_CHANGES)));
    furnace_hmi_probe_settle();
    (void)answer_checks();

    /* The labs answer at once: nothing waits. */
    screens.program_checker = lab_checker;
    screens.program_editor_active = false;
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ESTIMATE_FORMAT), estimate);
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "Programs could not be shown.", 1074);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, "Check one"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM)));
    if (page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECKING) || !page_has(text) ||
        furnace_hmi_operator_screens_take_program_check(&screens, &draft)) {
        return failed(failure, "The labs' editor waits for its check.", 1075);
    }
    screens.program_checker = NULL;
    return 0;
}

/*
 * WI-A06 slice 3 (owner 2026-12-03, HMI-A06-STORED-PREVIEW): a stored program's Heating durations
 * and graph come from the controller's check when it opens, "Checking with the controller…"
 * until the answer; never from durations the HMI derives or stores. "Stored one" is stored with
 * 50 min for its Heating stage; the controller plans 97 min (5820 s from 23.0 C at 1.0 C/min).
 */
static int stored_preview_checks(const char **failure)
{
    static const int32_t one[] = {120};
    furnace_hmi_program_draft_t draft;
    static furnace_hmi_program_check_t answered;
    char planned[32];
    char stored[32];

    (void)memset(&library, 0, sizeof(library));
    program_of_targets(0U, 50U, "Stored one", one, 1U, 0);
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false) ||
        !furnace_hmi_operator_screens_set_program_limits(&screens, &fixture_limits, &fixture_reference)) {
        return failed(failure, "The library or the limits could not be given.", 1090);
    }
    furnace_hmi_probe_settle();
    screens.program_editor_active = false;
    screens.staged_program = UINT8_MAX; /* no draft of an earlier check left open */
    screens.staged_session_active = false;
    screens.program_checker = NULL;
    (void)snprintf(planned, sizeof(planned), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES), 97L);
    (void)snprintf(stored, sizeof(stored), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_FORMAT_MINUTES), 50L);
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "Programs could not be shown.", 1091);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, "Stored one"));
    furnace_hmi_probe_settle();
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECKING)) {
        return failed(failure, "A stored program's graph does not say it waits for the controller's check.", 1092);
    }
    if (!furnace_hmi_operator_screens_take_program_check(&screens, &draft) || draft.stage_count != 1U ||
        draft.stages[0].kind != FURNACE_HMI_PROGRAM_CHECK_STAGE_HEATING || draft.stages[0].target_decicelsius != 1200 ||
        draft.stages[0].rate_decicelsius_per_min != 10 || strcmp(draft.name, "Stored one") != 0 ||
        draft.fill_stage != FURNACE_HMI_PROGRAM_CHECK_NO_FILL) {
        return failed(failure, "Opening a stored program does not hand it to the controller's check.", 1093);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VIEW_STAGES)));
    furnace_hmi_probe_settle();
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAM_STAGES || page_has(stored) ||
        !page_has(furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VALUE_PENDING))) {
        return failed(failure, "A stored Heating stage shows a duration the controller has not planned.", 1094);
    }
    ++checks_asked;
    (void)memset(&answered, 0, sizeof(answered));
    answered.asked = checks_asked;
    answered.state = (uint8_t)FURNACE_HMI_PROGRAM_CHECK_ANSWERED;
    answered.answer_known = true;
    simulated_check(&draft, &fixture_limits, &fixture_reference, checks_asked, &answered.answer);
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &answered, true) || !page_has(planned) ||
        page_has(stored)) {
        return failed(failure, "A stored Heating stage does not show the controller's planned duration.", 1095);
    }
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &answered, false) || page_has(planned)) {
        return failed(failure, "An answer of another draft is shown as the stored program's plan.", 1096);
    }
    if (!furnace_hmi_operator_screens_set_program_check(&screens, &answered, true)) {
        return failed(failure, "The answer could not be given again.", 1097);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK)));
    furnace_hmi_probe_settle();
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL || page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECKING) ||
        furnace_hmi_operator_screens_take_program_check(&screens, &draft)) {
        return failed(failure, "A planned stored program still waits, or is handed to the check again.", 1098);
    }

    /* The labs answer at once: the plan is shown as the page opens. */
    screens.program_checker = lab_checker;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "Programs could not be shown.", 1099);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, "Stored one"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_VIEW_STAGES)));
    furnace_hmi_probe_settle();
    if (!page_has(planned) || page_has(stored) || page_says(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_CHECKING)) {
        return failed(failure, "The labs' stored program does not show the plan at once.", 1100);
    }
    screens.program_checker = NULL;
    return 0;
}

static int limits_checks(const char **failure)
{
    static const int32_t one[] = {120};
    static const int32_t falling[] = {100, 90};
    static const int32_t above[] = {190};
    furnace_hmi_operator_request_t request;
    char text[96];

    (void)memset(&library, 0, sizeof(library));
    program_of_targets(0U, 30U, "One stage", one, 1U, 0);
    program_of_targets(1U, 31U, "Falling", falling, 2U, 0);
    program_of_targets(2U, 32U, "Too hot", above, 1U, 0);
    program_of_targets(3U, 33U, "Too long", one, 1U, 3000);
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 4U, false)) {
        return failed(failure, "The library could not be shown.", 1001);
    }

    /* Without the controller's limits nothing is edited, and Manual does not start. */
    screens.selected_program = 0U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAM_DETAIL) ||
        furnace_hmi_probe_enabled(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_EDIT_PROGRAM)))) {
        return failed(failure, "A program can be edited without the controller's limits.", 1002);
    }
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS)) {
        return failed(failure, "Programs could not be shown.", 1003);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_NEW_DRAFT)));
    /* An information dialog closes; it does not cancel (owner 2026-11-20). */
    if (screens.program_editor_active || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_LIMITS_UNKNOWN_TITLE) ||
        furnace_hmi_probe_button_with_text(screens.modal, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CLOSE)) == NULL ||
        furnace_hmi_probe_button_with_text(screens.modal, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL)) != NULL) {
        return failed(failure, "A new program without limits is not refused with a note that closes.", 1004);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    /* Manual asks for the controller's readiness when it opens; answered, it is ready. */
    if (!show(FURNACE_HMI_OPERATOR_PAGE_MANUAL) ||
        !next_request(FURNACE_HMI_OPERATOR_REQUEST_START_PREPARE, 60U, &request)) {
        return failed(failure, "Manual does not ask for the controller's readiness.", 1017);
    }
    answer(&state.command_feedback, 60U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    if (!update() || furnace_hmi_probe_enabled(screens.manual_start_button)) {
        return failed(failure, "Manual starts without the controller's limits.", 1005);
    }

    /* The controller reports them: editing and Manual are offered. */
    if (!furnace_hmi_operator_screens_set_program_limits(&screens, &fixture_limits, &fixture_reference)) {
        return failed(failure, "The limits could not be given.", 1006);
    }
    furnace_hmi_probe_settle();
    if (!furnace_hmi_probe_enabled(screens.manual_start_button)) {
        return failed(failure, "Manual does not start with the controller's limits.", 1007);
    }

    /* One stage reads "1 stage". */
    if (!show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS) ||
        furnace_hmi_probe_label_with_text(screens.root, formatted(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_COUNT_ONE_FORMAT, 1U)) == NULL ||
        furnace_hmi_probe_tree_contains(screens.root, formatted(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_COUNT_FORMAT, 1U))) {
        return failed(failure, "One stage does not read as one stage.", 1008);
    }

    /* The controller's rules: rising Heating targets, its maximum, its longest curing. */
    if (!save_says("Falling", formatted(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_START_FORMAT, 2U))) {
        return failed(failure, "A Heating target below the previous one is not refused.", 1009);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PROGRAM_ERROR_TARGET_FORMAT),
                   1U, 20L, 180L);
    if (!save_says("Too hot", text)) {
        return failed(failure, "A target above the controller's maximum is not refused with its range.", 1010);
    }
    (void)snprintf(text, sizeof(text), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_STAGE_ERROR_HOLD_LONG_FORMAT),
                   2U, 48L, 0L);
    if (!save_says("Too long", text)) {
        return failed(failure, "A Hold beyond the controller's longest is not refused as the controller does.", 1011);
    }

    /* Settings > Programs: the reference, its range, and a change the controller answers. */
    screens.program_editor_active = false;
    screens.settings_tab = 4U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS) || !furnace_hmi_probe_tree_contains(screens.root, "23.0 °C") ||
        !furnace_hmi_probe_tree_contains(screens.root, "5.0–40.0 °C") ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_CAPTION)) {
        return failed(failure, "Settings does not show the planning reference and its range.", 1012);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "23.0 °C"));
    if (screens.modal == NULL || !modal_contains("5.0") || !modal_contains("40.0") || modal_contains("400")) {
        return failed(failure, "The reference keypad does not state its range in degrees.", 1018);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.modal, "2"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.modal, "5"));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_APPLY));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PLANNING_REFERENCE, 61U, &request) ||
        request.planning_reference_decicelsius != 250 ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_PENDING)) {
        return failed(failure, "A new reference is not asked of the controller.", 1013);
    }
    answer(&state.command_feedback, 61U, FURNACE_HMI_FEEDBACK_REJECTED, 1U);
    if (!update() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_OUT_OF_RANGE) ||
        !furnace_hmi_probe_tree_contains(screens.root, "23.0 °C")) {
        return failed(failure, "A refusal is not shown, or the value shown is not the one in effect.", 1014);
    }

    /* A change whose answer never came may have been applied: said so, not "not applied". */
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "23.0 °C"));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_KEYBOARD_CLEAR));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.modal, "2"));
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.modal, "6"));
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_APPLY));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PLANNING_REFERENCE, 62U, &request)) {
        return failed(failure, "A second change is not asked.", 1019);
    }
    answer(&state.command_feedback, 62U, FURNACE_HMI_FEEDBACK_UNRESOLVED, 0U);
    if (!update() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_UNKNOWN_OUTCOME) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_NOT_APPLIED)) {
        return failed(failure, "A change without an answer is said to be not applied.", 1020);
    }
    furnace_hmi_operator_planning_reference_t read_again = fixture_reference;
    read_again.decicelsius = 260;
    if (!furnace_hmi_operator_screens_set_program_limits(&screens, &fixture_limits, &read_again)) {
        return failed(failure, "The limits could not be given.", 1021);
    }
    furnace_hmi_probe_settle();
    if (!furnace_hmi_probe_tree_contains(screens.root, "26.0 °C") ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_UNKNOWN_OUTCOME) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_CAPTION)) {
        return failed(failure, "The value read again does not replace the earlier answer.", 1022);
    }

    /* During execution the controller refuses a change: not offered. */
    furnace_hmi_operator_planning_reference_t running = fixture_reference;
    running.change_permitted = false;
    if (!furnace_hmi_operator_screens_set_program_limits(&screens, &fixture_limits, &running)) {
        return failed(failure, "The limits could not be given.", 1015);
    }
    furnace_hmi_probe_settle();
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "23.0 °C"));
    if (screens.modal != NULL || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_REFERENCE_DURING_RUN)) {
        return failed(failure, "The reference is offered for change during execution.", 1016);
    }
    const int unusual = unusual_limits_checks(failure);
    if (unusual != 0) {
        return unusual;
    }
    const int check = program_check_checks(failure);
    return check != 0 ? check : stored_preview_checks(failure);
}

/* 2026-11-23T12:00:59.999Z, a Monday: the controller's time in the clock check. */
#define CLOCK_CHECK_MS (1795435200000LL + 59999LL)

/* The picker's + (up) or - button of a field: modal > dialog > picker (title, hidden detail,
 * picker) > column (name, +, value, -). Every step rebuilds the dialog: look it up each time. */
static lv_obj_t *clock_step_button(uint32_t field, bool up)
{
    lv_obj_t *dialog = screens.modal == NULL ? NULL : lv_obj_get_child(screens.modal, 0);
    lv_obj_t *picker = dialog == NULL ? NULL : lv_obj_get_child(dialog, 2);
    lv_obj_t *column = picker == NULL ? NULL : lv_obj_get_child(picker, (int32_t)field);
    return column == NULL ? NULL : lv_obj_get_child(column, up ? 1 : 3);
}

/* The Date & time card, found by its time (24-hour or 12-hour; the tab shares its label). */
static lv_obj_t *clock_card(void)
{
    lv_obj_t *card = furnace_hmi_probe_card_with_text(screens.root, "12:01");
    return card != NULL ? card : furnace_hmi_probe_card_with_text(screens.root, "12:01 PM");
}

/*
 * The controller's clock in Settings > Date & time (M21-7e): not set, then shown to the minute in
 * UTC; Set date & time asks the controller (CLOCK_SET with the picked minute) and shows its answer.
 */
static int clock_checks(const char **failure)
{
    furnace_hmi_operator_request_t request;
    furnace_hmi_operator_controller_clock_t clock = {.reported = true, .set = false, .wall_ms = 0};

    screens.settings_tab = 1U;
    if (!furnace_hmi_operator_screens_set_clock(&screens, &clock) || !show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_NOT_SET) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_UTC) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNAVAILABLE)) {
        return failed(failure, "A controller clock not set since its start is not said so.", 1100);
    }
    /* The date format card shows its format with an example date, not "Not set" (found by hand). */
    if (!furnace_hmi_probe_tree_contains(screens.root, "31 Dec 2025")) {
        return failed(failure, "The date format is not shown with an example date.", 1114);
    }
    /* Its choices too, never a zero date (review). */
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "31 Dec 2025"));
    if (screens.modal == NULL || !modal_contains("2025") || modal_contains("Dec 0")) {
        return failed(failure, "The date format choices show a zero date without a clock.", 1120);
    }
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS)) {
        return failed(failure, "Settings could not be shown again.", 1121);
    }
    /* An unknown clock's picker starts at 1 Jan 2025 and Set waits for the operator's own date;
     * a step at the limit is no change; the year stays within 2025 to 2099 (review). */
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_NOT_SET)));
    if (screens.modal == NULL || !modal_contains("1 Jan 2025") ||
        furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME))) {
        return failed(failure, "An unknown clock's placeholder can be set unchanged.", 1115);
    }
    furnace_hmi_probe_click(clock_step_button(2U, false));
    if (!modal_contains("1 Jan 2025") || furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME))) {
        return failed(failure, "The year goes below 2025, or a step that changed nothing enables Set.", 1116);
    }
    furnace_hmi_probe_click(clock_step_button(2U, true));
    if (!modal_contains("1 Jan 2026") || !furnace_hmi_probe_enabled(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME))) {
        return failed(failure, "A changed date cannot be set.", 1117);
    }
    for (unsigned int step = 0U; step < 80U; ++step) {
        furnace_hmi_probe_click(clock_step_button(2U, true));
    }
    if (!modal_contains("2099") || modal_contains("2100")) {
        return failed(failure, "The year goes beyond 2099.", 1118);
    }
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS)) {
        return failed(failure, "Settings could not be shown again.", 1122);
    }
    if (furnace_hmi_operator_screens_take_request(&screens, &request)) {
        return failed(failure, "The picker sent a request without Set.", 1123);
    }
    clock.set = true;
    clock.wall_ms = CLOCK_CHECK_MS;
    if (!furnace_hmi_operator_screens_set_clock(&screens, &clock)) {
        return failed(failure, "The clock could not be given.", 1101);
    }
    furnace_hmi_probe_settle();
    if (!furnace_hmi_probe_tree_contains(screens.root, "12:00") || !furnace_hmi_probe_tree_contains(screens.root, "UTC") ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_NOT_SET)) {
        return failed(failure, "The controller's time is not shown in UTC.", 1102);
    }
    clock.wall_ms += 1;
    if (!furnace_hmi_operator_screens_set_clock(&screens, &clock)) {
        return failed(failure, "The clock could not be given.", 1103);
    }
    furnace_hmi_probe_settle();
    if (!furnace_hmi_probe_tree_contains(screens.root, "12:01")) {
        return failed(failure, "The next minute is not shown.", 1104);
    }

    /* Set date & time: the picker says UTC; Set sends the picked minute; a refusal is shown. */
    furnace_hmi_probe_click(clock_card());
    if (screens.modal == NULL || !modal_contains("UTC")) {
        return failed(failure, "The date and time picker does not say UTC.", 1105);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET, 70U, &request) ||
        request.clock_wall_ms != 1795435260000LL) {
        return failed(failure, "Set date & time does not ask the controller for the picked minute.", 1106);
    }
    answer(&state.command_feedback, 70U, FURNACE_HMI_FEEDBACK_REJECTED, 2U);
    if (!update() || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_REFUSED_TITLE) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_SESSION_ACTIVE)) {
        return failed(failure, "A refusal during execution is not shown with its reason.", 1107);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    furnace_hmi_probe_click(clock_card());
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET, 71U, &request)) {
        return failed(failure, "A second setting is not asked.", 1108);
    }
    answer(&state.command_feedback, 71U, FURNACE_HMI_FEEDBACK_UNRESOLVED, 0U);
    if (!update() || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_UNCONFIRMED_TITLE) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_UNKNOWN) ||
        modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_REFUSED_TITLE)) {
        return failed(failure, "A setting without an answer is said to be not set.", 1109);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    furnace_hmi_probe_click(clock_card());
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET, 72U, &request)) {
        return failed(failure, "A third setting is not asked.", 1110);
    }
    answer(&state.command_feedback, 72U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U);
    if (!update() || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_DATE_TIME_SET_TITLE)) {
        return failed(failure, "An applied setting is not confirmed.", 1111);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    furnace_hmi_probe_click(clock_card());
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_SET_DATE_TIME));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_CLOCK_SET, 73U, &request)) {
        return failed(failure, "A fourth setting is not asked.", 1124);
    }
    answer(&state.command_feedback, 73U, FURNACE_HMI_FEEDBACK_REJECTED, 1U);
    if (!update() || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_REFUSED_TITLE) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_OUT_OF_RANGE)) {
        return failed(failure, "A time outside the controller's range is not refused with its reason.", 1125);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));

    /* A minute later only what shows the clock is drawn again: not Display (review). */
    screens.settings_tab = 0U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS)) {
        return failed(failure, "Settings could not be shown again.", 1126);
    }
    lv_obj_t *kept = lv_obj_get_child(screens.content, 0);
    clock.wall_ms += 60000;
    if (!furnace_hmi_operator_screens_set_clock(&screens, &clock) || kept == NULL || !lv_obj_is_valid(kept)) {
        return failed(failure, "A new minute redraws a page that does not show the clock.", 1119);
    }
    screens.settings_tab = 1U;

    /* The Device log: an entry dated after the clock (it was set back) shows its date only. */
    (void)memset(&history_fixture, 0, sizeof(history_fixture));
    history_fixture.state = FURNACE_HMI_HISTORY_READ;
    history_fixture.count = 1U;
    history_entry(0U, 1U, 1U, 1000U, 10U, 0U, 1U, 1U, 1U, 0U, 0U, 0U);
    history_fixture.entries[0].wall_state = 1U;
    history_fixture.entries[0].wall_ms = INT64_C(1796032800000); /* 2026-11-30 10:00 */
    history_fixture.logs[0].state = FURNACE_HMI_HISTORY_LOG_READ;
    history_fixture.logs[1].state = FURNACE_HMI_HISTORY_LOG_READ;
    history_fixture.logs[2].state = FURNACE_HMI_HISTORY_LOG_READ;
    if (!open_device_tab(FURNACE_HMI_UI_STRING_UI_LAB_DEVICE_LOG) || !give_diagnostics() ||
        !log_shows("30 Nov 2026") || furnace_hmi_probe_tree_contains(screens.root, "days ago") ||
        furnace_hmi_probe_tree_contains(screens.root, "4294967")) {
        return failed(failure, "An entry dated after the clock is not shown with its date only.", 1127);
    }
    screens.settings_tab = 1U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS)) {
        return failed(failure, "Settings could not be shown again.", 1128);
    }

    /* No controller clock at all: unavailable, not "not set". */
    clock.reported = false;
    if (!furnace_hmi_operator_screens_set_clock(&screens, &clock)) {
        return failed(failure, "The clock could not be given.", 1112);
    }
    furnace_hmi_probe_settle();
    if (!page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_UNAVAILABLE) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_CLOCK_NOT_SET)) {
        return failed(failure, "Without a controller clock the time is not said to be unavailable.", 1113);
    }
    return 0;
}

/* Settings > System's restart card, then its dialog (WI-H09). */
static bool open_restart(void)
{
    screens.settings_tab = 3U;
    if (!show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS)) {
        return false;
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(
        screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_ATTEMPT_FURNACE_RESTART)));
    return screens.modal != NULL;
}

/* Restart once more and answer it with outcome and reason as submission. */
static bool restart_answered(uint32_t submission, furnace_hmi_feedback_state_t outcome, uint8_t reason)
{
    furnace_hmi_operator_request_t request;

    if (screens.modal != NULL) {
        lv_obj_t *cancel = modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL);

        furnace_hmi_probe_click(cancel != NULL ? cancel : furnace_hmi_probe_first_button(screens.modal));
    }
    if (!open_restart()) {
        return false;
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_FURNACE));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_CONTROLLER_RESTART, submission, &request)) {
        return false;
    }
    answer(&state.command_feedback, submission, outcome, reason);
    return update();
}

/*
 * "Restart furnace" on a controller (WI-H09, SD-20): confirmed, then CONTROLLER_RESTART, and the
 * controller's answer shown with its reason; during the final cooling it is not offered at all,
 * as the controller would refuse it.
 */
static int restart_checks(const char **failure)
{
    furnace_hmi_operator_request_t request;

    ready_status();
    if (!update() || !open_restart() || !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_OK_TITLE) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_FURNACE_DETAIL) ||
        modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_FURNACE) == NULL) {
        return failed(failure, "Restart furnace is not offered with what it does.", 1140);
    }
    if (furnace_hmi_operator_screens_take_request(&screens, &request)) {
        return failed(failure, "The restart was asked before it was confirmed.", 1141);
    }
    if (!restart_answered(80U, FURNACE_HMI_FEEDBACK_REJECTED, 2U) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_REFUSED) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DURING_COOLING)) {
        return failed(failure, "A restart refused for the cooling is not shown with its reason.", 1142);
    }
    if (!restart_answered(81U, FURNACE_HMI_FEEDBACK_REJECTED, 5U) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_RECORDS_PENDING)) {
        return failed(failure, "A restart refused for unwritten records is not shown with its reason.", 1143);
    }
    if (!restart_answered(82U, FURNACE_HMI_FEEDBACK_UNRESOLVED, 0U) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNKNOWN) ||
        modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_REFUSED)) {
        return failed(failure, "A restart without an answer is said to be refused.", 1144);
    }
    if (!restart_answered(83U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_ACCEPTED)) {
        return failed(failure, "An accepted restart is not confirmed.", 1145);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));

    /* The final cooling: said at once, nothing to confirm, nothing asked. */
    controller_status(FURNACE_HMI_MACHINE_MODE_PROGRAM, FURNACE_HMI_RUN_STATE_COMPLETE, true);
    state.run_phase = FURNACE_HMI_RUN_PHASE_COOLING;
    if (!update() || !open_restart() ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_UNAVAILABLE_TITLE) ||
        !modal_says(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_DURING_COOLING) ||
        modal_button(FURNACE_HMI_UI_STRING_UI_LAB_SETTINGS_RESTART_FURNACE) != NULL) {
        return failed(failure, "A restart during the cooling is offered.", 1146);
    }
    if (furnace_hmi_operator_screens_take_request(&screens, &request)) {
        return failed(failure, "A restart during the cooling was asked.", 1147);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    ready_status();
    return update() ? 0 : failed(failure, "The idle status was refused.", 1148);
}

int furnace_hmi_operator_clock_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content)); /* a controller: no simulated clock */
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 1099);
    }
    furnace_hmi_probe_settle();
    int result = clock_checks(failure);

    if (result == 0) {
        result = restart_checks(failure); /* WI-H09: the same controller form */
    }

    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

int furnace_hmi_operator_limits_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content)); /* a controller that has not reported its limits */
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 1000);
    }
    furnace_hmi_probe_settle();
    const int result = limits_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* ---- Settings > Recording (WI-H13) ---------------------------------------------------------- */

#define RECORDING_TAB 5U

static furnace_hmi_controller_recording_t fixture_recording;

/* An operator-adjustable trace and an engineering-only health stream, as DIAG_CONFIG gives them. */
static void recording_fixture(void)
{
    (void)memset(&fixture_recording, 0, sizeof(fixture_recording));
    fixture_recording.valid = true;
    fixture_recording.count = 2U;
    fixture_recording.streams[0] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_TRACE, .enabled = true, .operator_adjustable = true,
        .interval_ms = 30000U, .min_ms = 1000U, .max_ms = 600000U};
    fixture_recording.streams[1] = (furnace_hmi_controller_recording_stream_t){
        .stream = FURNACE_HMI_RECORDING_STREAM_HEALTH, .enabled = true, .operator_adjustable = false,
        .interval_ms = 90000U, .min_ms = 10000U, .max_ms = 3600000U};
}

static bool show_recording(void)
{
    screens.settings_tab = RECORDING_TAB;
    return show(FURNACE_HMI_OPERATOR_PAGE_SETTINGS);
}

/*
 * On a controller: opening the tab reads the settings once; they are shown with their bounds; an
 * adjustable stream's change is sent and answered; an engineering-only stream offers nothing; a
 * run makes the change unavailable, as the controller would refuse it.
 */
static int recording_controller_checks(const char **failure)
{
    furnace_hmi_operator_request_t request;

    ready_status();
    if (!update() || !show_recording() || !furnace_hmi_operator_screens_take_recording_read(&screens) ||
        furnace_hmi_operator_screens_take_recording_read(&screens) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_NOT_READ)) {
        return failed(failure, "Opening Settings > Recording does not read the settings once.", 1200);
    }
    if (!show_recording() || furnace_hmi_operator_screens_take_recording_read(&screens)) {
        return failed(failure, "Drawing the open tab again reads the settings again.", 1201);
    }
    if (!show(FURNACE_HMI_OPERATOR_PAGE_HOME) || !show_recording() ||
        !furnace_hmi_operator_screens_take_recording_read(&screens)) {
        return failed(failure, "Opening the tab again does not read the settings again.", 1202);
    }
    recording_fixture();
    if (!furnace_hmi_operator_screens_set_recording(&screens, &fixture_recording)) {
        return failed(failure, "The recording settings could not be given.", 1203);
    }
    furnace_hmi_probe_settle();
    if (!furnace_hmi_probe_tree_contains(screens.root, "Every 30 s") ||
        !furnace_hmi_probe_tree_contains(screens.root, "Every 1 min 30 s") ||
        !furnace_hmi_probe_tree_contains(screens.root, "Allowed: 1 s to 10 min.") ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_ENGINEERING_ONLY) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_ALWAYS_ON)) {
        return failed(failure, "The recording settings are not shown with their bounds and authority.", 1204);
    }

    /* The engineering-only stream: tapping it opens nothing and asks nothing. */
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "Every 1 min 30 s"));
    if (screens.modal != NULL || !no_request()) {
        return failed(failure, "An engineering-only stream can be changed.", 1205);
    }

    /* The interval keypad states the stream and takes whole seconds within the bounds. */
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "Every 30 s"));
    if (screens.modal == NULL || !modal_contains("Temperature trace, seconds") || !modal_contains("600")) {
        return failed(failure, "The interval keypad does not name the stream and its range in seconds.", 1206);
    }
    furnace_hmi_probe_click(modal_button(FURNACE_HMI_UI_STRING_UI_LAB_CANCEL));
    if (screens.modal != NULL || !no_request()) {
        return failed(failure, "A cancelled keypad changes something.", 1207);
    }

    /* Off: sent with the interval in effect, then the controller's refusal is shown. */
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(
        screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_OFF)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_RECORDING_CHANGE, 90U, &request) ||
        request.recording_stream != FURNACE_HMI_RECORDING_STREAM_TRACE || request.recording_enabled ||
        request.recording_interval_ms != 30000U) {
        return failed(failure, "Turning the trace off does not send its stream, enable and interval.", 1208);
    }
    furnace_hmi_probe_settle();
    if (!page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_PENDING) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_OFF)) {
        return failed(failure, "A change being sent is not shown, or another can be made meanwhile.", 1209);
    }
    answer(&state.command_feedback, 90U, FURNACE_HMI_FEEDBACK_REJECTED, 4U);
    if (!update() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_REFUSED_ENGINEERING)) {
        return failed(failure, "The controller's refusal is not shown with its reason.", 1210);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(
        screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_OFF)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_RECORDING_CHANGE, 91U, &request)) {
        return failed(failure, "A change cannot be made again after a refusal.", 1211);
    }
    answer(&state.command_feedback, 91U, FURNACE_HMI_FEEDBACK_UNRESOLVED, 0U);
    if (!update() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_UNKNOWN)) {
        return failed(failure, "A change without an answer is not said to be unknown.", 1212);
    }

    /* During execution the controller refuses: its reason is shown, and the change can be made later. */
    if (!show_recording()) {
        return failed(failure, "Settings > Recording cannot be shown.", 1218);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(
        screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_OFF)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_RECORDING_CHANGE, 92U, &request)) {
        return failed(failure, "A change cannot be made after an unknown outcome.", 1216);
    }
    furnace_hmi_probe_settle();
    if (!page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_WAITING)) {
        return failed(failure, "A change waiting for its answer is not said to wait.", 1217);
    }
    answer(&state.command_feedback, 92U, FURNACE_HMI_FEEDBACK_REJECTED, 2U);
    if (!update() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_SESSION_ACTIVE) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_OFF)) {
        return failed(failure, "A refusal during execution is not shown, or blocks a later change.", 1213);
    }
    ready_status();
    return update() ? 0 : failed(failure, "The idle status was refused.", 1215);
}

/* The labs: their simulated controller answers by its rule; nothing is asked of a host. */
static int recording_lab_checks(const char **failure)
{
    if (!show_recording() || furnace_hmi_operator_screens_take_recording_read(&screens) ||
        !furnace_hmi_probe_tree_contains(screens.root, "Every 30 s") ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_ENGINEERING_ONLY)) {
        return failed(failure, "The labs do not show their simulated recording settings.", 1220);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(
        screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_OFF)));
    if (!no_request() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_APPLIED) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TURN_ON)) {
        return failed(failure, "The labs' controller does not apply a change.", 1221);
    }
    /* Furnace WI-J12-b: seven streams, two per page; the pager beside the event log. */
    char pages[24];

    (void)snprintf(pages, sizeof(pages), furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_PAGE_FORMAT), 1U, 4U);
    if (!furnace_hmi_probe_tree_contains(screens.root, pages) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TEMPERATURES)) {
        return failed(failure, "The Recording tab does not page its streams.", 1222);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, LV_SYMBOL_RIGHT));
    lv_refr_now(NULL);
    if (!page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TEMPERATURES) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_OUTPUTS) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_TRACE) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RECORDING_EVENTS)) {
        return failed(failure, "The next page does not show the next two streams with the event log.", 1223);
    }
    return 0;
}

int furnace_hmi_operator_recording_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content)); /* a controller */
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 1199);
    }
    furnace_hmi_probe_settle();
    int result = recording_controller_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    if (result != 0) {
        return result;
    }
    (void)memset(&content, 0, sizeof(content));
    content.simulated_responses = true; /* the labs */
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The lab screens could not be created.", 1219);
    }
    furnace_hmi_probe_settle();
    result = recording_lab_checks(failure);
    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}

/* ---- Programs > Run history (WI-H13) -------------------------------------------------------- */

static furnace_hmi_controller_run_records_t fixture_run_records;
static furnace_hmi_controller_run_record_t fixture_run_record;

/* Two stored runs as RUN_RECORD gives them: a dated program run and an undated Manual session. */
static void run_records_fixture(void)
{
    (void)memset(&fixture_run_records, 0, sizeof(fixture_run_records));
    (void)memset(&fixture_run_record, 0, sizeof(fixture_run_record));
    fixture_run_records.state = FURNACE_HMI_RUN_READ_DONE;
    fixture_run_records.stored = 2U;
    fixture_run_records.count = 2U;
    furnace_hmi_controller_run_summary_t *a = &fixture_run_records.summaries[0];
    a->sequence = 7U;
    a->program_id = 42U;
    a->program_revision = 1U;
    a->state = FURNACE_HMI_RUN_RECORD_CLOSED;
    a->session_kind = 1U;
    (void)snprintf(a->program_name, sizeof(a->program_name), "%s", "Cure A");
    a->stage_count = 2U;
    a->start_wall_known = true;
    a->start_wall_ms = 1764417600000LL; /* 2025-11-29T12:00:00Z */
    a->run_elapsed_ms = 7200000U;
    a->outcome = 1U;
    a->trace_interval_ms = 30000U;
    a->trace_count = 3U;
    furnace_hmi_controller_run_summary_t *b = &fixture_run_records.summaries[1];
    b->sequence = 6U;
    b->state = FURNACE_HMI_RUN_RECORD_CLOSED;
    b->session_kind = 2U;
    b->run_elapsed_ms = 1800000U;
    b->outcome = 3U;
}

static bool give_run_records(void)
{
    if (!furnace_hmi_operator_screens_set_run_records(&screens, &fixture_run_records, &fixture_run_record)) {
        return false;
    }
    furnace_hmi_probe_settle();
    return true;
}

/* The opened record as the client read it: two stages and three trace points, one without a value. */
static void run_record_read(uint32_t sequence)
{
    (void)memset(&fixture_run_record, 0, sizeof(fixture_run_record));
    fixture_run_record.state = FURNACE_HMI_RUN_READ_DONE;
    fixture_run_record.summary = fixture_run_records.summaries[0];
    fixture_run_record.summary.sequence = sequence;
    fixture_run_record.stage_count = 2U;
    fixture_run_record.stages[0] = (furnace_hmi_controller_run_stage_t){
        .result = 3U, .kind = 1U, .target = 1200, .entered_ms = 0U, .finished_ms = 3600000U, .max_deviation = 8};
    fixture_run_record.stages[1] = (furnace_hmi_controller_run_stage_t){
        .result = 5U, .kind = 2U, .target = 1200, .entered_ms = 3600000U, .finished_ms = 7200000U, .max_deviation = 12};
    fixture_run_record.trace_interval_ms = 30000U;
    fixture_run_record.trace_count = 3U;
    fixture_run_record.trace[0] = (furnace_hmi_controller_trace_point_t){.low = 250, .high = 260, .setpoint = 250};
    fixture_run_record.trace[1] = (furnace_hmi_controller_trace_point_t){
        .low = FURNACE_HMI_TRACE_NO_VALUE, .high = FURNACE_HMI_TRACE_NO_VALUE, .setpoint = 700};
    fixture_run_record.trace[2] = (furnace_hmi_controller_trace_point_t){.low = 1190, .high = 1210, .setpoint = 1200};
}

static int run_history_controller_checks(const char **failure)
{
    uint32_t sequence = 0U;

    ready_status();
    if (!update() || !show(FURNACE_HMI_OPERATOR_PAGE_PROGRAMS) ||
        furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY)) == NULL) {
        return failed(failure, "Programs does not offer Run history.", 1300);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY)));
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY || !furnace_hmi_operator_screens_take_run_records_read(&screens) ||
        furnace_hmi_operator_screens_take_run_records_read(&screens) || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_NOT_READ)) {
        return failed(failure, "Run history does not list the records once when it opens.", 1301);
    }
    run_records_fixture();
    if (!give_run_records() || !furnace_hmi_probe_tree_contains(screens.root, "Cure A · Completed · 2 h 00 min") ||
        !furnace_hmi_probe_tree_contains(screens.root, "Manual session · Stopped by the operator · 30 min") ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_TIME_UNKNOWN)) {
        return failed(failure, "Run history does not show the runs, their outcomes, durations and times.", 1302);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_REFRESH)));
    if (!furnace_hmi_operator_screens_take_run_records_read(&screens)) {
        return failed(failure, "Refresh does not list the records again.", 1303);
    }

    /* Opening a run asks for it by its sequence; until it is read, nothing of another run shows. */
    fixture_run_record.state = FURNACE_HMI_RUN_READ_DONE;
    fixture_run_record.summary = fixture_run_records.summaries[1]; /* an earlier open of run 6 */
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "Cure A · Completed · 2 h 00 min"));
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD || !furnace_hmi_operator_screens_take_run_record_open(&screens, &sequence) ||
        sequence != 7U || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_RECORD_READING) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_MANUAL)) {
        return failed(failure, "Opening a run does not ask for it, or shows another run meanwhile.", 1304);
    }
    run_record_read(7U);
    if (!give_run_records() || !furnace_hmi_probe_tree_contains(screens.root, "Cure A") ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_COMPLETED) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_TRACE_LEGEND) || !furnace_hmi_probe_tree_contains(screens.root, "2 h 00 min")) {
        return failed(failure, "The opened run does not show its facts and trace.", 1305);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGES)));
    if (!furnace_hmi_probe_tree_contains(screens.root, "1 · Heating to 120.0 °C") ||
        !furnace_hmi_probe_tree_contains(screens.root, "2 · Hold at 120.0 °C") ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_STAGE_ABANDONED)) {
        return failed(failure, "The opened run does not show its stages and their results.", 1306);
    }
    /* Verifies: REQ-FUN-012 (WI-H14). Same name cannot substitute for the recorded revision. */
    const char *reuse = "Use as new program";
    library_program(0U, 9U, "Cure A", 2U);
    library_program(1U, 42U, "Cure A", 2U);
    library.programs[1].revision = 2U;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 2U, false) ||
        furnace_hmi_probe_button_with_text(screens.root, reuse) != NULL ||
        !furnace_hmi_probe_tree_contains(screens.root, "This program version is unavailable.")) {
        return failed(failure, "A changed source is not explained.", 1322);
    }
    library.programs[1].revision = 1U;
    library.programs[1].stages[0].target_c = 120;
    library.programs[1].stages[1].target_c = 120;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 2U, false) ||
        furnace_hmi_probe_button_with_text(screens.root, reuse) == NULL) {
        return failed(failure, "Exact revision unavailable.", 1323);
    }
    fixture_run_record.stage_count = 1U;
    if (!give_run_records() || page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_REUSE)) {
        return failed(failure, "Incomplete stages allowed reuse.", 1334);
    }
    fixture_run_record.stage_count = 2U;
    if (!give_run_records()) {
        return failed(failure, "Complete record did not refresh.", 1335);
    }
    screens.programs[1].inexact = true;
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, reuse));
    if (screens.program_editor_active || !give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 2U, false)) {
        return failed(failure, "Tap did not recheck representability.", 1324);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, reuse));
    if (!screens.program_editor_new || screens.staged_stage_count != 2U || screens.editor_base.id != 0U ||
        screens.editor_base.revision != 0U || screens.editor_base.curing_estimate_s != 0U ||
        memcmp(screens.editor_base.stages, library.programs[1].stages, sizeof(screens.editor_base.stages)) != 0 ||
        !give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false) ||
        screens.editor_base.stages[0].target_c != 120 || screens.request.kind != FURNACE_HMI_OPERATOR_REQUEST_NONE) {
        return failed(failure, "The new draft is not independent.", 1325);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK)));
    if (screens.program_editor_active || screens.request.kind != FURNACE_HMI_OPERATOR_REQUEST_NONE ||
        !show(FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD)) {
        return failed(failure, "Cancel did not discard the draft.", 1326);
    }
    /* A moved source remains usable. A refresh, interrupted read or damaged entry does not. */
    library.programs[0] = library.programs[1];
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, true) ||
        furnace_hmi_probe_button_with_text(screens.root, reuse) != NULL) {
        return failed(failure, "A refreshing library offered a historical draft.", 1327);
    }
    library.programs[0].damaged = true;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false) ||
        furnace_hmi_probe_button_with_text(screens.root, reuse) != NULL) {
        return failed(failure, "A damaged program was offered.", 1328);
    }
    library.programs[0].damaged = false;
    fixture_run_record.interrupted = true;
    if (!give_library(FURNACE_HMI_OPERATOR_LIBRARY_CURRENT, 1U, false) ||
        furnace_hmi_probe_button_with_text(screens.root, reuse) != NULL) {
        return failed(failure, "An interrupted read was offered.", 1329);
    }
    fixture_run_record.interrupted = false;
    if (!give_run_records() || furnace_hmi_probe_button_with_text(screens.root, reuse) == NULL) {
        return failed(failure, "The moved source was lost.", 1330);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, reuse));
    furnace_hmi_operator_request_t request;
    if (!answer_checks() || !no_request()) {
        return failed(failure, "Opening a copy submitted a command.", 1331);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_SAVE_PROGRAM)));
    if (!next_request(FURNACE_HMI_OPERATOR_REQUEST_PROGRAM_SAVE, 91U, &request) ||
        request.program_id != 0U || request.program_revision != 0U || request.program.stage_count != 2U ||
        request.program.stages[0].target_c != 120 || request.program.stages[1].minutes != 10 ||
        !library_answer(91U, FURNACE_HMI_FEEDBACK_ACCEPTED, 0U)) {
        return failed(failure, "Save did not submit an independent program.", 1332);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_first_button(screens.modal));
    if (!show(FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD)) {
        return failed(failure, "Cannot return to the record.", 1333);
    }
    fixture_run_record.state = FURNACE_HMI_RUN_READ_NOT_FOUND;
    if (!give_run_records() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_RECORD_NOT_FOUND)) {
        return failed(failure, "A run no longer stored is not said to be gone.", 1307);
    }

    /* Back to the list; what the controller could not give is said, never shown as empty. */
    furnace_hmi_probe_click(furnace_hmi_probe_button_with_text(screens.root, furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_UI_LAB_BACK)));
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY) {
        return failed(failure, "Back from a run does not return to Run history.", 1308);
    }
    fixture_run_records.stored = 12U;
    if (!give_run_records() ||
        !furnace_hmi_probe_tree_contains(screens.root, "The newest 2 of 12 records are shown.")) {
        return failed(failure, "Records beyond those shown are not said.", 1309);
    }
    fixture_run_records.count = 0U;
    fixture_run_records.stored = 0U;
    fixture_run_records.state = FURNACE_HMI_RUN_READ_UNAVAILABLE;
    if (!give_run_records() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_UNAVAILABLE) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_EMPTY)) {
        return failed(failure, "A controller without run records is shown as having none.", 1310);
    }
    fixture_run_records.state = FURNACE_HMI_RUN_READ_DONE;
    if (!give_run_records() || !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_HISTORY_EMPTY)) {
        return failed(failure, "No runs are not said to be none.", 1311);
    }
    return 0;
}

/* The labs: their simulated controller's runs, opened at once; nothing is asked of a host. */
static int run_history_lab_checks(const char **failure)
{
    uint32_t sequence = 0U;

    if (!show(FURNACE_HMI_OPERATOR_PAGE_RUN_HISTORY) || furnace_hmi_operator_screens_take_run_records_read(&screens) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_OUTCOME_RESTART)) {
        return failed(failure, "The labs do not show their simulated runs.", 1320);
    }
    furnace_hmi_probe_click(furnace_hmi_probe_card_with_text(screens.root, "Manual session · Stopped by the operator · 4 h 00 min"));
    if (screens.page != FURNACE_HMI_OPERATOR_PAGE_RUN_RECORD ||
        furnace_hmi_operator_screens_take_run_record_open(&screens, &sequence) ||
        page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_REUSE) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_MANUAL_ONLY) ||
        !page_says(FURNACE_HMI_UI_STRING_UI_LAB_RUN_TRACE_LEGEND)) {
        return failed(failure, "The labs' controller does not open a run.", 1321);
    }
    return 0;
}

int furnace_hmi_operator_run_history_check(lv_display_t *display, const char **failure)
{
    lv_display_set_resolution(display, 800, 480);
    (void)memset(&content, 0, sizeof(content)); /* a controller */
    reported_limits();
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The operator screens could not be created.", 1299);
    }
    furnace_hmi_probe_settle();
    int result = run_history_controller_checks(failure);

    furnace_hmi_operator_screens_destroy(&screens);
    if (result != 0) {
        return result;
    }
    (void)memset(&content, 0, sizeof(content));
    content.simulated_responses = true; /* the labs */
    furnace_hmi_dashboard_state_initialize(&state);
    ready_status();
    if (!furnace_hmi_operator_screens_create(&screens, lv_screen_active(), &state, &content)) {
        return failed(failure, "The lab screens could not be created.", 1319);
    }
    furnace_hmi_probe_settle();
    result = run_history_lab_checks(failure);
    furnace_hmi_operator_screens_destroy(&screens);
    return result;
}
