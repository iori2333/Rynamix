add_library(rdnx-game STATIC
  src/render/presentation.cpp
  src/render/field_renderer.cpp
  src/render/note_renderer.cpp
  src/render/hit_effects.cpp
  src/render/playfield_renderer.cpp
  src/session/session.cpp
  src/session/input.cpp
  src/rules/model.cpp
  src/rules/input.cpp
  src/rules/mixer.cpp
  src/rules/judgment_input.cpp
  src/rules/judgment_hold.cpp
  src/rules/chart_rules.cpp
  src/rules/judgment.cpp
  src/rules/geometry.cpp
)
target_include_directories(rdnx-game PUBLIC include)
target_link_libraries(rdnx-game PUBLIC rdnx-render)
rdnx_target_defaults(rdnx-game)
