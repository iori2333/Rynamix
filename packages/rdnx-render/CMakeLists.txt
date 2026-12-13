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

find_package(Threads REQUIRED)
target_link_libraries(rdnx-render PRIVATE SDL3::SDL3 Threads::Threads
  SDL3_ttf::SDL3_ttf SDL3_image::SDL3_image SDL3_mixer::SDL3_mixer)
target_sources(rdnx-render PRIVATE
  src/backend/sdl3/audio.cpp
  src/backend/sdl3/font.cpp
  src/backend/sdl3/image.cpp
  src/backend/sdl3/device.cpp
  src/backend/sdl3/canvas.cpp
  src/backend/sdl3/video.cpp)

# The patched SDL renderer and its video uploader share a private C API.
set_property(SOURCE src/backend/sdl3/video.cpp APPEND PROPERTY
  INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/third_party/cmake")
