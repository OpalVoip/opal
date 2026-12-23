# Generate include/opal_config.h from include/opal_config.h.in.
#
# The template uses Autoconf "#undef NAME" lines. The Windows configure tool
# rewrites those to "#define NAME value", so this generator does the same and
# leaves unknown #undef lines untouched.

function(opal_define name value)
  set_property(GLOBAL APPEND PROPERTY OPAL_CONFIG_DEFINE_NAMES "${name}")
  set_property(GLOBAL PROPERTY "OPAL_CONFIG_DEFINE_VALUE_${name}" "${value}")
endfunction()

# Replace @NAME@ in the template with value
function(opal_substitute name value)
  set_property(GLOBAL APPEND PROPERTY OPAL_CONFIG_SUBSTITUTE_NAMES "${name}")
  set_property(GLOBAL PROPERTY "OPAL_CONFIG_SUBSTITUTE_VALUE_${name}" "${value}")
endfunction()

function(opal_write_config_header input output)
  file(READ "${input}" content)

  get_property(names GLOBAL PROPERTY OPAL_CONFIG_SUBSTITUTE_NAMES)
  foreach(name IN LISTS names)
    get_property(value GLOBAL PROPERTY "OPAL_CONFIG_SUBSTITUTE_VALUE_${name}")
    string(REPLACE "@${name}@" "${value}" content "${content}")
  endforeach()
  get_property(names GLOBAL PROPERTY OPAL_CONFIG_DEFINE_NAMES)
  if(names)
    list(REMOVE_DUPLICATES names)
  endif()

  foreach(name IN LISTS names)
    get_property(value GLOBAL PROPERTY "OPAL_CONFIG_DEFINE_VALUE_${name}")
    string(REGEX REPLACE
      "(^|\r?\n)([ \t]*)#undef[ \t]+${name}[ \t]*(\r?\n)"
      "\\1\\2#define ${name} ${value}\\3"
      content "${content}")
  endforeach()

  set(trailer "\n/* Enabled by CMake when nested template conditions skip a #undef. */\n")
  foreach(name IN LISTS names)
    get_property(value GLOBAL PROPERTY "OPAL_CONFIG_DEFINE_VALUE_${name}")
    string(APPEND trailer "#ifndef ${name}\n#define ${name} ${value}\n#endif\n")
  endforeach()

  string(REGEX REPLACE
    "(\r?\n#endif[ \t]*//[ \t]*_OPAL_CONFIG_H[ \t]*\r?\n)"
    "${trailer}\\1"
    content "${content}")

  file(WRITE "${output}" "${content}")
endfunction()

# Print the values of the named macros in the generated opal_config.h, in
# columns. Many are derived inside the header from PTLib's settings, so the
# header is run through the compiler's preprocessor rather than reading the
# opal_define() values. A value other than 1 is shown, e.g. NAME=2.
function(opal_print_config_summary)
  set(source "${CMAKE_CURRENT_BINARY_DIR}/opal_config_summary.cxx")
  set(text "#include <opal_config.h>\n")
  foreach(name IN LISTS ARGN)
    # The name is quoted so the preprocessor does not expand it
    string(APPEND text "OPAL_SUMMARY \"${name}\" = ${name}\n")
  endforeach()
  file(WRITE "${source}" "${text}")

  set(args "")
  get_target_property(ptlib_includes PTLib::ptlib INTERFACE_INCLUDE_DIRECTORIES)
  get_target_property(ptlib_defines PTLib::ptlib INTERFACE_COMPILE_DEFINITIONS)
  foreach(dir IN ITEMS "${CMAKE_CURRENT_BINARY_DIR}/include" "${OPAL_SOURCE_DIR}/include" ${ptlib_includes})
    if(dir AND NOT dir MATCHES "\\$<")
      list(APPEND args "-I${dir}")
    endif()
  endforeach()
  foreach(def IN LISTS ptlib_defines)
    if(def AND NOT def MATCHES "\\$<")
      list(APPEND args "-D${def}")
    endif()
  endforeach()
  if(MSVC)
    set(command "${CMAKE_CXX_COMPILER}" /nologo /EP ${args} "${source}")
  else()
    set(command "${CMAKE_CXX_COMPILER}" -E -P -x c++ ${args} "${source}")
  endif()
  execute_process(COMMAND ${command}
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    RESULT_VARIABLE result)
  if(NOT result EQUAL 0)
    message(STATUS "OPAL configuration summary unavailable: ${errors}")
    return()
  endif()

  set(enabled "")
  set(disabled "")
  foreach(name IN LISTS ARGN)
    if(output MATCHES "OPAL_SUMMARY \"${name}\" = ([^\r\n]*)")
      string(STRIP "${CMAKE_MATCH_1}" value)
    else()
      set(value "${name}")
    endif()
    # An undefined macro is left as its own name
    if(value STREQUAL name OR value STREQUAL "0" OR value STREQUAL "")
      list(APPEND disabled "${name}")
    elseif(value STREQUAL "1")
      list(APPEND enabled "${name}")
    else()
      list(APPEND enabled "${name}=${value}")
    endif()
  endforeach()

  set(width 24)
  set(columns 4)
  message(STATUS "")
  message(STATUS "OPAL ${OPAL_VERSION} configuration summary")
  foreach(group IN ITEMS enabled disabled)
    list(LENGTH ${group} count)
    string(SUBSTRING "${group}" 0 1 first)
    string(TOUPPER "${first}" first)
    string(SUBSTRING "${group}" 1 -1 rest)
    message(STATUS "  ${first}${rest} (${count}):")
    set(line "")
    set(n 0)
    foreach(entry IN LISTS ${group})
      string(LENGTH "${entry}" len)
      math(EXPR pad "${width} - ${len}")
      if(pad LESS 1)
        set(pad 1)
      endif()
      string(REPEAT " " ${pad} spaces)
      string(APPEND line "${entry}${spaces}")
      math(EXPR n "${n} + 1")
      if(n EQUAL columns)
        string(STRIP "${line}" line)
        message(STATUS "    ${line}")
        set(line "")
        set(n 0)
      endif()
    endforeach()
    if(line)
      string(STRIP "${line}" line)
      message(STATUS "    ${line}")
    endif()
  endforeach()
  message(STATUS "")
endfunction()
