# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.24)

project(furnace_hmi_host_tests LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(CTest)
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)

get_filename_component(FURNACE_HMI_REPOSITORY_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
if(NOT TARGET furnace_hmi_foundation)
  add_subdirectory(
    "${FURNACE_HMI_REPOSITORY_ROOT}/app/hmi/foundation"
    "${CMAKE_CURRENT_BINARY_DIR}/foundation"
  )
endif()

if(NOT TARGET furnace_hmi_ui_strings)
  add_subdirectory(
    "${FURNACE_HMI_REPOSITORY_ROOT}/app/hmi/presentation/strings"
    "${CMAKE_CURRENT_BINARY_DIR}/ui_strings"
  )
endif()

if(NOT TARGET furnace_hmi_theme)
  add_subdirectory(
    "${FURNACE_HMI_REPOSITORY_ROOT}/app/hmi/presentation/theme"
    "${CMAKE_CURRENT_BINARY_DIR}/theme"
  )
endif()

if(NOT TARGET furnace_hmi_model)
  add_subdirectory(
    "${FURNACE_HMI_REPOSITORY_ROOT}/app/hmi/model"
    "${CMAKE_CURRENT_BINARY_DIR}/model"
  )
endif()

add_executable(furnace_hmi_foundation_smoke foundation_smoke.c)
target_link_libraries(furnace_hmi_foundation_smoke PRIVATE furnace_hmi::foundation)

add_executable(furnace_hmi_ui_strings_smoke ui_strings_smoke.c)
target_link_libraries(furnace_hmi_ui_strings_smoke PRIVATE furnace_hmi::ui_strings)

add_executable(furnace_hmi_theme_smoke theme_smoke.c)
target_link_libraries(furnace_hmi_theme_smoke PRIVATE furnace_hmi::theme)

add_executable(furnace_hmi_dashboard_model_smoke dashboard_model_smoke.c)
target_link_libraries(furnace_hmi_dashboard_model_smoke PRIVATE furnace_hmi::model)

if(MSVC)
  target_compile_options(furnace_hmi_foundation_smoke PRIVATE /W4 /WX /permissive-)
  target_compile_options(furnace_hmi_ui_strings_smoke PRIVATE /W4 /WX /permissive-)
  target_compile_options(furnace_hmi_theme_smoke PRIVATE /W4 /WX /permissive-)
  target_compile_options(furnace_hmi_dashboard_model_smoke PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(
    furnace_hmi_foundation_smoke PRIVATE -Wall -Wextra -Wpedantic -Werror
  )
  target_compile_options(
    furnace_hmi_ui_strings_smoke PRIVATE -Wall -Wextra -Wpedantic -Werror
  )
  target_compile_options(
    furnace_hmi_theme_smoke PRIVATE -Wall -Wextra -Wpedantic -Werror
  )
  target_compile_options(
    furnace_hmi_dashboard_model_smoke PRIVATE -Wall -Wextra -Wpedantic -Werror
  )
endif()

if(NOT TARGET furnace_hmi_wire)
  add_subdirectory(
    "${FURNACE_HMI_REPOSITORY_ROOT}/app/hmi/protocol/wire"
    "${CMAKE_CURRENT_BINARY_DIR}/wire"
  )
endif()

if(NOT TARGET furnace_hmi_transport)
  add_subdirectory(
    "${FURNACE_HMI_REPOSITORY_ROOT}/app/hmi/transport"
    "${CMAKE_CURRENT_BINARY_DIR}/transport"
  )
endif()

if(NOT TARGET furnace_hmi_client)
  add_subdirectory(
    "${FURNACE_HMI_REPOSITORY_ROOT}/app/hmi/client"
    "${CMAKE_CURRENT_BINARY_DIR}/client"
  )
endif()

# The pinned copy of the controller's codec against the controller's golden vectors
# (ADR-0007, ADR-0009). The vector table is a copied, generated controller artifact.
set(FURNACE_HMI_CONFORMANCE_DIR "${FURNACE_HMI_REPOSITORY_ROOT}/tests/conformance/wire")
add_executable(furnace_hmi_wire_conformance
  "${FURNACE_HMI_CONFORMANCE_DIR}/host_main.c"
  "${FURNACE_HMI_CONFORMANCE_DIR}/wire_conformance.c"
  "${FURNACE_HMI_CONFORMANCE_DIR}/wire_vectors_gen.c"
)
target_include_directories(furnace_hmi_wire_conformance PRIVATE "${FURNACE_HMI_CONFORMANCE_DIR}")
target_link_libraries(furnace_hmi_wire_conformance PRIVATE furnace_hmi::wire)
if(MSVC)
  target_compile_options(furnace_hmi_wire_conformance PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(furnace_hmi_wire_conformance PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME host.wire_conformance COMMAND furnace_hmi_wire_conformance)

set(FURNACE_HMI_CLIENT_TESTS_DIR "${FURNACE_HMI_REPOSITORY_ROOT}/tests/client")
add_executable(furnace_hmi_controller_client_tests
  "${FURNACE_HMI_CLIENT_TESTS_DIR}/host_main.c"
  "${FURNACE_HMI_CLIENT_TESTS_DIR}/controller_client_tests.c"
  "${FURNACE_HMI_CLIENT_TESTS_DIR}/controller_dashboard_tests.c"
)
target_link_libraries(furnace_hmi_controller_client_tests PRIVATE furnace_hmi::client)
if(MSVC)
  target_compile_options(furnace_hmi_controller_client_tests PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(furnace_hmi_controller_client_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME host.controller_client COMMAND furnace_hmi_controller_client_tests)

# SIMULATION ONLY (WI-A06): the labs' simulated PROGRAM_CHECK against the controller's own cases.
set(FURNACE_HMI_SEMANTIC_CONTROLLER_DIR "${FURNACE_HMI_REPOSITORY_ROOT}/simulator/semantic_controller")
add_executable(furnace_hmi_simulated_program_check_tests
  simulated_program_check_tests.c
  "${FURNACE_HMI_SEMANTIC_CONTROLLER_DIR}/src/simulated_program_check.c"
)
target_include_directories(furnace_hmi_simulated_program_check_tests
  PRIVATE "${FURNACE_HMI_SEMANTIC_CONTROLLER_DIR}/include")
target_link_libraries(furnace_hmi_simulated_program_check_tests PRIVATE furnace_hmi::model)
if(MSVC)
  target_compile_options(furnace_hmi_simulated_program_check_tests PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(furnace_hmi_simulated_program_check_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME host.simulated_program_check COMMAND furnace_hmi_simulated_program_check_tests)
add_test(
  NAME tools.controller_wire_copy
  COMMAND "${Python3_EXECUTABLE}" "${FURNACE_HMI_REPOSITORY_ROOT}/tools/sync_controller_wire.py" --check
)

add_test(NAME host.foundation_probe COMMAND furnace_hmi_foundation_smoke)
add_test(NAME host.ui_strings_catalog COMMAND furnace_hmi_ui_strings_smoke)
add_test(NAME host.theme_palette COMMAND furnace_hmi_theme_smoke)
add_test(
  NAME tools.theme_generated
  COMMAND "${Python3_EXECUTABLE}" tools/build_theme.py --check
)
add_test(
  NAME tools.strings_generated
  COMMAND "${Python3_EXECUTABLE}" tools/build_strings.py --check
)
add_test(
  NAME tools.theme_language_lint
  COMMAND "${Python3_EXECUTABLE}" tools/check_theme_language.py
)
add_test(NAME host.dashboard_model COMMAND furnace_hmi_dashboard_model_smoke)
add_test(
  NAME tools.codebase_index
  COMMAND
    "${Python3_EXECUTABLE}"
    -m unittest discover
    -s tools/tests
    -p test_codebase_index.py
    -v
)
add_test(
  NAME tools.bootstrap_zephyr
  COMMAND
    "${Python3_EXECUTABLE}"
    -m unittest discover
    -s tools/tests
    -p test_bootstrap_zephyr.py
    -v
)
add_test(
  NAME tools.desktop_ui
  COMMAND
    "${Python3_EXECUTABLE}"
    -m unittest discover
    -s tools/tests
    -p test_run_desktop_ui.py
    -v
)
add_test(
  NAME tools.ui_lab_workflow
  COMMAND
    "${Python3_EXECUTABLE}"
    -m unittest discover
    -s tools/tests
    -p test_run_ui_lab.py
    -v
)
add_test(
  NAME tools.foundation_workflow
  COMMAND
    "${Python3_EXECUTABLE}"
    -m unittest discover
    -s tools/tests
    -p test_run_foundation.py
    -v
)
set_tests_properties(
  tools.codebase_index
  tools.bootstrap_zephyr
  tools.desktop_ui
  tools.ui_lab_workflow
  tools.foundation_workflow
  tools.theme_generated
  tools.strings_generated
  tools.theme_language_lint
  PROPERTIES
    WORKING_DIRECTORY "${FURNACE_HMI_REPOSITORY_ROOT}"
    TIMEOUT 30
)
