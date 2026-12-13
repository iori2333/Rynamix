find_package(Threads REQUIRED)

add_library(rdnx-app STATIC
  src/assets/icons.cpp
  src/assets/playfield_assets.cpp
  src/audio/audio.cpp
  src/audio/hit_sound.cpp
  src/data/animation_reader.cpp
  src/data/chart.cpp
  src/data/chart_modifiers.cpp
  src/data/decoration.cpp
  src/data/decoration_animation.cpp
  src/data/game_options.cpp
  src/data/theme.cpp
  src/data/json.cpp
  src/data/library_selection.cpp
  src/data/music_package.cpp
  src/data/replay.cpp
  src/data/settings.cpp
  src/data/text.cpp
  src/game/app.cpp
  src/game/decoration_motion.cpp
  src/game/input.cpp
  src/game/gameplay_ending.cpp
  src/game/gameplay_hud.cpp
  src/game/interface.cpp
  src/game/menu_input.cpp
  src/game/selection_screen.cpp
  src/game/ui_assets.cpp
  src/game/touch_ui.cpp
  src/game/song_order.cpp
  src/game/stage_decorations.cpp
  src/game/stage_gameplay.cpp
  src/game/stage_results.cpp
  src/game/stage_settings.cpp
  src/game/stage_startup.cpp
  src/game/stage_songselect.cpp
  src/game/stage_rankselect.cpp
  src/render/animation_scene.cpp
  src/render/bga_video.cpp
  src/render/decoration_view.cpp
  src/render/grade_badge.cpp
  src/render/hud_strips.cpp
  src/render/particles.cpp
  src/render/render.cpp
  src/render/scene_presentation.cpp
  src/render/ui_icons.cpp
  src/render/ui_text.cpp
  src/render/ui_widgets.cpp
)
target_include_directories(rdnx-app PUBLIC include PRIVATE src)
target_link_libraries(rdnx-app PUBLIC
  Threads::Threads
  rdnx-game
  rdnx-render
  rdnx-ui
  rdnx-platform
  nlohmann_json::nlohmann_json
  imgui
)
target_link_libraries(rdnx-app PRIVATE rdnx-render-sdl3 rdnx_sqlite rdnx_picosha2)
rdnx_target_defaults(rdnx-app)
