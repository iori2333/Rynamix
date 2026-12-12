add_library(rdnx-tests STATIC src/main.cpp)
target_include_directories(rdnx-tests PUBLIC include)
rdnx_target_defaults(rdnx-tests)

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
