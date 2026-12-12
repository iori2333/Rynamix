add_library(rdnx-render STATIC src/graphics/geometry.cpp)
target_include_directories(rdnx-render PUBLIC include)
rdnx_target_defaults(rdnx-render)

# Only the application bootstrap and native interop need the selected adapter.
add_library(rdnx-render-sdl3 INTERFACE)
target_include_directories(rdnx-render-sdl3 INTERFACE backend/sdl3/include)
target_link_libraries(rdnx-render-sdl3 INTERFACE SDL3::SDL3)
target_link_libraries(rdnx-render PRIVATE rdnx-render-sdl3)
target_sources(rdnx-render PRIVATE
  src/backend/sdl3/device.cpp
  src/backend/sdl3/canvas.cpp
  src/backend/sdl3/video.cpp)
