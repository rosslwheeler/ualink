cmake_minimum_required(VERSION 3.20)

project(ualink_model LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON CACHE BOOL "Export compile_commands.json" FORCE)

# =============================================================================
# Build Options
# =============================================================================

# Coverage build option
option(ENABLE_COVERAGE "Enable code coverage instrumentation" OFF)

# AddressSanitizer build option
option(ENABLE_ASAN "Enable AddressSanitizer (memory error detection)" OFF)

# Tracy profiler integration
option(UALINK_ENABLE_TRACY "Enable Tracy profiling/tracing integration" ON)

# =============================================================================
# Coverage Configuration
# =============================================================================
if(ENABLE_COVERAGE)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(STATUS "Code coverage enabled")

    add_compile_options(
      --coverage
      -O0
      -g
    )

    add_link_options(--coverage)

    add_custom_target(coverage
      COMMAND ${CMAKE_COMMAND} -E make_directory coverage
      COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
      COMMAND lcov --gcov-tool gcov-14 --capture --directory . --output-file coverage/coverage.info
      COMMAND lcov --gcov-tool gcov-14 --remove coverage/coverage.info '/usr/*' '*/tests/*' '*/third-party/*' --output-file coverage/coverage.info --ignore-errors unused
      COMMAND genhtml coverage/coverage.info --output-directory coverage/html
      WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
      COMMENT "Generating code coverage report"
    )
  else()
    message(WARNING "Code coverage only supported on GCC and Clang")
  endif()
endif()

# =============================================================================
# AddressSanitizer Configuration
# =============================================================================
if(ENABLE_ASAN)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(STATUS "AddressSanitizer enabled")

    add_compile_options(
      -fsanitize=address
      -fsanitize=undefined
      -fno-omit-frame-pointer
      -fno-optimize-sibling-calls
      -O1
      -g
    )

    add_link_options(
      -fsanitize=address
      -fsanitize=undefined
    )
  else()
    message(WARNING "AddressSanitizer only supported on GCC and Clang")
  endif()
endif()

add_library(ualink_model STATIC
  src/dl_flit.cpp
  src/dl_messages.cpp
  src/dl_message_queue.cpp
  src/dl_message_processor.cpp
  src/dl_tx_controller.cpp
  src/dl_rx_controller.cpp
  src/crc.cpp
  src/dl_replay.cpp
  src/dl_pacing.cpp
  src/dl_error_injection.cpp
  src/dl_command.cpp
  src/tl_flit.cpp
  src/tl_fields.cpp
  src/tl_half_flit.cpp
  src/tl_flit_builder.cpp
  src/tl_dl_serializer.cpp
  src/tl_credit_manager.cpp
  src/tl_message.cpp
  src/tl_credit_protocol.cpp
  src/tl_controller.cpp
  src/upli_tl_interface.cpp
  src/memory_model.cpp
  src/security_iv.cpp
  src/ualink_endpoint.cpp
  src/upli_channel.cpp
  src/upli_credit.cpp
  src/upli_message.cpp
  src/initiator_driver.cpp
  src/target_driver.cpp
  src/simulated_system.cpp
)

target_include_directories(ualink_model
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/bit_fields/include
)

target_compile_features(ualink_model PUBLIC cxx_std_23)

# Enable strict warnings
target_compile_options(ualink_model PRIVATE
  -Wall
  -Wextra
  -Wpedantic
  -Werror
)

# Tracy integration - always include headers, optionally enable profiling
set(TRACY_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/third-party/tracy)
if (EXISTS ${TRACY_ROOT}/public/tracy/Tracy.hpp)
    target_include_directories(ualink_model PUBLIC ${TRACY_ROOT}/public ${TRACY_ROOT}/public/tracy)
    if (UALINK_ENABLE_TRACY)
        add_subdirectory(${TRACY_ROOT} third-party/tracy_build)
        target_link_libraries(ualink_model PUBLIC Tracy::TracyClient)
        target_compile_definitions(ualink_model PUBLIC TRACY_ENABLE)
    endif()
