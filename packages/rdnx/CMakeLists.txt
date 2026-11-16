add_executable(rdnx
  src/main.cpp
  src/platform.cpp
)
target_include_directories(rdnx PRIVATE include)
target_link_libraries(rdnx PRIVATE rdnx-app)
rdnx_target_defaults(rdnx)
