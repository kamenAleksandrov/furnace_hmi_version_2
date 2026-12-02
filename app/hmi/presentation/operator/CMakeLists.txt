# SPDX-License-Identifier: Apache-2.0

# The operator screens (Home, Programs, Running, Manual, Settings, Device): one
# implementation for every LVGL build (Phase 21 M21-2b). Moved from the host UI
# lab; the lab, the desktop program and the Zephyr application compose it.
add_library(
  furnace_hmi_operator_screens
  STATIC
  src/operator_diagnostics.c
  src/operator_screens.c
  src/operator_theme.c
)
add_library(
  furnace_hmi::operator_screens
  ALIAS furnace_hmi_operator_screens
)

target_include_directories(
  furnace_hmi_operator_screens
  PUBLIC include
)
target_link_libraries(
  furnace_hmi_operator_screens
  PUBLIC lvgl::lvgl furnace_hmi::model furnace_hmi::theme
  PRIVATE furnace_hmi::ui_strings furnace_hmi::fonts furnace_hmi::icons
)
target_compile_features(
  furnace_hmi_operator_screens
  PUBLIC c_std_17
)

# WI-H10: the Cyrillic (BDS) touch keyboard layout is a build or commissioning
# configuration, not an operator setting. Zephyr builds use the Kconfig symbol of
# the same name (app/zephyr/Kconfig); host and lab builds use this option.
option(CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD
       "Offer the Cyrillic (BDS) layout on the text keyboard" OFF)
if(CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD)
  target_compile_definitions(
    furnace_hmi_operator_screens
    PRIVATE CONFIG_FURNACE_HMI_CYRILLIC_KEYBOARD=1
  )
endif()

if(MSVC)
  target_compile_options(
    furnace_hmi_operator_screens
    PRIVATE /W4 /WX /permissive-
  )
else()
  target_compile_options(
    furnace_hmi_operator_screens
    PRIVATE -Wall -Wextra -Wpedantic -Werror
  )
endif()
