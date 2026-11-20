function(rdnx_add_native_test target source library test_name)
  add_executable(${target} ${source} src/test_process.cpp)
  target_link_libraries(${target} PRIVATE ${library})
  rdnx_target_defaults(${target})
  add_test(NAME ${test_name} COMMAND ${target})
endfunction()

rdnx_add_native_test(rdnx-test-song-features src/song_features.cpp rdnx-app viewer_song_features)
rdnx_add_native_test(rdnx-test-side-visuals src/side_visuals.cpp rdnx-app viewer_side_visuals)
rdnx_add_native_test(rdnx-test-scene-transition src/scene_transition.cpp rdnx-app viewer_scene_transition)
rdnx_add_native_test(rdnx-test-hit-sound src/hit_sound.cpp rdnx-app viewer_hit_sound)
rdnx_add_native_test(rdnx-test-audio-fade src/audio_fade.cpp rdnx-app viewer_audio_fade)
rdnx_add_native_test(rdnx-test-judgments src/judgment.cpp rdnx-app viewer_judgments)
rdnx_add_native_test(rdnx-test-input src/input.cpp rdnx-app viewer_pointer_input)
set_tests_properties(viewer_pointer_input
  PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
)
rdnx_add_native_test(rdnx-test-replay src/replay.cpp rdnx-app rdnx_replay)
target_link_libraries(rdnx-test-replay PRIVATE rdnx_sqlite)
set_tests_properties(rdnx_replay
  PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
)

