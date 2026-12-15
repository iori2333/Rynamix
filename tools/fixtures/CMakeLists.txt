set(resource_fixtures "${CMAKE_CURRENT_BINARY_DIR}/fixtures/resources")
add_custom_command(
  OUTPUT "${resource_fixtures}/resources.rpak"
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/make_resources.py" "${resource_fixtures}"
  DEPENDS make_resources.py VERBATIM)
add_custom_target(rdnx-resource-fixtures DEPENDS "${resource_fixtures}/resources.rpak")
set_property(TARGET rdnx-resource-fixtures PROPERTY RDNX_FIXTURE_DIRECTORY "${resource_fixtures}")

set(theme_fixtures "${CMAKE_CURRENT_BINARY_DIR}/fixtures/themes")
add_custom_command(
  OUTPUT "${theme_fixtures}/archive.zip"
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/make_themes.py" "${theme_fixtures}"
  DEPENDS make_themes.py fixture_media.py VERBATIM)
add_custom_target(rdnx-theme-fixtures DEPENDS "${theme_fixtures}/archive.zip")
set_property(TARGET rdnx-theme-fixtures PROPERTY RDNX_FIXTURE_DIRECTORY "${theme_fixtures}")

set(app_archive "${CMAKE_CURRENT_BINARY_DIR}/fixtures/app.zip")
set(test_font "${CMAKE_CURRENT_BINARY_DIR}/fixtures/font.ttf")
configure_file("${PROJECT_SOURCE_DIR}/third_party/imgui/misc/fonts/Roboto-Medium.ttf"
  "${test_font}" COPYONLY)
add_library(rdnx-font-fixture INTERFACE)
target_compile_definitions(rdnx-font-fixture INTERFACE RDNX_TEST_FONT="${test_font}")
add_custom_command(
  OUTPUT "${app_archive}"
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/make_app.py"
    "${app_archive}" "${theme_fixtures}" "${test_font}"
  DEPENDS make_app.py fixture_media.py "${theme_fixtures}/archive.zip" "${test_font}"
  VERBATIM)
add_custom_target(rdnx-app-fixtures DEPENDS "${app_archive}")
set_property(TARGET rdnx-app-fixtures PROPERTY RDNX_FIXTURE_ARCHIVE "${app_archive}")

set(music_fixtures "${CMAKE_CURRENT_BINARY_DIR}/fixtures/music")
add_custom_command(
  OUTPUT "${music_fixtures}/external/external.one.zip"
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/make_music_packages.py"
    "${music_fixtures}"
  DEPENDS make_music_packages.py fixture_media.py VERBATIM)
add_custom_target(rdnx-music-fixtures DEPENDS "${music_fixtures}/external/external.one.zip")
set_property(TARGET rdnx-music-fixtures PROPERTY RDNX_FIXTURE_DIRECTORY "${music_fixtures}")
