# cmake/FixppGtestParts.cmake — one gtest binary as several ctest entries.
#
#   fixpp_add_gtest_parts(<target> <out_var> PART "<suffix>=<pattern>[:<pattern>...]" ...)
#
# Registers, over the same binary:
#   <target>_<suffix>       one entry per PART, running that part's gtest patterns;
#   <target>                every case no PART names. Its filter is generated from the PARTs, so a
#                           case added to the binary lands here with no edit;
#   <target>_parts_check    reads the binary's own --gtest_list_tests (cmake/check_gtest_parts.cmake)
#                           and fails when a part selects no case, when two parts select one case,
#                           or when the parts together are not the binary's whole list.
#
# Every part requires the check as a fixture, so an entry whose filter selects nothing does not
# run and ctest reports it as failed. gtest itself exits 0 on an empty selection, and
# --gtest_fail_if_no_test_linked does not cover a filter that matches no linked case. A fixture,
# not a pass expression: PASS_REGULAR_EXPRESSION makes ctest ignore the exit code.
#
# <out_var> receives every name above, for the caller's LABELS, ENVIRONMENT and TIMEOUT. Each name
# starts with <target>, so `ctest -R <target>` selects them all.
#
# To see the check fail: give a PART a pattern that matches nothing, or two PARTs one pattern.
include_guard(GLOBAL)

function(fixpp_add_gtest_parts target out_var)
  cmake_parse_arguments(_GP "" "" "PART" ${ARGN})
  if(NOT _GP_PART OR _GP_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "fixpp_add_gtest_parts(${target}): expects PART \"<suffix>=<patterns>\"")
  endif()
  set(_entries ${target})
  set(_filters "")
  set(_named "")
  foreach(_part IN LISTS _GP_PART)
    if(NOT _part MATCHES "^([a-z0-9_]+)=([^=|-]+)$")
      message(FATAL_ERROR "fixpp_add_gtest_parts(${target}): malformed PART '${_part}'")
    endif()
    set(_name ${target}_${CMAKE_MATCH_1})
    set(_patterns "${CMAKE_MATCH_2}")
    add_test(NAME ${_name} COMMAND ${target} "--gtest_filter=${_patterns}")
    list(APPEND _entries ${_name})
    string(APPEND _filters "${_patterns}|")
    string(APPEND _named ":${_patterns}")
  endforeach()
  string(SUBSTRING "${_named}" 1 -1 _named)
  add_test(NAME ${target} COMMAND ${target} "--gtest_filter=*-${_named}")
  add_test(NAME ${target}_parts_check
    COMMAND ${CMAKE_COMMAND}
      "-DBINARY=$<TARGET_FILE:${target}>"
      "-DFILTERS=${_filters}*-${_named}"
      -P "${CMAKE_SOURCE_DIR}/cmake/check_gtest_parts.cmake")
  set_tests_properties(${_entries} PROPERTIES FIXTURES_REQUIRED ${target}_parts)
  set_tests_properties(${target}_parts_check PROPERTIES FIXTURES_SETUP ${target}_parts)
  list(APPEND _entries ${target}_parts_check)
  set(${out_var} ${_entries} PARENT_SCOPE)
endfunction()
