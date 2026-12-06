include(cmake/Contracts.cmake)

# Rules: no SDL initialization, music catalogue, renderer or wall-clock waits.
rdnx_native(rdnx-test-judgments unit/judgment.cpp rdnx-app viewer_judgments unit judgment smoke judgment-boundaries-and-frame-invariance)
rdnx_native(rdnx-test-song-features unit/song_features.cpp rdnx-app viewer_song_features unit library smoke ordering-and-note-modifier-invariants)
rdnx_native(rdnx-test-geometry unit/geometry.cpp rdnx-app rdnx_geometry unit timing smoke chart-clock-inverse-and-mixer-approach)
rdnx_native(rdnx-test-scroll unit/scroll.cpp rdnx-app viewer_scroll unit timing smoke bpm-independent-travel)
rdnx_native(rdnx-test-chords unit/chords.cpp rdnx-app rdnx_chord_highlights unit judgment smoke simultaneous-head-selection)
rdnx_native(rdnx-test-settings unit/settings.cpp rdnx-app rdnx_settings_schema unit settings smoke legacy-settings-migration)

# Components: test native adapters or packaged resource contracts directly.
rdnx_native(rdnx-test-scene-transition component/scene_transition.cpp rdnx-app viewer_scene_transition component rendering smoke scene-preparation-and-compositing)
rdnx_native(rdnx-test-hit-sound component/hit_sound.cpp rdnx-app viewer_hit_sound component audio smoke offline-hit-mixing)
rdnx_native(rdnx-test-audio-fade component/audio_fade.cpp rdnx-app viewer_audio_fade component audio full native-fade-and-predecode-reuse)
rdnx_native(rdnx-test-audio-playback component/audio_playback.cpp rdnx-app rdnx_audio_playback component audio full sample-rate-seek-pause-eof-loop)
target_compile_definitions(rdnx-test-audio-playback PRIVATE DNX_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
rdnx_native(rdnx-test-chart-media component/chart_media.cpp rdnx-app rdnx_chart_media component library smoke media-schema-and-filter-contract)
rdnx_native(rdnx-test-platform component/platform.cpp rdnx-platform rdnx_platform component platform smoke platform-io-and-lifecycle-translation)
rdnx_native(rdnx-test-particles component/particles.cpp rdnx-app rdnx_particles component rendering smoke particle-cache-equivalence)
rdnx_native(rdnx-test-hit-effects component/hit_effects.cpp rdnx-app rdnx_hit_effects component rendering smoke hold-feedback-no-duplicate-tail)
rdnx_native(rdnx-test-renderer component/renderer.cpp rdnx-app rdnx_renderer component rendering smoke invalid-driver-fallback)
rdnx_native(rdnx-test-decorations component/decorations.cpp rdnx-app rdnx_decoration_state component decorations smoke animation-and-collision-state-machine)

if(Python3_Interpreter_FOUND)
  set(RDNX_VFS_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/resource-fixtures")
  add_custom_command(
    OUTPUT "${RDNX_VFS_FIXTURES}/resources.rpak"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/data/make_resources.py" "${RDNX_VFS_FIXTURES}"
    DEPENDS data/make_resources.py VERBATIM)
  add_custom_target(rdnx-resource-fixtures DEPENDS "${RDNX_VFS_FIXTURES}/resources.rpak")
  rdnx_native(rdnx-test-resources component/resources.cpp rdnx-platform rdnx_resources component resources smoke vfs-stream-isolation-and-mount-priority)
  target_compile_definitions(rdnx-test-resources PRIVATE DNX_VFS_FIXTURES="${RDNX_VFS_FIXTURES}")
  add_dependencies(rdnx-test-resources rdnx-resource-fixtures)
  rdnx_case(rdnx_asset_pack "${Python3_EXECUTABLE}" component resources smoke archive-pack-roundtrip
    "${CMAKE_SOURCE_DIR}/tools/assets/test_pack.py")

  set(RDNX_MUSIC_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/music-zip-fixtures")
  add_custom_command(
    OUTPUT "${RDNX_MUSIC_FIXTURES}/external/external.one.zip"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/data/make_music_packages.py" "${RDNX_MUSIC_FIXTURES}"
    DEPENDS data/make_music_packages.py data/44100.wav VERBATIM)
  add_custom_target(rdnx-music-fixtures DEPENDS "${RDNX_MUSIC_FIXTURES}/external/external.one.zip")
  rdnx_native(rdnx-test-music-packages component/music_packages.cpp rdnx-app rdnx_music_packages component library smoke package-discovery-namespace-and-precedence)
  target_compile_definitions(rdnx-test-music-packages PRIVATE DNX_MUSIC_FIXTURES="${RDNX_MUSIC_FIXTURES}")
  add_dependencies(rdnx-test-music-packages rdnx-music-fixtures)
endif()

# Applications: each executable/profile is isolated; no shared temp database.
rdnx_native(rdnx-test-input integration/input.cpp rdnx-app viewer_pointer_input integration input smoke native-events-to-gameplay-judgments)
target_sources(rdnx-test-input PRIVATE support/app.cpp)
rdnx_native(rdnx-test-replay integration/replay.cpp rdnx-app rdnx_replay integration replay full record-replay-integrity-and-retention)
target_link_libraries(rdnx-test-replay PRIVATE rdnx_sqlite)
rdnx_native(rdnx-test-packaged-content integration/packaged_content.cpp rdnx-app rdnx_packaged_content integration resources full shipped-chart-order-and-hold-links)
if(Python3_Interpreter_FOUND)
  rdnx_native(rdnx-test-startup integration/startup.cpp rdnx-app rdnx_startup integration startup full first-run-and-returning-startup-routing)
  target_compile_definitions(rdnx-test-startup PRIVATE DNX_MUSIC_FIXTURES="${RDNX_MUSIC_FIXTURES}")
  add_dependencies(rdnx-test-startup rdnx-music-fixtures)
endif()

rdnx_executable(rdnx-test-app integration/app/runner.cpp rdnx-app integration)
target_sources(rdnx-test-app PRIVATE support/app.cpp
  integration/app/results.cpp integration/app/preferences.cpp
  integration/app/display.cpp integration/app/navigation.cpp
  integration/app/sorting.cpp integration/app/pause.cpp
  integration/app/lifecycle.cpp integration/app/music_packages.cpp
  integration/app/system_audio.cpp integration/app/tutorial.cpp
  integration/app/localization.cpp)
target_compile_definitions(rdnx-test-app PRIVATE RDNX_TEST_SCENARIOS=1 DNX_MUSIC_FIXTURES="${RDNX_MUSIC_FIXTURES}")
if(Python3_Interpreter_FOUND)
  add_dependencies(rdnx-test-app rdnx-music-fixtures)
endif()

# This registry generates both CTest entries and the C++ dispatch table, so an
# unregistered argument can never silently run a different/default scenario.
set(app_cases "// Generated from the single CMake contract registry.\n")
function(rdnx_app_case name callback fixture domain contract)
  rdnx_case(${name} rdnx-test-app integration ${domain} full ${contract} --${name})
  set(app_cases "${app_cases}RDNX_APP_CASE(${name}, ${callback}, ${fixture}, \"${contract}\")\n" PARENT_SCOPE)
endfunction()
rdnx_app_case(viewer_interface runResultsAudio packaged audio successful-results-bgm-and-retry)
rdnx_app_case(rdnx_lifecycle runLifecycle packaged platform app-suspend-resume-audio-policy)
rdnx_app_case(viewer_pause runPause packaged input player-pause-retry-and-exit)
rdnx_app_case(viewer_sort_ui runSorting packaged library sort-search-selection-continuity)
rdnx_app_case(viewer_game_preferences runPreferences packaged settings game-option-controls-and-restart)
rdnx_app_case(viewer_display_options runDisplay packaged settings display-controls-and-touch-gesture-arbitration)
rdnx_app_case(viewer_navigation runNavigation packaged input menu-routing-and-scaled-touch)
rdnx_app_case(rdnx_decorations runDecorations packaged decorations decoration-picker-and-persistence)
rdnx_app_case(rdnx_tutorial runTutorial packaged startup tutorial-option-isolation-and-exit)
rdnx_app_case(rdnx_system_audio runSystemAudio packaged audio empty-selection-and-failure-audio-policy)
rdnx_app_case(rdnx_localization runLocalization packaged settings language-switch-persistence-and-font-coverage)
if(Python3_Interpreter_FOUND)
  rdnx_app_case(rdnx_music_packages_ui runMusicPackages packages library package-filter-selection-restart)
  rdnx_app_case(rdnx_standalone_songs_ui runStandaloneSongs singles library standalone-selection-restart)
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/app_cases.inc" "${app_cases}")

# Test code cannot accumulate unregistered standalone experiments. Optional
# Python-fixture clients are the only excluded translation units.
get_property(test_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(registered_sources)
foreach(target IN LISTS test_targets)
  get_target_property(sources ${target} SOURCES)
  if(sources)
    list(APPEND registered_sources ${sources})
  endif()
endforeach()
file(GLOB_RECURSE test_sources CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  unit/*.cpp component/*.cpp integration/*.cpp support/*.cpp)
if(NOT Python3_Interpreter_FOUND)
  list(REMOVE_ITEM test_sources component/resources.cpp component/music_packages.cpp integration/startup.cpp)
endif()
foreach(source IN LISTS test_sources)
  if(NOT source IN_LIST registered_sources)
    message(FATAL_ERROR "Unregistered test source: ${source}; assign a layer and failure contract")
  endif()
endforeach()
