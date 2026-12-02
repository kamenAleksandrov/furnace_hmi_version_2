/* SPDX-License-Identifier: Apache-2.0 */

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <furnace_hmi/availability_presentation_checks.h>
#include <furnace_hmi/development_marker.h>
#include <furnace_hmi/operator_content_checks.h>
#include <furnace_hmi/foundation.h>
#include <furnace_hmi/state_availability_view.h>
#include <furnace_hmi/ui_strings.h>
#include <lvgl.h>
#include <SDL.h>

#if !defined(FURNACE_HMI_DESKTOP_WIDTH) || !defined(FURNACE_HMI_DESKTOP_HEIGHT)
#error "Desktop window dimensions must be supplied by the target build."
#endif

typedef struct {
    lv_obj_t *button;
    lv_obj_t *status_label;
    lv_obj_t *text_area;
    uint32_t input_event_count;
} input_diagnostic_view_t;

static void input_event_callback(lv_event_t *event)
{
    char status_text[64];
    input_diagnostic_view_t *view = lv_event_get_user_data(event);

    ++view->input_event_count;
    (void)snprintf(
        status_text,
        sizeof(status_text),
        "%s: %" PRIu32,
        furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_INPUT_EVENTS_LABEL),
        view->input_event_count
    );
    lv_label_set_text(view->status_label, status_text);
}

static void create_input_diagnostic_view(input_diagnostic_view_t *view)
{
    char probe_text[64];
    lv_obj_t *screen = lv_screen_active();
    lv_obj_t *title = lv_label_create(screen);
    lv_obj_t *description = lv_label_create(screen);
    lv_obj_t *probe_label = lv_label_create(screen);
    lv_obj_t *button_label;

    view->status_label = lv_label_create(screen);
    view->button = lv_button_create(screen);
    button_label = lv_label_create(view->button);
    view->text_area = lv_textarea_create(screen);

    lv_obj_set_style_pad_all(screen, 32, LV_PART_MAIN);
    lv_obj_set_style_pad_row(screen, 14, LV_PART_MAIN);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        screen,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_label_set_text(
        title,
        furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_FOUNDATION_VIEW_TITLE)
    );
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, LV_PART_MAIN);

    lv_label_set_text(
        description,
        furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_FOUNDATION_DESCRIPTION)
    );
    lv_obj_set_width(description, 680);
    lv_label_set_long_mode(description, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(description, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

    (void)snprintf(
        probe_text,
        sizeof(probe_text),
        "%s: %" PRIu32,
        furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_BUILD_PROBE_LABEL),
        furnace_hmi_foundation_probe_version()
    );
    lv_label_set_text(probe_label, probe_text);

    (void)snprintf(
        probe_text,
        sizeof(probe_text),
        "%s: 0",
        furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_INPUT_EVENTS_LABEL)
    );
    lv_label_set_text(view->status_label, probe_text);

    lv_label_set_text(
        button_label,
        furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_INPUT_ACTION_LABEL)
    );
    lv_obj_center(button_label);
    lv_obj_add_event_cb(view->button, input_event_callback, LV_EVENT_CLICKED, view);

    lv_textarea_set_one_line(view->text_area, true);
    lv_textarea_set_placeholder_text(
        view->text_area,
        furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_TEXT_INPUT_PLACEHOLDER)
    );
    lv_obj_set_width(view->text_area, 420);

    lv_group_t *input_group = lv_group_create();
    lv_group_set_default(input_group);
    lv_group_add_obj(input_group, view->button);
    lv_group_add_obj(input_group, view->text_area);

    lv_indev_t *keyboard = lv_sdl_keyboard_create();
    lv_indev_t *mouse_wheel = lv_sdl_mousewheel_create();
    (void)lv_sdl_mouse_create();
    lv_indev_set_group(keyboard, input_group);
    lv_indev_set_group(mouse_wheel, input_group);
}

static void handle_timers(uint32_t iterations)
{
    for(uint32_t iteration = 0; iteration < iterations; ++iteration) {
        uint32_t delay_ms = lv_timer_handler();
        if(delay_ms == LV_NO_TIMER_READY || delay_ms > UINT32_C(20)) {
            delay_ms = UINT32_C(5);
        }
        lv_delay_ms(delay_ms);
    }
}

static bool push_mouse_event(
    uint32_t type,
    uint32_t window_id,
    int32_t x,
    int32_t y
)
{
    SDL_Event event = {0};

    event.type = type;
    if(type == SDL_MOUSEMOTION) {
        event.motion.windowID = window_id;
        event.motion.x = x;
        event.motion.y = y;
    }
    else {
        event.button.windowID = window_id;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.state = type == SDL_MOUSEBUTTONDOWN ? SDL_PRESSED : SDL_RELEASED;
        event.button.x = x;
        event.button.y = y;
    }

    return SDL_PushEvent(&event) == 1;
}

