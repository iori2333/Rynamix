add_subdirectory(rdnx-platform)
add_subdirectory(rdnx-app)
add_subdirectory(rdnx)

if(BUILD_TESTING)
  add_subdirectory(rdnx-tests)
endif()
