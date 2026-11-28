cmake_minimum_required(VERSION 3.20)

add_executable(tpms_host_tests
  main.cpp
  test_protocol.cpp
  test_state_report.cpp
  test_diagnostic.cpp
  test_diag_session.cpp
  test_wheels.cpp
  test_registry.cpp
  test_assignment_store.cpp
  test_sightings.cpp
  test_display.cpp
  test_ui_controller.cpp
  test_differential.cpp
)
target_link_libraries(tpms_host_tests PRIVATE tpms_core)
target_compile_definitions(tpms_host_tests PRIVATE
  TPMS_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures"
)

add_test(NAME host_tests COMMAND tpms_host_tests)

add_test(NAME replay_demo
  COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/run_replay_demo.sh
          $<TARGET_FILE:tpms_replay>
          ${CMAKE_SOURCE_DIR}/tests/fixtures/replay_demo.jsonl
)
