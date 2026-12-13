rdnx_library(rdnx-tests)

# Each public header must compile in isolation using only consumer include paths.
function(rdnx_check_headers target)
  set(include_dir "${CMAKE_CURRENT_SOURCE_DIR}/../include")
  file(GLOB_RECURSE headers CONFIGURE_DEPENDS RELATIVE "${include_dir}" "${include_dir}/*.h")
  foreach(header IN LISTS headers)
    string(MAKE_C_IDENTIFIER "${header}" name)
    set(probe "${CMAKE_CURRENT_BINARY_DIR}/${name}.cpp")
    file(GENERATE OUTPUT "${probe}" CONTENT "#include <${header}>\n")
    target_sources(${target} PRIVATE "${probe}")
  endforeach()
endfunction()

# One executable per CTest case. The source directory supplies the layer label.
function(rdnx_test target source library name domain gate)
  string(REGEX MATCH "^[^/]+" layer "${source}")
  add_executable(${target} "${source}")
  target_link_libraries(${target} PRIVATE rdnx-tests ${library} ${ARGN})
  rdnx_target_defaults(${target})

  set(timeout 15)
  if(layer STREQUAL "integration")
    set(timeout 60)
  endif()

  add_test(NAME ${name} COMMAND ${target})
  set_tests_properties(${name} PROPERTIES
    LABELS "${layer};${domain};${gate};${library}"
    TIMEOUT ${timeout})
  if(NOT layer STREQUAL "unit")
    set_tests_properties(${name} PROPERTIES
      ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  endif()
endfunction()
