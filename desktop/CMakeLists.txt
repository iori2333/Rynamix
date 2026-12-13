add_executable(rdnx main.cpp)
target_link_libraries(rdnx PRIVATE rdnx-app)
rdnx_target_defaults(rdnx)
