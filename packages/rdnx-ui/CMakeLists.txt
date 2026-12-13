add_library(rdnx-ui STATIC
  src/components/choices.cpp
  src/components/component.cpp
  src/components/controls.cpp
  src/components/marquee.cpp
  src/components/pause_overlay.cpp
  src/components/slider.cpp
  src/components/text_field.cpp
  src/interaction/interaction.cpp
  src/layout/collection.cpp
  src/layout/layout.cpp
  src/layout/scroll.cpp
  src/screens/decorations.cpp
  src/screens/gameplay.cpp
  src/screens/results.cpp
  src/screens/startup.cpp
  src/screens/settings.cpp
  src/screens/selection.cpp
  src/screens/selection_parts.cpp
  src/screens/screen_host.cpp
  src/style/style.cpp
)
target_include_directories(rdnx-ui PUBLIC include)
target_link_libraries(rdnx-ui PUBLIC rdnx-render)
rdnx_target_defaults(rdnx-ui)
