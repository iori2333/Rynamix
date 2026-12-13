find_package(Threads REQUIRED)

add_library(rdnx-app STATIC
  src/assets/animation_reader.cpp
  src/assets/animation_scene.cpp
  src/assets/chart.cpp
  src/assets/decoration.cpp
  src/assets/decoration_animation.cpp
  src/assets/decoration_assets.cpp
  src/assets/ending_assets.cpp
  src/assets/grade_assets.cpp
  src/assets/image_assets.cpp
  src/assets/json.cpp
  src/assets/music_package.cpp
  src/assets/particles.cpp
  src/assets/playfield_assets.cpp
  src/assets/text.cpp
  src/assets/theme.cpp
  src/assets/ui_assets.cpp
  src/audio/audio.cpp
  src/audio/hit_sound.cpp
  src/data/chart_modifiers.cpp
  src/data/decoration_selection.cpp
  src/data/game_options.cpp
  src/data/library_selection.cpp
  src/data/replay.cpp
  src/data/settings.cpp
  src/game/app.cpp
  src/game/gameplay_hud.cpp
  src/game/input.cpp
  src/game/menu_input.cpp
  src/game/rank_rewards.cpp
  src/game/selection_screen.cpp
  src/game/song_order.cpp
  src/game/stage_decorations.cpp
  src/game/stage_gameplay.cpp
  src/game/stage_rankselect.cpp
  src/game/stage_results.cpp
  src/game/stage_settings.cpp
  src/game/stage_songselect.cpp
  src/game/stage_startup.cpp
  src/render/bga_video.cpp
  src/render/render.cpp
  src/render/scene_presentation.cpp
)
target_include_directories(rdnx-app PUBLIC include PRIVATE src)
target_link_libraries(rdnx-app PUBLIC
  Threads::Threads
  rdnx-game
  rdnx-render
  rdnx-ui
  rdnx-platform
  nlohmann_json::nlohmann_json
)
target_link_libraries(rdnx-app PRIVATE rdnx_sqlite rdnx_picosha2)
rdnx_target_defaults(rdnx-app)