rdnx_add_native_test(rdnx-test-interface src/interface.cpp rdnx-app viewer_interface)
target_sources(rdnx-test-interface PRIVATE
  src/interface/preferences.cpp
  src/interface/display.cpp
  src/interface/navigation.cpp
  src/interface/sorting.cpp
  src/interface/pause.cpp
  src/interface/lifecycle.cpp
  src/interface/music_packages.cpp
  src/interface/chart_media.cpp
  src/interface/system_audio.cpp
  src/interface/tutorial.cpp
)
add_test(NAME rdnx_lifecycle COMMAND rdnx-test-interface --lifecycle)
add_test(NAME viewer_pause COMMAND rdnx-test-interface --pause)
add_test(NAME viewer_sort_ui COMMAND rdnx-test-interface --sort)
add_test(NAME viewer_game_preferences COMMAND rdnx-test-interface --preferences)
add_test(NAME viewer_display_options COMMAND rdnx-test-interface --display)
add_test(NAME viewer_navigation COMMAND rdnx-test-interface --navigation)
add_test(NAME rdnx_tutorial COMMAND rdnx-test-interface --tutorial)
set_tests_properties(rdnx_tutorial PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
add_test(NAME rdnx_system_audio COMMAND rdnx-test-interface --system-audio)
set_tests_properties(rdnx_system_audio PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
add_test(NAME rdnx_bga_filter COMMAND rdnx-test-interface --bga-filter)
set_tests_properties(rdnx_bga_filter PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")

rdnx_add_native_test(rdnx-test-regression src/regression.cpp rdnx-app viewer_regression)
target_compile_definitions(rdnx-test-regression PRIVATE
  DNX_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)
add_test(NAME viewer_preview_audio COMMAND rdnx-test-regression --preview)
add_test(NAME viewer_timing COMMAND rdnx-test-regression --timing)
add_test(NAME viewer_scroll COMMAND rdnx-test-regression --scroll)

set_tests_properties(
  viewer_side_visuals viewer_scene_transition
  PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy"
)
set_tests_properties(
  viewer_hit_sound viewer_audio_fade viewer_regression viewer_preview_audio
  PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy"
)
set_tests_properties(
  viewer_interface viewer_pause viewer_sort_ui viewer_game_preferences
  viewer_display_options viewer_navigation rdnx_lifecycle
  PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
)
set_tests_properties(
  viewer_song_features viewer_side_visuals viewer_hit_sound
  viewer_sort_ui viewer_game_preferences viewer_navigation
  PROPERTIES LABELS smoke
)
set_tests_properties(viewer_regression PROPERTIES LABELS exhaustive)

rdnx_add_native_test(rdnx-test-platform src/platform.cpp rdnx-platform rdnx_platform)
set_tests_properties(rdnx_platform PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" LABELS smoke)
set_tests_properties(rdnx_lifecycle PROPERTIES LABELS smoke)

if(Python3_Interpreter_FOUND)
  set(RDNX_VFS_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/resource-fixtures")
  add_custom_command(
    OUTPUT "${RDNX_VFS_FIXTURES}/resources.rpak"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/data/make_resources.py" "${RDNX_VFS_FIXTURES}"
    DEPENDS data/make_resources.py
    VERBATIM
  )
  add_custom_target(rdnx-resource-fixtures DEPENDS "${RDNX_VFS_FIXTURES}/resources.rpak")
  rdnx_add_native_test(rdnx-test-resources src/resources.cpp rdnx-platform rdnx_resources)
  target_compile_definitions(rdnx-test-resources PRIVATE DNX_VFS_FIXTURES="${RDNX_VFS_FIXTURES}")
  add_dependencies(rdnx-test-resources rdnx-resource-fixtures)
  add_test(NAME rdnx_asset_pack COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/assets/test_pack.py")
  set_tests_properties(rdnx_resources rdnx_asset_pack PROPERTIES LABELS smoke)
endif()

if(Python3_Interpreter_FOUND)
  set(RDNX_MUSIC_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/music-zip-fixtures")
  add_custom_command(
    OUTPUT "${RDNX_MUSIC_FIXTURES}/external/external.one.zip"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/data/make_music_packages.py" "${RDNX_MUSIC_FIXTURES}"
    DEPENDS data/make_music_packages.py data/44100.wav
    VERBATIM
  )
  add_custom_target(rdnx-music-fixtures DEPENDS "${RDNX_MUSIC_FIXTURES}/external/external.one.zip")
  rdnx_add_native_test(rdnx-test-music-packages src/music_packages.cpp rdnx-app rdnx_music_packages)
  target_compile_definitions(rdnx-test-music-packages PRIVATE DNX_MUSIC_FIXTURES="${RDNX_MUSIC_FIXTURES}")
  target_compile_definitions(rdnx-test-interface PRIVATE DNX_MUSIC_FIXTURES="${RDNX_MUSIC_FIXTURES}")
  add_dependencies(rdnx-test-music-packages rdnx-music-fixtures)
  add_dependencies(rdnx-test-interface rdnx-music-fixtures)
  add_test(NAME rdnx_music_packages_ui COMMAND rdnx-test-interface --packages)
  set_tests_properties(rdnx_music_packages PROPERTIES LABELS smoke)
  set_tests_properties(rdnx_music_packages_ui PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
endif()

rdnx_add_native_test(rdnx-test-chart-media src/chart_media.cpp rdnx-app rdnx_chart_media)
add_test(NAME rdnx_chart_media_ui COMMAND rdnx-test-interface --media)
set_tests_properties(rdnx_chart_media PROPERTIES LABELS smoke)
set_tests_properties(rdnx_chart_media_ui PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")

rdnx_add_native_test(rdnx-test-startup src/startup.cpp rdnx-app rdnx_startup)
target_compile_definitions(rdnx-test-startup PRIVATE DNX_MUSIC_FIXTURES="${RDNX_MUSIC_FIXTURES}")
add_dependencies(rdnx-test-startup rdnx-music-fixtures)
set_tests_properties(rdnx_startup PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")

add_test(NAME rdnx_standalone_songs_ui COMMAND rdnx-test-interface --singles)
set_tests_properties(rdnx_standalone_songs_ui PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")

rdnx_add_native_test(rdnx-test-bga src/bga.cpp rdnx-app rdnx_bga)
target_include_directories(rdnx-test-bga PRIVATE "${CMAKE_SOURCE_DIR}/packages/rdnx-app/src/render")
target_compile_definitions(rdnx-test-bga PRIVATE DNX_VFS_FIXTURES="${RDNX_VFS_FIXTURES}")
add_dependencies(rdnx-test-bga rdnx-resource-fixtures)
set_tests_properties(rdnx_bga PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")

rdnx_add_native_test(rdnx-test-particles src/particles.cpp rdnx-app rdnx_particles)
target_compile_definitions(rdnx-test-particles PRIVATE DNX_VFS_FIXTURES="${RDNX_VFS_FIXTURES}")
add_dependencies(rdnx-test-particles rdnx-resource-fixtures)
set_tests_properties(rdnx_particles PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")

rdnx_add_native_test(rdnx-test-hit-effects src/hit_effects.cpp rdnx-app rdnx_hit_effects)
set_tests_properties(rdnx_hit_effects PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")

rdnx_add_native_test(rdnx-test-renderer src/renderer.cpp rdnx-app rdnx_renderer)
set_tests_properties(rdnx_renderer PROPERTIES LABELS smoke ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")

if(EXISTS "${CMAKE_SOURCE_DIR}/work/cdn/03200101_Android/_song_16383")
  add_test(NAME rdnx_bga_profiles COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/extract/test_bga_profiles.py")
  set_tests_properties(rdnx_bga_profiles PROPERTIES LABELS smoke)
endif()