else()
    message(WARNING "Tracy submodule not found at third-party/tracy. Run 'git submodule update --init --recursive'")
endif()

enable_testing()

# Helper function to reduce boilerplate for test targets
function(add_ualink_test name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE ualink_model)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

add_ualink_test(ualink_dl_flit_test tests/dl_flit_test.cpp)
add_ualink_test(ualink_crc_test tests/crc_test.cpp)
add_ualink_test(ualink_dl_replay_test tests/dl_replay_test.cpp)
add_ualink_test(ualink_dl_pacing_test tests/dl_pacing_test.cpp)
add_ualink_test(ualink_dl_error_injection_test tests/dl_error_injection_test.cpp)
add_ualink_test(ualink_tl_flit_test tests/tl_flit_test.cpp)
add_ualink_test(ualink_endpoint_test tests/ualink_endpoint_test.cpp)
add_ualink_test(ualink_dl_command_test tests/dl_command_test.cpp)
add_ualink_test(ualink_upli_channel_test tests/upli_channel_test.cpp)
add_ualink_test(ualink_upli_credit_test tests/upli_credit_test.cpp)
add_ualink_test(ualink_upli_message_test tests/upli_message_test.cpp)
add_ualink_test(ualink_dl_messages_test tests/dl_messages_test.cpp)
add_ualink_test(ualink_tl_fields_test tests/tl_fields_test.cpp)
add_ualink_test(ualink_security_iv_test tests/security_iv_test.cpp)
add_ualink_test(ualink_dl_link_state_test tests/dl_link_state_test.cpp)
add_ualink_test(ualink_dl_message_queue_test tests/dl_message_queue_test.cpp)
add_ualink_test(ualink_dl_flit_message_integration_test tests/dl_flit_message_integration_test.cpp)
add_ualink_test(ualink_dl_message_processor_test tests/dl_message_processor_test.cpp)
add_ualink_test(ualink_dl_end_to_end_test tests/dl_end_to_end_test.cpp)
add_ualink_test(ualink_dl_tx_controller_test tests/dl_tx_controller_test.cpp)
add_ualink_test(ualink_dl_rx_controller_test tests/dl_rx_controller_test.cpp)
add_ualink_test(ualink_dl_tx_rx_integration_test tests/dl_tx_rx_integration_test.cpp)
add_ualink_test(ualink_dl_link_reliability_test tests/dl_link_reliability_test.cpp)
add_ualink_test(ualink_tl_half_flit_test tests/tl_half_flit_test.cpp)
add_ualink_test(ualink_tl_flit_builder_test tests/tl_flit_builder_test.cpp)
add_ualink_test(ualink_tl_dl_integration_test tests/tl_dl_integration_test.cpp)
add_ualink_test(ualink_tl_credit_manager_test tests/tl_credit_manager_test.cpp)
add_ualink_test(ualink_tl_message_test tests/tl_message_test.cpp)
add_ualink_test(ualink_tl_credit_protocol_test tests/tl_credit_protocol_test.cpp)
add_ualink_test(ualink_tl_controller_test tests/tl_controller_test.cpp)
add_ualink_test(ualink_upli_tl_interface_test tests/upli_tl_interface_test.cpp)
add_ualink_test(ualink_memory_model_test tests/memory_model_test.cpp)
add_ualink_test(ualink_error_codes_test tests/error_codes_test.cpp)
add_ualink_test(ualink_end_to_end_test tests/ualink_end_to_end_test.cpp)
add_ualink_test(ualink_wire_simulation_test tests/ualink_wire_simulation_test.cpp)
add_ualink_test(ualink_driver_test tests/driver_test.cpp)
add_ualink_test(ualink_simulated_system_test tests/simulated_system_test.cpp)
