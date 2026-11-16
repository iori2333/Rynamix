add_subdirectory(rdnx-data)
add_subdirectory(rdnx-audio)
add_subdirectory(rdnx-render)
add_subdirectory(rdnx-app)
add_subdirectory(rdnx)

if(BUILD_TESTING)
  add_subdirectory(rdnx-tests)
endif()
