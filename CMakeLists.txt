cmake_minimum_required(VERSION 3.29)
set(VCPKG_APPLOCAL_DEPS OFF)
if(CMAKE_HOST_WIN32 AND NOT DEFINED VCPKG_TARGET_TRIPLET)
  if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(VCPKG_TARGET_TRIPLET x64-windows-static)
  else()
    set(VCPKG_TARGET_TRIPLET x64-windows-static-md-asan)
  endif()
endif()
project(pickygit VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
include(cmake/warnings.cmake)
include(cmake/sanitizers.cmake)
include(cmake/llvm.cmake)
if(MSVC)
  add_link_options(binmode.obj)
  if(CMAKE_CXX_CLANG_TIDY)
    list(APPEND CMAKE_CXX_CLANG_TIDY --extra-arg=/EHsc)
  endif()
endif()
find_package(CLI11 CONFIG REQUIRED)
list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
find_package(ApprovalTests MODULE REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(doctest CONFIG REQUIRED)
find_package(reproc++ CONFIG REQUIRED)
find_package(unofficial-tree-sitter CONFIG REQUIRED)
find_package(unofficial-tree-sitter-cpp CONFIG REQUIRED)
find_package(unofficial-tree-sitter-go CONFIG REQUIRED)
find_package(unofficial-tree-sitter-python CONFIG REQUIRED)
find_package(unofficial-tree-sitter-rust CONFIG REQUIRED)
find_package(unofficial-tree-sitter-typescript CONFIG REQUIRED)

function(pickygit_layer name)
  cmake_parse_arguments(arg "" "" "PUBLIC;PRIVATE" ${ARGN})
  file(GLOB_RECURSE sources CONFIGURE_DEPENDS src/${name}/*.cpp)
  list(FILTER sources EXCLUDE REGEX "_(windows|posix)\\.cpp$")
  add_library(pickygit_${name} STATIC ${sources})
  target_include_directories(pickygit_${name} PUBLIC src/${name}/include)
  target_link_libraries(pickygit_${name} PUBLIC ${arg_PUBLIC} PRIVATE ${arg_PRIVATE})
endfunction()

file(GLOB_RECURSE core_sources CONFIGURE_DEPENDS src/core/*.cpp)
configure_file(src/core/version.cpp.in version.cpp @ONLY)
add_library(pickygit_core STATIC ${core_sources} ${CMAKE_CURRENT_BINARY_DIR}/version.cpp)
target_include_directories(pickygit_core PUBLIC src/core/include)
target_link_libraries(pickygit_core PRIVATE nlohmann_json::nlohmann_json)
pickygit_layer(lang PUBLIC pickygit_core PRIVATE unofficial::tree-sitter::tree-sitter
  unofficial::tree-sitter-typescript::tree-sitter-typescript
  unofficial::tree-sitter-typescript::tree-sitter-tsx
  unofficial::tree-sitter-cpp::tree-sitter-cpp
  unofficial::tree-sitter-rust::tree-sitter-rust
  unofficial::tree-sitter-python::tree-sitter-python
  unofficial::tree-sitter-go::tree-sitter-go)
pickygit_layer(git PUBLIC pickygit_core PRIVATE reproc++)
if(WIN32)
  target_sources(pickygit_git PRIVATE src/git/env_windows.cpp)
else()
  target_sources(pickygit_git PRIVATE src/git/env_posix.cpp)
endif()
pickygit_layer(app PUBLIC pickygit_core PRIVATE pickygit_lang pickygit_git)
pickygit_layer(cli PRIVATE pickygit_app CLI11::CLI11 nlohmann_json::nlohmann_json)

if(WIN32)
  set(streams src/streams_windows.cpp)
else()
  set(streams src/streams_posix.cpp)
endif()
add_executable(pickygit src/main.cpp ${streams})
target_link_libraries(pickygit PRIVATE pickygit_cli pickygit_core)

enable_testing()
file(GLOB_RECURSE unit_sources CONFIGURE_DEPENDS tests/unit/*.cpp)
add_executable(pickygit_unit ${unit_sources} ${streams})
set_source_files_properties(tests/unit/main.cpp PROPERTIES
  COMPILE_DEFINITIONS DOCTEST_CONFIG_IMPLEMENT)
target_include_directories(pickygit_unit PRIVATE tests/unit)
target_compile_definitions(pickygit_unit PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
target_link_libraries(pickygit_unit PRIVATE pickygit_core pickygit_lang pickygit_git pickygit_app
  reproc++ doctest::doctest)
if(DEFINED ENV{PICKYGIT_UNIT_EXCLUDE})
  message(STATUS "pickygit_unit leaves out: $ENV{PICKYGIT_UNIT_EXCLUDE}")
  set(unit_exclude "--test-case-exclude=$ENV{PICKYGIT_UNIT_EXCLUDE}")
  add_test(NAME unit_exclude_matches_one
    COMMAND pickygit_unit --count "--test-case=$ENV{PICKYGIT_UNIT_EXCLUDE}")
  set_tests_properties(unit_exclude_matches_one PROPERTIES
    PASS_REGULAR_EXPRESSION "current filters: 1(\r|\n|$)")
endif()
add_test(NAME unit COMMAND pickygit_unit ${unit_exclude} WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})

foreach(probe IN ITEMS assert bug)
  add_executable(pickygit_${probe}_probe tests/probe/${probe}_probe.cpp ${streams})
  target_link_libraries(pickygit_${probe}_probe PRIVATE pickygit_core)
endforeach()
if(WIN32)
  add_executable(pickygit_missing_handle tests/probe/missing_handle_windows.cpp)
  target_link_libraries(pickygit_missing_handle PRIVATE pickygit_core)
  set(missing_handle $<TARGET_FILE:pickygit_missing_handle>)
endif()
file(GLOB bin_sources CONFIGURE_DEPENDS tests/bin/*.cpp)
add_executable(pickygit_bin ${bin_sources} tests/unit/fixture.cpp)
set_source_files_properties(tests/bin/main.cpp PROPERTIES
  COMPILE_DEFINITIONS APPROVALS_DOCTEST_EXISTING_MAIN)
target_include_directories(pickygit_bin PRIVATE tests/unit)
target_compile_definitions(pickygit_bin PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
target_link_libraries(pickygit_bin PRIVATE pickygit_core pickygit_git reproc++ doctest::doctest
  nlohmann_json::nlohmann_json ApprovalTests::ApprovalTests)
add_test(NAME bin COMMAND pickygit_bin $<TARGET_FILE:pickygit> $<TARGET_FILE:pickygit_assert_probe>
  $<TARGET_FILE:pickygit_bug_probe> $<TARGET_FILE:pickygit_unit> ${missing_handle}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})

foreach(fuzz_target IN ITEMS diff_parser plan_json)
  add_executable(pickygit_fuzz_${fuzz_target} fuzz/${fuzz_target}.cpp)
  target_link_libraries(pickygit_fuzz_${fuzz_target} PRIVATE pickygit_core)
  if(PICKYGIT_FUZZ)
    target_link_options(pickygit_fuzz_${fuzz_target} PRIVATE -fsanitize=fuzzer)
  else()
    target_sources(pickygit_fuzz_${fuzz_target} PRIVATE fuzz/replay.cpp)
  endif()
endforeach()

add_custom_target(lint ALL
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DCLANG_FORMAT=${CLANG_FORMAT}
    -P ${PROJECT_SOURCE_DIR}/tools/lint.cmake
  VERBATIM)
file(GLOB lint_cases RELATIVE ${PROJECT_SOURCE_DIR}/tests/fixtures/lint CONFIGURE_DEPENDS
  tests/fixtures/lint/*)
set(lint_copies "${PROJECT_BINARY_DIR}/lint[é")
if(CMAKE_HOST_WIN32)
  list(REMOVE_ITEM lint_cases semicolon_root_bad wildcard_root)
else()
  file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/lint:1:x: error[*?")
  file(CREATE_LINK "${PROJECT_BINARY_DIR}/lint:1:x: error[*?" "${PROJECT_BINARY_DIR}/lint-link" SYMBOLIC)
  set(lint_copies "${PROJECT_BINARY_DIR}/lint-link")
endif()
foreach(lint_case IN LISTS lint_cases)
  add_test(NAME lint.${lint_case} COMMAND ${CMAKE_COMMAND}
    -DCASE=${PROJECT_SOURCE_DIR}/tests/fixtures/lint/${lint_case} -DCOPY=${lint_copies}/${lint_case}
    -DCLANG_FORMAT=${CLANG_FORMAT} -DLINT=${PROJECT_SOURCE_DIR}/tools/lint.cmake
    -P ${PROJECT_SOURCE_DIR}/tests/lint/expect.cmake)
endforeach()
foreach(driver IN ITEMS code/literals code/directives tree/paths tree/semicolons tree/roots)
  cmake_path(GET driver FILENAME name)
  add_test(NAME lint.property.${name} COMMAND ${CMAKE_COMMAND} -DLINT=${PROJECT_SOURCE_DIR}/tools/lint.cmake
    -DCLANG_FORMAT=${CLANG_FORMAT} -DSCRATCH=${PROJECT_BINARY_DIR}/property/${name}
    -P ${PROJECT_SOURCE_DIR}/tests/lint/${driver}.cmake)
endforeach()
add_test(NAME llvm.property COMMAND ${CMAKE_COMMAND} -DLLVM=${PROJECT_SOURCE_DIR}/cmake/llvm.cmake
  -DCLANG_FORMAT=${CLANG_FORMAT} -DSCRATCH=${PROJECT_BINARY_DIR}/property/llvm
  -P ${PROJECT_SOURCE_DIR}/tests/build/llvm.cmake)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
foreach(gate_test IN ITEMS pointers trees sections bite/bite mutation/listing mutation/verdicts)
  cmake_path(GET gate_test FILENAME name)
  add_test(NAME gate.${name} COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/gate/${gate_test}.py
    ${PROJECT_SOURCE_DIR}/tools/gate ${PROJECT_BINARY_DIR}/gate/${name})
endforeach()
foreach(gate_mode IN ITEMS stub build)
  add_test(NAME gate.mutants.${gate_mode} COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tests/gate/mutation/mutants.py
    ${PROJECT_SOURCE_DIR}/tools/gate ${PROJECT_BINARY_DIR}/gate/mutants-${gate_mode} ${gate_mode})
endforeach()
