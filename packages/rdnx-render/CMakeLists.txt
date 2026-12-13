rdnx_library(rdnx-render DIRECTORIES
  src/animation src/audio src/graphics src/timing src/video src/backend/sdl3
)
target_include_directories(rdnx-render PRIVATE src)
target_link_libraries(rdnx-render PRIVATE
  Threads::Threads SDL3::SDL3 SDL3_ttf::SDL3_ttf SDL3_image::SDL3_image SDL3_mixer::SDL3_mixer
)

# The patched SDL renderer and its video uploader share a private C API.
set_property(SOURCE src/backend/sdl3/video.cpp APPEND PROPERTY
  INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/third_party/cmake")
