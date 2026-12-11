cmake_minimum_required(VERSION 3.29)
include(${CMAKE_CURRENT_LIST_DIR}/../expect.cmake)

set(usage "usage: pickygit --version\n")
expect("pickygit 0.0.1\n" "" 0 ${PICKYGIT} --version)
expect("" "${usage}" 2 ${PICKYGIT})
expect("" "${usage}" 2 ${PICKYGIT} --help)
expect("" "${usage}" 2 ${PICKYGIT} version)
expect("" "${usage}" 2 ${PICKYGIT} --version extra)
expect("" "${usage}" 2 ${PICKYGIT} extra --version)

function(expect_bytes stdout stderr exit)
  execute_process(COMMAND ${ARGN} OUTPUT_FILE out.bin ERROR_FILE err.bin RESULT_VARIABLE code)
  file(READ out.bin out HEX)
  file(READ err.bin err HEX)
  string(HEX "${stdout}" want_out)
  string(HEX "${stderr}" want_err)
  if(NOT out STREQUAL want_out OR NOT err STREQUAL want_err OR NOT code STREQUAL exit)
    message(SEND_ERROR "${ARGN} byte for byte\n"
      " stdout ${out}\n   want ${want_out}\n"
      " stderr ${err}\n   want ${want_err}\n"
      " exit ${code}, want ${exit}")
  endif()
endfunction()
expect_bytes("pickygit 0.0.1\n" "" 0 ${PICKYGIT} --version)
expect_bytes("" "${usage}" 2 ${PICKYGIT})
if(MISSING_HANDLE)
  expect_bytes("pickygit 0.0.1\n" "" 0 ${MISSING_HANDLE} in ${PICKYGIT} --version)
  expect_bytes("" "pickygit: cannot write to stdout\n" 1 ${MISSING_HANDLE} out ${PICKYGIT} --version)
  expect_bytes("pickygit 0.0.1\n" "" 0 ${MISSING_HANDLE} err ${PICKYGIT} --version)
endif()

expect("continued\n" "" 0 ${PROBE})

function(expect_bug stdout)
  capture(${PROBE} ${ARGN})
  set(want "args.size() < 2 || std::string_view(\"\\\"\\\\\").empty()")
  set(shape "^{\"error\":\"bug\",\"expr\":\"[^\n]*\",\"file\":\"[^\n]*\",\"line\":13}\n$")
  string(JSON keys ERROR_VARIABLE problem LENGTH "${err}")
  string(JSON expr ERROR_VARIABLE problem GET "${err}" expr)
  string(JSON file ERROR_VARIABLE problem GET "${err}" file)
  if(NOT out STREQUAL stdout OR NOT err MATCHES "${shape}" OR NOT keys STREQUAL "4"
      OR NOT expr STREQUAL want OR NOT file MATCHES "assert_probe\\.cpp$" OR NOT code STREQUAL "4")
    message(SEND_ERROR "${PROBE} ${ARGN}\n"
      " stdout [${out}]\n   want [${stdout}]\n"
      " stderr [${err}]\n   want ${shape}\n"
      "   with expr ${want} and a file ending in assert_probe.cpp (${problem})\n"
      " exit ${code}, want 4")
  endif()
endfunction()
expect_bug("" one)
expect_bug("kept\n" one two)

function(expect_full stream other exit)
  if(stream STREQUAL "stdout")
    execute_process(COMMAND ${ARGN} OUTPUT_FILE /dev/full ERROR_VARIABLE got RESULT_VARIABLE code)
  else()
    execute_process(COMMAND ${ARGN} ERROR_FILE /dev/full OUTPUT_VARIABLE got RESULT_VARIABLE code)
  endif()
  if(NOT got STREQUAL other OR NOT code STREQUAL exit)
    message(SEND_ERROR "${ARGN} with ${stream} on /dev/full\n"
      " other stream [${got}]\n   want [${other}]\n"
      " exit ${code}, want ${exit}")
  endif()
endfunction()
if(EXISTS /dev/full)
  expect_full(stdout "pickygit: cannot write to stdout\n" 1 ${PICKYGIT} --version)
  expect_full(stderr "kept\n" 4 ${PROBE} one two)
endif()
