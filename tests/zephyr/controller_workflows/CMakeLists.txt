# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.28.0)

find_package(Zephyr 4.4.0 EXACT REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(furnace_hmi_zephyr_controller_workflows LANGUAGES C)

set(FURNACE_HMI_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../..")
set(FURNACE_HMI_WIRE_DIR "${FURNACE_HMI_ROOT}/app/hmi/protocol/wire")

target_sources(app PRIVATE
  src/main.c
  "${FURNACE_HMI_ROOT}/app/zephyr/src/controller_link.c"
  "${FURNACE_HMI_ROOT}/app/hmi/client/src/controller_client.c"
  "${FURNACE_HMI_ROOT}/app/hmi/client/src/controller_dashboard.c"
  "${FURNACE_HMI_ROOT}/app/hmi/client/src/controller_diagnostics.c"
  "${FURNACE_HMI_ROOT}/app/hmi/client/src/controller_run_records.c"
  "${FURNACE_HMI_ROOT}/app/hmi/client/src/controller_program_check.c"
  "${FURNACE_HMI_ROOT}/app/hmi/client/src/controller_library.c"
  "${FURNACE_HMI_ROOT}/app/hmi/model/src/dashboard_model.c"
  "${FURNACE_HMI_WIRE_DIR}/src/crc32.c"
  "${FURNACE_HMI_WIRE_DIR}/src/wire_frame.c"
  "${FURNACE_HMI_WIRE_DIR}/src/wire_messages.c"
)

target_include_directories(app PRIVATE
  "${FURNACE_HMI_ROOT}/app/zephyr/src"
  "${FURNACE_HMI_ROOT}/app/hmi/client/include"
  "${FURNACE_HMI_ROOT}/app/hmi/model/include"
  "${FURNACE_HMI_ROOT}/app/hmi/transport/include"
  "${FURNACE_HMI_WIRE_DIR}/include"
)
