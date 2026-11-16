add_library(rdnx-data STATIC
  src/calibration.cpp
  src/chart.cpp
  src/chart_modifiers.cpp
  src/game_options.cpp
  src/json.cpp
  src/judgment.cpp
  src/layout.cpp
  src/note_geometry.cpp
  src/pathutil.cpp
  src/settings.cpp
)

target_include_directories(rdnx-data PUBLIC include)
target_link_libraries(rdnx-data PUBLIC nlohmann_json::nlohmann_json)
target_compile_definitions(rdnx-data PUBLIC
  DNX_ASSET_DIR="${RDNX_ASSET_DIR}"
  DNX_SONGS_DIR="${RDNX_ASSET_DIR}/songs"
)
rdnx_target_defaults(rdnx-data)
