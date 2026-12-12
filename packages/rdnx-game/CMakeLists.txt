add_library(rdnx-game STATIC
  src/render/animation.cpp
  src/render/layered_clip.cpp
  src/render/background.cpp
  src/session/session.cpp
  src/session/input.cpp
  src/rules/input.cpp
  src/rules/mixer.cpp
  src/rules/manual_judgment.cpp
  src/rules/chart_rules.cpp
  src/rules/judgment.cpp
  src/rules/note_geometry.cpp
)
target_include_directories(rdnx-game PUBLIC include)
target_link_libraries(rdnx-game PUBLIC rdnx-render)
rdnx_target_defaults(rdnx-game)
