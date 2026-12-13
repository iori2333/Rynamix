include(CMakeDependentOption)
cmake_dependent_option(RDNX_ASSET_TOOLS "Enable resource packaging tools" ON "RDNX_WITH_ASSETS" OFF)
if(RDNX_ASSET_TOOLS OR BUILD_TESTING)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
endif()
if(RDNX_ASSET_TOOLS)
  add_custom_target(pack-assets
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/assets/pack.py"
      --source "${RDNX_ASSET_DIR}"
      --output "${CMAKE_BINARY_DIR}/bin/resources.rpak"
      --core-only
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Packing the runtime resource dependency closure"
    VERBATIM
  )
endif()

if(BUILD_TESTING)
  set(resource_fixtures "${CMAKE_CURRENT_BINARY_DIR}/fixtures/resources")
  add_custom_command(
    OUTPUT "${resource_fixtures}/resources.rpak"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/make_resources.py" "${resource_fixtures}"
    DEPENDS fixtures/make_resources.py VERBATIM)
  add_custom_target(rdnx-resource-fixtures DEPENDS "${resource_fixtures}/resources.rpak")
  set_property(TARGET rdnx-resource-fixtures PROPERTY RDNX_FIXTURE_DIRECTORY "${resource_fixtures}")

  set(theme_fixtures "${CMAKE_CURRENT_BINARY_DIR}/fixtures/themes")
  add_custom_command(
    OUTPUT "${theme_fixtures}/archive.zip"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/make_themes.py" "${theme_fixtures}"
    DEPENDS fixtures/make_themes.py fixtures/fixture_media.py VERBATIM)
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
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/make_app.py"
      "${app_archive}" "${theme_fixtures}" "${test_font}"
    DEPENDS fixtures/make_app.py fixtures/fixture_media.py "${theme_fixtures}/archive.zip" "${test_font}"
    VERBATIM)
  add_custom_target(rdnx-app-fixtures DEPENDS "${app_archive}")
  set_property(TARGET rdnx-app-fixtures PROPERTY RDNX_FIXTURE_ARCHIVE "${app_archive}")

  set(music_fixtures "${CMAKE_CURRENT_BINARY_DIR}/fixtures/music")
  add_custom_command(
    OUTPUT "${music_fixtures}/external/external.one.zip"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/make_music_packages.py"
      "${music_fixtures}"
    DEPENDS fixtures/make_music_packages.py fixtures/fixture_media.py VERBATIM)
  add_custom_target(rdnx-music-fixtures DEPENDS "${music_fixtures}/external/external.one.zip")
  set_property(TARGET rdnx-music-fixtures PROPERTY RDNX_FIXTURE_DIRECTORY "${music_fixtures}")

  add_test(NAME rdnx_asset_pack COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/test_pack.py")
  set_tests_properties(rdnx_asset_pack PROPERTIES LABELS "tools;component;resources;smoke" TIMEOUT 15)
endif()
