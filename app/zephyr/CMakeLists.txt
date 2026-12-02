# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.28.0)

# The LVGL presentation is built for boards with a display: for now
# native_sim/native/64, whose SDL display opens a window on the host. Other
# boards (qemu_x86) build the console probe.
if(BOARD MATCHES "^native_sim/native/64")
  list(APPEND EXTRA_CONF_FILE "${CMAKE_CURRENT_LIST_DIR}/gui.conf")
endif()

find_package(Zephyr 4.4.0 EXACT REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(furnace_hmi_zephyr_foundation LANGUAGES C)

set(FURNACE_HMI_FOUNDATION_DIR "${CMAKE_CURRENT_LIST_DIR}/../hmi/foundation")
set(FURNACE_HMI_MODEL_DIR "${CMAKE_CURRENT_LIST_DIR}/../hmi/model")
set(FURNACE_HMI_STRINGS_DIR "${CMAKE_CURRENT_LIST_DIR}/../hmi/presentation/strings")
set(FURNACE_HMI_AVAILABILITY_DIR "${CMAKE_CURRENT_LIST_DIR}/../hmi/presentation/state_availability")

target_sources(app PRIVATE
  "${FURNACE_HMI_FOUNDATION_DIR}/src/foundation.c"
  "${FURNACE_HMI_MODEL_DIR}/src/dashboard_model.c"
  "${FURNACE_HMI_STRINGS_DIR}/src/ui_strings.c"
  "${FURNACE_HMI_STRINGS_DIR}/generated/ui_strings_catalogue.c"
)

target_include_directories(app PRIVATE
  "${FURNACE_HMI_FOUNDATION_DIR}/include"
  "${FURNACE_HMI_MODEL_DIR}/include"
  "${FURNACE_HMI_STRINGS_DIR}/include"
  "${FURNACE_HMI_STRINGS_DIR}/src"
)

if(BOARD STREQUAL "native_sim" AND BOARD_QUALIFIERS MATCHES "^/?native/64$" AND NOT CONFIG_LVGL)
  message(FATAL_ERROR "native_sim/native/64 builds the LVGL application: pass the board with -b "
                      "(or -DBOARD) so that gui.conf is applied")
endif()

if(CONFIG_LVGL)
  # The GUI build is the HMI: the operator screens (Phase 21 M21-2b) and the
  # controller link (M21-3).
  set(FURNACE_HMI_PRESENTATION_DIR "${CMAKE_CURRENT_LIST_DIR}/../hmi/presentation")
  set(FURNACE_HMI_MARKER_DIR "${FURNACE_HMI_PRESENTATION_DIR}/development_marker")
  set(FURNACE_HMI_OPERATOR_DIR "${FURNACE_HMI_PRESENTATION_DIR}/operator")
  set(FURNACE_HMI_FONTS_DIR "${FURNACE_HMI_PRESENTATION_DIR}/fonts")
  set(FURNACE_HMI_ICONS_DIR "${FURNACE_HMI_PRESENTATION_DIR}/icons")
  set(FURNACE_HMI_THEME_DIR "${FURNACE_HMI_PRESENTATION_DIR}/theme")
  set(FURNACE_HMI_CLIENT_DIR "${CMAKE_CURRENT_LIST_DIR}/../hmi/client")
  set(FURNACE_HMI_TRANSPORT_DIR "${CMAKE_CURRENT_LIST_DIR}/../hmi/transport")
  set(FURNACE_HMI_WIRE_DIR "${CMAKE_CURRENT_LIST_DIR}/../hmi/protocol/wire")
  file(GLOB FURNACE_HMI_FONT_SOURCES "${FURNACE_HMI_FONTS_DIR}/generated/*.c")
  target_sources(app PRIVATE
    src/gui_main.c
    src/gui_host.c
    src/controller_link.c
    src/operator_commands.c
    src/operator_library.c
    "${FURNACE_HMI_OPERATOR_DIR}/src/operator_diagnostics.c"
    "${FURNACE_HMI_OPERATOR_DIR}/src/operator_screens.c"
    "${FURNACE_HMI_OPERATOR_DIR}/src/operator_theme.c"
    "${FURNACE_HMI_MARKER_DIR}/src/development_marker.c"
    ${FURNACE_HMI_FONT_SOURCES}
    "${FURNACE_HMI_ICONS_DIR}/generated/hmi_icons.c"
    "${FURNACE_HMI_ICONS_DIR}/generated/support_qr.c"
    "${FURNACE_HMI_THEME_DIR}/generated/hmi_theme.c"
    "${FURNACE_HMI_CLIENT_DIR}/src/controller_client.c"
    "${FURNACE_HMI_CLIENT_DIR}/src/controller_diagnostics.c"
    "${FURNACE_HMI_CLIENT_DIR}/src/controller_run_records.c"
    "${FURNACE_HMI_CLIENT_DIR}/src/controller_program_check.c"
    "${FURNACE_HMI_CLIENT_DIR}/src/controller_library.c"
    "${FURNACE_HMI_CLIENT_DIR}/src/controller_dashboard.c"
    "${FURNACE_HMI_WIRE_DIR}/src/crc32.c"
    "${FURNACE_HMI_WIRE_DIR}/src/wire_frame.c"
    "${FURNACE_HMI_WIRE_DIR}/src/wire_messages.c"
  )
  target_include_directories(app PRIVATE
    "${FURNACE_HMI_OPERATOR_DIR}/include"
    "${FURNACE_HMI_MARKER_DIR}/include"
    "${FURNACE_HMI_FONTS_DIR}/include"
    "${FURNACE_HMI_ICONS_DIR}/include"
    "${FURNACE_HMI_THEME_DIR}/include"
    "${FURNACE_HMI_CLIENT_DIR}/include"
    "${FURNACE_HMI_TRANSPORT_DIR}/include"
    "${FURNACE_HMI_WIRE_DIR}/include"
  )
else()
  target_sources(app PRIVATE src/main.c)
endif()
