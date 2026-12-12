cmake_minimum_required(VERSION 3.29)
set(VCPKG_APPLOCAL_DEPS OFF)
if(CMAKE_HOST_WIN32 AND NOT DEFINED VCPKG_TARGET_TRIPLET)
  if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(VCPKG_TARGET_TRIPLET x64-windows-static)
  else()
    set(VCPKG_TARGET_TRIPLET x64-windows-static-md-asan)
  endif()
endif()
project(pickygit VERSION 0.0.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
include(cmake/warnings.cmake)
include(cmake/sanitizers.cmake)
include(cmake/llvm.cmake)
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

add_executable(pickygit src/main.cpp)
target_link_libraries(pickygit PRIVATE pickygit_core)

enable_testing()
file(GLOB_RECURSE unit_sources CONFIGURE_DEPENDS tests/unit/*.cpp)
add_executable(pickygit_unit ${unit_sources})
set_source_files_properties(tests/unit/main.cpp PROPERTIES
  COMPILE_DEFINITIONS DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN)
target_include_directories(pickygit_unit PRIVATE tests/unit)
target_compile_definitions(pickygit_unit PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
target_link_libraries(pickygit_unit PRIVATE pickygit_core pickygit_lang pickygit_git pickygit_app
  reproc++ doctest::doctest)
add_test(NAME unit COMMAND pickygit_unit WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME git.empty_argument COMMAND pickygit_unit --no-skip
  "--test-case=an empty argument to git is a bug" WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(git.empty_argument PROPERTIES PASS_REGULAR_EXPRESSION
  "\"error\":\"bug\",\"expr\":\"std::ranges::none_of\\(args, ")

add_executable(pickygit_assert_probe tests/bin/assert_probe.cpp)
target_link_libraries(pickygit_assert_probe PRIVATE pickygit_core)
add_test(NAME bin COMMAND ${CMAKE_COMMAND}
  -DPICKYGIT=$<TARGET_FILE:pickygit> -DPROBE=$<TARGET_FILE:pickygit_assert_probe>
  -P ${PROJECT_SOURCE_DIR}/tests/bin/pickygit.cmake)

add_custom_target(lint ALL
  COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DCLANG_FORMAT=${CLANG_FORMAT}
    -P ${PROJECT_SOURCE_DIR}/tools/lint.cmake
  VERBATIM)
file(GLOB lint_cases RELATIVE ${PROJECT_SOURCE_DIR}/tests/fixtures/lint CONFIGURE_DEPENDS
  tests/fixtures/lint/*)
set(lint_copies "${PROJECT_BINARY_DIR}/lint[é")
if(CMAKE_HOST_WIN32)
  list(REMOVE_ITEM lint_cases semicolon_root_bad)
else()
  file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/lint:1:x: error[")
  file(CREATE_LINK "${PROJECT_BINARY_DIR}/lint:1:x: error[" "${PROJECT_BINARY_DIR}/lint-link" SYMBOLIC)
  set(lint_copies "${PROJECT_BINARY_DIR}/lint-link")
endif()
foreach(lint_case IN LISTS lint_cases)
  add_test(NAME lint.${lint_case} COMMAND ${CMAKE_COMMAND}
    -DCASE=${PROJECT_SOURCE_DIR}/tests/fixtures/lint/${lint_case} -DCOPY=${lint_copies}/${lint_case}
    -DCLANG_FORMAT=${CLANG_FORMAT} -DLINT=${PROJECT_SOURCE_DIR}/tools/lint.cmake
    -P ${PROJECT_SOURCE_DIR}/tests/lint/expect.cmake)
endforeach()
