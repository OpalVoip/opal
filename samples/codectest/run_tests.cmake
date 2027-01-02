# Run the codectest self test on every available codec. Each codec runs in
# its own process, so a crash or hang is reported and the rest still run.
#
#   ctest --test-dir build -R codectest -V
#
# or directly:
#   cmake -DCODECTEST=build/samples/codectest -DPLUGIN_DIR=build/plugins \
#         -P samples/codectest/run_tests.cmake
#
# Optional: -DCODECS="Opus-16;VP8-WebM"  test only these codecs
#           -DTIMEOUT=60                 seconds allowed for each codec
#           -DCONFIG=Release             build configuration, for multi-config generators
#           -DDLL_DIRS="dir1|dir2"       directories to add to PATH on Windows

cmake_minimum_required(VERSION 3.16)

if(NOT CODECTEST)
  message(FATAL_ERROR "Set -DCODECTEST=<path to codectest>")
endif()
get_filename_component(CODECTEST "${CODECTEST}" ABSOLUTE)
if(NOT TIMEOUT)
  set(TIMEOUT 60)
endif()
if(PLUGIN_DIR)
  get_filename_component(_plugins "${PLUGIN_DIR}" ABSOLUTE)
  # Multi-config generators add a directory per configuration. Load only one.
  set(_dirs "")
  if(CONFIG)
    file(GLOB _dirs LIST_DIRECTORIES true "${_plugins}/*/${CONFIG}")
  endif()
  if(NOT _dirs)
    set(_dirs "${_plugins}")
  endif()
  set(_path "")
  foreach(_dir IN LISTS _dirs)
    file(TO_NATIVE_PATH "${_dir}" _dir)
    if(_path)
      if(CMAKE_HOST_WIN32)
        string(APPEND _path ";")
      else()
        string(APPEND _path ":")
      endif()
    endif()
    string(APPEND _path "${_dir}")
  endforeach()
  set(ENV{PTLIBPLUGINDIR} "${_path}")
endif()
if(CMAKE_HOST_WIN32 AND DLL_DIRS)
  string(REPLACE "|" ";" _dll_dirs "${DLL_DIRS}")
  foreach(_dir IN LISTS _dll_dirs)
    file(TO_NATIVE_PATH "${_dir}" _dir)
    set(ENV{PATH} "${_dir};$ENV{PATH}")
  endforeach()
endif()

function(report text)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "${text}")
endfunction()

function(run_codectest)
  execute_process(COMMAND "${CODECTEST}" --selftest ${ARGN}
    RESULT_VARIABLE _result
    OUTPUT_VARIABLE _output
    ERROR_VARIABLE _output
    TIMEOUT ${TIMEOUT})
  string(REGEX REPLACE "[\r\n]+$" "" _output "${_output}")
  set(result "${_result}" PARENT_SCOPE)
  set(output "${_output}" PARENT_SCOPE)
endfunction()

set(codecs ${CODECS})
set(skipped 0)
if(NOT codecs)
  run_codectest(--list)
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "Could not list codecs (${result})\n${output}")
  endif()
  string(REGEX MATCHALL "codec: [^\r\n]+" _found "${output}")
  foreach(_line IN LISTS _found)
    string(REPLACE "codec: " "" _codec "${_line}")
    list(APPEND codecs "${_codec}")
  endforeach()
  string(REGEX MATCHALL "skip: [^\r\n]+" _found "${output}")
  foreach(_line IN LISTS _found)
    string(REPLACE "skip: " "" _codec "${_line}")
    report("SKIP  ${_codec}: needs both an encoder and a decoder")
    math(EXPR skipped "${skipped} + 1")
  endforeach()
endif()
if(NOT codecs)
  message(FATAL_ERROR "No codecs found to test")
endif()

set(passed 0)
set(failed "")
foreach(codec IN LISTS codecs)
  run_codectest("${codec}")
  if(result STREQUAL "0" AND output MATCHES "(^|\n)PASS  [^\r\n]*")
    # Leave out chatter from codec libraries, such as x265's banner.
    string(STRIP "${CMAKE_MATCH_0}" _line)
    report("${_line}")
    math(EXPR passed "${passed} + 1")
  else()
    list(APPEND failed "${codec}")
    if(output MATCHES "(^|\n)FAIL  ")
      report("${output}")
    else()
      report("FAIL  ${codec}: codectest exited abnormally (${result})")
      if(output)
        report("${output}")
      endif()
    endif()
  endif()
endforeach()

list(LENGTH failed failed_count)
report("${passed} passed, ${failed_count} failed, ${skipped} skipped")
if(failed)
  string(REPLACE ";" ", " failed "${failed}")
  message(FATAL_ERROR "Failed codecs: ${failed}")
endif()
