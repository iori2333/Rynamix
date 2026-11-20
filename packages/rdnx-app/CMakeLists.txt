find_package(Threads REQUIRED)

add_library(rdnx-app STATIC
  src/audio/audio.cpp
  src/audio/hit_sound.cpp
  src/data/calibration.cpp
  src/data/chart.cpp
  src/data/chart_modifiers.cpp
  src/data/game_options.cpp
  src/data/json.cpp
  src/data/judgment.cpp
  src/data/layout.cpp
  src/data/library_selection.cpp
  src/data/music_package.cpp
  src/data/note_geometry.cpp
  src/data/replay.cpp
  src/data/settings.cpp
  src/game/app.cpp
  src/game/input.cpp
  src/game/gameplay_ending.cpp
  src/game/gameplay_hud.cpp
  src/game/interface.cpp
  src/game/touch_ui.cpp
  src/game/song_order.cpp
  src/game/stage_gameplay.cpp
  src/game/stage_results.cpp
  src/game/stage_settings.cpp
  src/game/stage_startup.cpp
  src/game/stage_songselect.cpp
  src/render/field_renderer.cpp
  src/render/bga.cpp
  src/render/bga_particles.cpp
  src/render/bga_mesh_scene.cpp
  src/render/bga_mesh_gpu.cpp
  src/render/frame_pacer.cpp
  src/render/grade_badge.cpp
  src/render/hit_effects.cpp
  src/render/note_renderer.cpp
  src/render/particles.cpp
  src/render/render.cpp
  src/render/scene_presentation.cpp
  src/render/side_cue.cpp
  src/render/ui_widgets.cpp
)
target_include_directories(rdnx-app PUBLIC include)
target_include_directories(rdnx-app PRIVATE "${PROJECT_SOURCE_DIR}/third_party/stb")
target_link_libraries(rdnx-app PUBLIC
  Threads::Threads
  rdnx-platform
  nlohmann_json::nlohmann_json
  SDL3_mixer::SDL3_mixer
  imgui
)
target_link_libraries(rdnx-app PRIVATE glm::glm rdnx_sqlite rdnx_picosha2)
rdnx_target_defaults(rdnx-app)
