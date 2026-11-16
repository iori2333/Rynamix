add_library(rdnx-render STATIC
  src/field_renderer.cpp
  src/frame_pacer.cpp
  src/hit_effects.cpp
  src/note_renderer.cpp
  src/particles.cpp
  src/render.cpp
  src/scene_presentation.cpp
  src/side_cue.cpp
  src/ui_widgets.cpp
)

target_include_directories(rdnx-render PUBLIC include)
target_link_libraries(rdnx-render PUBLIC rdnx-data SDL3::SDL3 imgui)
target_include_directories(rdnx-render PRIVATE "${CMAKE_SOURCE_DIR}/third_party/stb")
rdnx_target_defaults(rdnx-render)
