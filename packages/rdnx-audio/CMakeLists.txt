add_library(rdnx-audio STATIC
  src/audio.cpp
  src/hit_sound.cpp
)

target_include_directories(rdnx-audio PUBLIC include)
target_link_libraries(rdnx-audio PUBLIC rdnx-data SDL3_mixer::SDL3_mixer SDL3::SDL3)
rdnx_target_defaults(rdnx-audio)
