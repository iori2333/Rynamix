add_library(rdnx-app STATIC
  src/app.cpp
  src/gameplay_ending.cpp
  src/gameplay_hud.cpp
  src/interface.cpp
  src/song_order.cpp
  src/stage_gameplay.cpp
  src/stage_results.cpp
  src/stage_settings.cpp
  src/stage_songselect.cpp
)

target_include_directories(rdnx-app PUBLIC include)
target_link_libraries(rdnx-app PUBLIC rdnx-audio rdnx-render)
rdnx_target_defaults(rdnx-app)
