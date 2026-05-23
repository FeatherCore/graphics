cmake_minimum_required(VERSION 3.16)

project(fgfx LANGUAGES C)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

option(FGFX_WITH_SDL_VIEWER "Build optional SDL host vector viewer" OFF)
option(FGFX_WITH_NEMAP_STM32
       "Build optional STM32 NEMAP platform glue" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(FGFX_NEMAP_SOURCES
  clang/src/backends/nemap/fgfx_nemap_backend.c
  clang/src/backends/nemap/fgfx_nemap_caps.c
  clang/src/backends/nemap/fgfx_nemap_command_stream.c
  clang/src/backends/nemap/fgfx_nemap_formats.c
  clang/src/backends/nemap/fgfx_nemap_platform_control.c
  clang/src/backends/nemap/platform/fgfx_nemap_platform_null.c
)

if(FGFX_WITH_NEMAP_STM32)
  list(APPEND FGFX_NEMAP_SOURCES
    clang/src/backends/nemap/platform/stm32/fgfx_nemap_stm32_common.c
    clang/src/backends/nemap/platform/stm32/fgfx_nemap_stm32h7rs.c
    clang/src/backends/nemap/platform/stm32/fgfx_nemap_stm32u5.c
    clang/src/backends/nemap/platform/stm32/fgfx_nemap_stm32n6.c
  )
endif()

add_library(fgfx STATIC
  clang/src/core/fgfx_display_list.c
  clang/src/core/fgfx_display_list_2d.c
  clang/src/core/fgfx_display_list_3d.c
  clang/src/core/fgfx_display_list_state.c
  clang/src/core/fgfx_transform.c
  clang/src/core/fgfx_context.c
  clang/src/core/fgfx_fallback_cache.c
  clang/src/core/fgfx_encoder.c
  clang/src/core/fgfx_frame_graph.c
  clang/src/core/fgfx_geometry.c
  clang/src/core/fgfx_planned_executor.c
  clang/src/core/fgfx_planner.c
  clang/src/core/fgfx_planner_dirty.c
  clang/src/core/planner/fgfx_planner_abstract_blockers.c
  clang/src/core/planner/fgfx_planner_abstract_commands.c
  clang/src/core/planner/fgfx_planner_abstract_packets.c
  clang/src/core/planner/fgfx_planner_capability.c
  clang/src/core/planner/fgfx_planner_chain_readiness.c
  clang/src/core/planner/fgfx_planner_chain_resources.c
  clang/src/core/planner/fgfx_planner_chains.c
  clang/src/core/planner/fgfx_planner_command_splits.c
  clang/src/core/planner/fgfx_planner_command_islands.c
  clang/src/core/planner/fgfx_planner_cost_policy.c
  clang/src/core/planner/fgfx_planner_dry_run_encode.c
  clang/src/core/planner/fgfx_planner_encode_adapter.c
  clang/src/core/planner/fgfx_planner_fallback_placement_bridge.c
  clang/src/core/planner/fgfx_planner_fallback_placement.c
  clang/src/core/planner/fgfx_planner_fallback_placement_records.c
  clang/src/core/planner/fgfx_planner_fallback_workspace.c
  clang/src/core/planner/fgfx_planner_pass_build.c
  clang/src/core/planner/fgfx_planner_pass_capability.c
  clang/src/core/planner/fgfx_planner_pass_classify.c
  clang/src/core/planner/fgfx_planner_capability_blockers.c
  clang/src/core/planner/fgfx_planner_capability_blockers_2d.c
  clang/src/core/planner/fgfx_planner_capability_blockers_3d.c
  clang/src/core/planner/fgfx_planner_capability_blockers_3d_basic.c
  clang/src/core/planner/fgfx_planner_capability_blockers_3d_material.c
  clang/src/core/planner/fgfx_planner_capability_blockers_3d_state.c
  clang/src/core/planner/fgfx_planner_capability_blockers_3d_vertex.c
  clang/src/core/planner/fgfx_planner_capability_2d.c
  clang/src/core/planner/fgfx_planner_capability_3d.c
  clang/src/core/planner/fgfx_planner_capability_3d_basic.c
  clang/src/core/planner/fgfx_planner_capability_3d_material.c
  clang/src/core/planner/fgfx_planner_capability_3d_state.c
  clang/src/core/planner/fgfx_planner_capability_3d_vertex.c
  clang/src/core/planner/fgfx_planner_capability_support.c
  clang/src/core/planner/fgfx_planner_pass_cost.c
  clang/src/core/planner/fgfx_planner_pass_fallback_cache.c
  clang/src/core/planner/fgfx_planner_pass_records.c
  clang/src/core/planner/fgfx_planner_pass_storage.c
  clang/src/core/planner/fgfx_planner_resource_contracts.c
  clang/src/core/planner/fgfx_planner_resource_inputs.c
  clang/src/core/planner/fgfx_planner_resource_records.c
  clang/src/core/planner/fgfx_planner_resource_requirements.c
  clang/src/core/fgfx_resource.c
  clang/src/core/fgfx_resource_cache.c
  clang/src/core/fgfx_surface_state.c
  clang/src/core/fgfx_text.c
  clang/src/backends/soft/fgfx_soft.c
  clang/src/backends/soft/fgfx_soft/common.c
  clang/src/backends/soft/fgfx_soft/ops2d.c
  clang/src/backends/soft/fgfx_soft/ops3d.c
  clang/src/backends/blitter2d/fgfx_blitter2d.c
  ${FGFX_NEMAP_SOURCES}
  clang/src/diagnostics/trace/fgfx_trace.c
)

target_include_directories(fgfx PUBLIC clang/include)

if(FGFX_WITH_NEMAP_STM32)
  target_compile_definitions(fgfx PRIVATE FGFX_WITH_NEMAP_STM32=1)
endif()

if(NOT MSVC)
  target_compile_options(fgfx PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(fgfx PUBLIC m)

enable_testing()

file(GLOB_RECURSE FGFX_VECTOR_FILES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors/*.json"
)

set(FGFX_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
set(FGFX_VECTOR_TEST_INC "${FGFX_GENERATED_DIR}/fgfx_vector_tests.inc")
set(FGFX_VECTOR_SCENE_INC "${FGFX_GENERATED_DIR}/fgfx_vector_scenes.inc")

add_custom_command(
  OUTPUT "${FGFX_VECTOR_TEST_INC}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${FGFX_GENERATED_DIR}"
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_vector_codegen.py"
          --lang clang
          --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors"
          --output "${FGFX_VECTOR_TEST_INC}"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_vector_codegen.py"
          ${FGFX_VECTOR_FILES}
  VERBATIM
)

add_custom_target(fgfx_vector_codegen DEPENDS "${FGFX_VECTOR_TEST_INC}")

add_custom_command(
  OUTPUT "${FGFX_VECTOR_SCENE_INC}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${FGFX_GENERATED_DIR}"
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_vector_codegen.py"
          --lang clang-scenes
          --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors"
          --output "${FGFX_VECTOR_SCENE_INC}"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_vector_codegen.py"
          ${FGFX_VECTOR_FILES}
  VERBATIM
)

add_custom_target(fgfx_vector_scene_codegen DEPENDS "${FGFX_VECTOR_SCENE_INC}")

add_executable(fgfx_clang_smoke clang/tests/test_soft.c)
target_link_libraries(fgfx_clang_smoke PRIVATE fgfx)
target_include_directories(fgfx_clang_smoke PRIVATE "${FGFX_GENERATED_DIR}")
add_dependencies(fgfx_clang_smoke fgfx_vector_codegen)

add_test(NAME fgfx_clang_smoke COMMAND fgfx_clang_smoke)

add_executable(fgfx_clang_planner clang/tests/test_planner.c)
target_link_libraries(fgfx_clang_planner PRIVATE fgfx)
add_test(NAME fgfx_clang_planner COMMAND fgfx_clang_planner)

add_executable(fgfx_clang_resource clang/tests/test_resource.c)
target_link_libraries(fgfx_clang_resource PRIVATE fgfx)
add_test(NAME fgfx_clang_resource COMMAND fgfx_clang_resource)

add_executable(fgfx_clang_frame_plan clang/tests/test_frame_plan.c)
target_link_libraries(fgfx_clang_frame_plan PRIVATE fgfx)
add_test(NAME fgfx_clang_frame_plan COMMAND fgfx_clang_frame_plan)

add_executable(fgfx_clang_frame_graph clang/tests/test_frame_graph.c)
target_link_libraries(fgfx_clang_frame_graph PRIVATE fgfx)
add_test(NAME fgfx_clang_frame_graph COMMAND fgfx_clang_frame_graph)

add_executable(fgfx_clang_planned_executor clang/tests/test_planned_executor.c)
target_link_libraries(fgfx_clang_planned_executor PRIVATE fgfx)
add_test(NAME fgfx_clang_planned_executor COMMAND fgfx_clang_planned_executor)

add_executable(fgfx_clang_trace_backend clang/tests/test_trace_backend.c)
target_link_libraries(fgfx_clang_trace_backend PRIVATE fgfx)
add_test(NAME fgfx_clang_trace_backend COMMAND fgfx_clang_trace_backend)

add_executable(fgfx_clang_blitter2d_backend clang/tests/test_blitter2d_backend.c)
target_link_libraries(fgfx_clang_blitter2d_backend PRIVATE fgfx)
add_test(NAME fgfx_clang_blitter2d_backend COMMAND fgfx_clang_blitter2d_backend)

add_executable(fgfx_clang_encoder_contract clang/tests/test_encoder_contract.c)
target_link_libraries(fgfx_clang_encoder_contract PRIVATE fgfx)
add_test(NAME fgfx_clang_encoder_contract COMMAND fgfx_clang_encoder_contract)

add_executable(fgfx_clang_nemap_backend clang/tests/test_nemap_backend.c)
target_link_libraries(fgfx_clang_nemap_backend PRIVATE fgfx)
if(FGFX_WITH_NEMAP_STM32)
  target_compile_definitions(fgfx_clang_nemap_backend PRIVATE
                             FGFX_WITH_NEMAP_STM32=1)
endif()
add_test(NAME fgfx_clang_nemap_backend COMMAND fgfx_clang_nemap_backend)

add_executable(fgfx_clang_api_contract clang/tests/test_api_contract.c)
target_link_libraries(fgfx_clang_api_contract PRIVATE fgfx)
add_test(NAME fgfx_clang_api_contract COMMAND fgfx_clang_api_contract)

add_test(NAME fgfx_obj_vector_adapter
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_obj_to_vector.py"
          --root "${CMAKE_CURRENT_SOURCE_DIR}"
          --work-dir "${CMAKE_BINARY_DIR}/obj-vector-adapter-test"
)

add_test(NAME fgfx_profile_check
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_profile_check.py"
          --repo-root "${CMAKE_CURRENT_SOURCE_DIR}"
          --input tests/vectors
          --manifest tests/golden/manifest.json
          --summary-json "${CMAKE_BINARY_DIR}/profile-check/summary.json"
          --matrix-md docs/FGFX_CONFORMANCE_MATRIX.md
          --check
)

add_test(NAME fgfx_coverage_convergence_check
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_coverage_convergence_check.py"
          --repo-root "${CMAKE_CURRENT_SOURCE_DIR}"
          --input tests/vectors
          --manifest tests/golden/manifest.json
          --summary-json "${CMAKE_BINARY_DIR}/profile-check/summary.json"
          --check
)
set_tests_properties(fgfx_coverage_convergence_check PROPERTIES DEPENDS fgfx_profile_check)

add_test(NAME fgfx_vector_catalog
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_vector_catalog.py"
          --repo-root "${CMAKE_CURRENT_SOURCE_DIR}"
          --input tests/vectors
          --manifest tests/golden/manifest.json
          --output docs/FGFX_VECTOR_CATALOG.md
          --check
)

add_test(NAME fgfx_backend_matrix_check
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_backend_matrix_check.py"
          --repo-root "${CMAKE_CURRENT_SOURCE_DIR}"
          --matrix-md docs/FGFX_BACKEND_COMPATIBILITY_MATRIX.md
          --check
)

add_test(NAME fgfx_hardware_target_gate_check
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_hardware_target_gate_check.py"
          --repo-root "${CMAKE_CURRENT_SOURCE_DIR}"
          --target-md docs/FGFX_HARDWARE_TARGET_SELECTION.md
          --matrix-md docs/FGFX_BACKEND_COMPATIBILITY_MATRIX.md
          --check
)
set_tests_properties(fgfx_hardware_target_gate_check PROPERTIES DEPENDS fgfx_backend_matrix_check)

add_test(NAME fgfx_planner_source_layout_check
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_planner_source_layout_check.py"
          --repo-root "${CMAKE_CURRENT_SOURCE_DIR}"
          --architecture-md docs/FGFX_ARCHITECTURE.md
          --check
)

add_test(NAME fgfx_planner_source_layout_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_planner_source_layout_check.py"
)

add_test(NAME fgfx_vector_codegen_audit
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_vector_codegen_audit.py"
          --root "${CMAKE_CURRENT_SOURCE_DIR}"
          --input tests/vectors
          --work-dir "${CMAKE_BINARY_DIR}/vector-codegen-audit"
)

add_test(NAME fgfx_golden_diagnostics_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_golden_diagnostics.py"
)

add_test(NAME fgfx_backend_scorecard_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_backend_scorecard.py"
)

add_test(NAME fgfx_backend_candidate_selection_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_backend_candidate_selection.py"
)

add_test(NAME fgfx_capability_rules_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_capability_rules.py"
)

add_test(NAME fgfx_capability_rule_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_capability_rule_drift.py"
)

add_test(NAME fgfx_cost_policy_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_cost_policy_drift.py"
)

add_test(NAME fgfx_dry_run_encode_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_dry_run_encode_drift.py"
)

add_test(NAME fgfx_abstract_command_list_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_abstract_command_list_drift.py"
)

add_test(NAME fgfx_fallback_placement_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_fallback_placement_drift.py"
)

add_test(NAME fgfx_fallback_workspace_budget_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_fallback_workspace_budget_drift.py"
)

add_test(NAME fgfx_command_list_split_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_command_list_split_drift.py"
)

add_test(NAME fgfx_encode_adapter_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_encode_adapter_drift.py"
)

add_test(NAME fgfx_selected_execution_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_selected_execution_drift.py"
)

add_test(NAME fgfx_island_resource_contract_drift_tools
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_island_resource_contract_drift.py"
)

add_executable(fgfx_vector_dump clang/tools/vector_dump.c)
target_link_libraries(fgfx_vector_dump PRIVATE fgfx)
target_include_directories(fgfx_vector_dump PRIVATE "${FGFX_GENERATED_DIR}")
add_dependencies(fgfx_vector_dump fgfx_vector_scene_codegen)

add_test(NAME fgfx_golden_check_c
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/fgfx_golden.py"
          check-c
          --dump "$<TARGET_FILE:fgfx_vector_dump>"
)

if(FGFX_WITH_SDL_VIEWER)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
  endif()

  add_executable(fgfx_sdl_viewer clang/tools/sdl_viewer.c)
  target_link_libraries(fgfx_sdl_viewer PRIVATE fgfx)
  target_include_directories(fgfx_sdl_viewer PRIVATE "${FGFX_GENERATED_DIR}")
  add_dependencies(fgfx_sdl_viewer fgfx_vector_scene_codegen)

  if(SDL2_FOUND)
    target_link_libraries(fgfx_sdl_viewer PRIVATE PkgConfig::SDL2)
  else()
    execute_process(
      COMMAND sdl2-config --cflags
      OUTPUT_VARIABLE SDL2_CONFIG_CFLAGS
      OUTPUT_STRIP_TRAILING_WHITESPACE
      RESULT_VARIABLE SDL2_CONFIG_CFLAGS_RESULT
    )
    execute_process(
      COMMAND sdl2-config --libs
      OUTPUT_VARIABLE SDL2_CONFIG_LIBS
      OUTPUT_STRIP_TRAILING_WHITESPACE
      RESULT_VARIABLE SDL2_CONFIG_LIBS_RESULT
    )

    if(NOT SDL2_CONFIG_CFLAGS_RESULT EQUAL 0 OR
       NOT SDL2_CONFIG_LIBS_RESULT EQUAL 0)
      message(FATAL_ERROR "SDL2 not found. Install SDL2 or disable FGFX_WITH_SDL_VIEWER.")
    endif()

    separate_arguments(SDL2_CONFIG_CFLAGS)
    separate_arguments(SDL2_CONFIG_LIBS)
    target_compile_options(fgfx_sdl_viewer PRIVATE ${SDL2_CONFIG_CFLAGS})
    target_link_libraries(fgfx_sdl_viewer PRIVATE ${SDL2_CONFIG_LIBS})
  endif()
endif()
