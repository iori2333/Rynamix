add_library(rdnx-game STATIC
  src/render/background.cpp
  src/rules/input.cpp
  src/rules/chart_rules.cpp
  src/rules/judgment.cpp
  src/rules/note_geometry.cpp
)
target_include_directories(rdnx-game PUBLIC include)
target_link_libraries(rdnx-game PUBLIC SDL3::SDL3)
rdnx_target_defaults(rdnx-game)