static int run_input_smoke_test(lv_display_t *display, input_diagnostic_view_t *view)
{
    SDL_Window *window = lv_sdl_window_get_window(display);
    SDL_Event text_event = {0};
    lv_area_t button_area;
    uint32_t window_id;
    int32_t button_x;
    int32_t button_y;

    if(window == NULL) {
        (void)fprintf(stderr, "SDL window lookup failed.\n");
        return 3;
    }

    lv_obj_update_layout(lv_screen_active());
    lv_obj_get_coords(view->button, &button_area);
    button_x = button_area.x1 + (button_area.x2 - button_area.x1) / 2;
    button_y = button_area.y1 + (button_area.y2 - button_area.y1) / 2;
    window_id = SDL_GetWindowID(window);

    if(
        !push_mouse_event(SDL_MOUSEMOTION, window_id, button_x, button_y)
        || !push_mouse_event(SDL_MOUSEBUTTONDOWN, window_id, button_x, button_y)
        || !push_mouse_event(SDL_MOUSEBUTTONUP, window_id, button_x, button_y)
    ) {
        (void)fprintf(stderr, "SDL pointer event injection failed.\n");
        return 4;
    }
    handle_timers(UINT32_C(30));
    if(view->input_event_count != UINT32_C(1)) {
        (void)fprintf(stderr, "SDL pointer input did not reach the LVGL widget.\n");
        return 5;
    }

    lv_group_focus_obj(view->text_area);
    text_event.type = SDL_TEXTINPUT;
    text_event.text.windowID = window_id;
    (void)snprintf(text_event.text.text, sizeof(text_event.text.text), "%s", "input");
    if(SDL_PushEvent(&text_event) != 1) {
        (void)fprintf(stderr, "SDL text event injection failed.\n");
        return 6;
    }
    handle_timers(UINT32_C(30));
    if(strcmp(lv_textarea_get_text(view->text_area), "input") != 0) {
        (void)fprintf(stderr, "SDL keyboard input did not reach the LVGL widget.\n");
        return 7;
    }

    return 0;
}

int main(int argc, char **argv)
{
    const bool input_smoke_test = argc == 2 && strcmp(argv[1], "--smoke-test") == 0;
    const bool presentation_smoke_test =
        argc == 2 && strcmp(argv[1], "--presentation-smoke-test") == 0;
    const bool operator_content_smoke_test =
        argc == 2 && strcmp(argv[1], "--operator-content-smoke-test") == 0;
    input_diagnostic_view_t diagnostic_view = {0};
    furnace_hmi_state_availability_view_state_t initial_state = {0};
    furnace_hmi_state_availability_view_t availability_view = {0};

    if (argc > 2 ||
        (argc == 2 && !input_smoke_test && !presentation_smoke_test && !operator_content_smoke_test)) {
        (void)fprintf(
            stderr,
            "Usage: furnace_hmi_desktop "
            "[--smoke-test|--presentation-smoke-test|--operator-content-smoke-test]\n"
        );
        return 64;
    }

    if (furnace_hmi_foundation_probe_version() != FURNACE_HMI_FOUNDATION_PROBE_VERSION) {
        (void)fprintf(stderr, "Portable foundation build probe mismatch.\n");
        return 1;
    }

    lv_init();
    lv_display_t *display = lv_sdl_window_create(
        FURNACE_HMI_DESKTOP_WIDTH,
        FURNACE_HMI_DESKTOP_HEIGHT
    );
    if(display == NULL) {
        (void)fprintf(stderr, "SDL display creation failed.\n");
        return 2;
    }
    lv_sdl_window_set_title(
        display,
        furnace_hmi_ui_string(FURNACE_HMI_UI_STRING_APPLICATION_TITLE)
    );
    lv_sdl_window_set_resizeable(display, false);

    if (input_smoke_test) {
        create_input_diagnostic_view(&diagnostic_view);
        return run_input_smoke_test(display, &diagnostic_view);
    }
    if (operator_content_smoke_test) {
        const char *failure = NULL;
        int result = furnace_hmi_operator_content_check(display, &failure);

        if (result == 0) {
            result = furnace_hmi_operator_lifecycle_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_manual_command_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_fault_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_library_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_library_command_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_start_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_library_review_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_diagnostics_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_limits_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_clock_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_recording_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_run_history_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_log_filters_check(display, &failure);
        }
        if (result == 0) {
            result = furnace_hmi_operator_health_check(display, &failure);
        }

        if (result != 0) {
            (void)fprintf(stderr, "%s\n", failure);
        }
        return result;
    }
    if (presentation_smoke_test) {
        const char *failure = NULL;
        const int result = furnace_hmi_availability_presentation_check(display, &failure);

        if (result != 0) {
            (void)fprintf(stderr, "%s\n", failure);
        }
        return result;
    }
    if (!furnace_hmi_state_availability_view_create(
            &availability_view,
            lv_screen_active(),
            &initial_state
        )) {
        (void)fprintf(stderr, "State-availability view creation failed.\n");
        return 13;
    }
    if (!furnace_hmi_development_marker_create(
            availability_view.root,
            FURNACE_HMI_UI_STRING_DESKTOP_DEVELOPMENT_LABEL
        )) {
        furnace_hmi_state_availability_view_destroy(&availability_view);
        (void)fprintf(stderr, "Desktop development marker creation failed.\n");
        return 16;
    }
    (void)lv_sdl_mouse_create();

    for(;;) {
        handle_timers(UINT32_C(1));
    }
}
