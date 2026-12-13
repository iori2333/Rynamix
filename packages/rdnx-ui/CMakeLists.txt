add_library(rdnx-ui STATIC
  src/components/card.cpp
  src/components/choices.cpp
  src/components/component.cpp
  src/components/controls.cpp
  src/components/fitted_label.cpp
  src/components/image.cpp
  src/components/list_item.cpp
  src/components/marquee.cpp
  src/components/menu.cpp
  src/components/mode_labels.cpp
  src/components/slider.cpp
  src/components/stat_group.cpp
  src/components/text_field.cpp
  src/interaction/interaction.cpp
  src/layout/collection.cpp
  src/layout/layout.cpp
  src/layout/scroll.cpp
  src/screens/decorations.cpp
  src/screens/gameplay/gameplay.cpp
  src/screens/gameplay/pause_overlay.cpp
  src/screens/results.cpp
  src/screens/screen_host.cpp
  src/screens/selection/selection.cpp
  src/screens/selection/selection_parts.cpp
  src/screens/settings.cpp
  src/screens/startup.cpp
  src/style/style.cpp
)
target_include_directories(rdnx-ui PUBLIC include)
target_link_libraries(rdnx-ui PUBLIC rdnx-render)
rdnx_target_defaults(rdnx-ui)
