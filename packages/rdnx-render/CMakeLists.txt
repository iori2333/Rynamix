add_library(rdnx-render STATIC
  src/audio/voice_pool.cpp
  src/timing/frame_pacer.cpp
  src/video/video_player.cpp
  src/graphics/geometry.cpp
  src/animation/animation.cpp
  src/animation/layered_clip.cpp
  src/animation/particles.cpp)
target_include_directories(rdnx-render PUBLIC include PRIVATE src)
rdnx_target_defaults(rdnx-render)

# Only the application bootstrap and native interop need the selected adapter.
add_library(rdnx-render-sdl3 INTERFACE)
target_include_directories(rdnx-render-sdl3 INTERFACE backend/sdl3/include)
target_link_libraries(rdnx-render-sdl3 INTERFACE SDL3::SDL3)
find_package(Threads REQUIRED)
target_link_libraries(rdnx-render PRIVATE rdnx-render-sdl3 Threads::Threads
  SDL3_ttf::SDL3_ttf SDL3_image::SDL3_image SDL3_mixer::SDL3_mixer)
target_sources(rdnx-render PRIVATE
  src/backend/sdl3/audio.cpp
  src/backend/sdl3/font.cpp
  src/backend/sdl3/image.cpp
  src/backend/sdl3/device.cpp
  src/backend/sdl3/canvas.cpp
  src/backend/sdl3/video.cpp)
