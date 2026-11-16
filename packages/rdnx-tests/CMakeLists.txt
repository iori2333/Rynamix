function(rdnx_add_native_test target source library test_name)
  add_executable(${target} ${source})
  target_link_libraries(${target} PRIVATE ${library})
  rdnx_target_defaults(${target})
  add_test(NAME ${test_name} COMMAND ${target})
endfunction()

rdnx_add_native_test(rdnx-test-song-features src/song_features.cpp rdnx-app viewer_song_features)
rdnx_add_native_test(rdnx-test-side-visuals src/side_visuals.cpp rdnx-render viewer_side_visuals)
rdnx_add_native_test(rdnx-test-scene-transition src/scene_transition.cpp rdnx-render viewer_scene_transition)
rdnx_add_native_test(rdnx-test-hit-sound src/hit_sound.cpp rdnx-audio viewer_hit_sound)
rdnx_add_native_test(rdnx-test-audio-fade src/audio_fade.cpp rdnx-audio viewer_audio_fade)
rdnx_add_native_test(rdnx-test-judgments src/judgment.cpp rdnx-data viewer_judgments)

add_executable(rdnx-test-interface
  src/interface.cpp
  src/interface/preferences.cpp
  src/interface/display.cpp
  src/interface/navigation.cpp
  src/interface/sorting.cpp
  src/interface/pause.cpp
)
target_link_libraries(rdnx-test-interface PRIVATE rdnx-app)
rdnx_target_defaults(rdnx-test-interface)
add_test(NAME viewer_interface COMMAND rdnx-test-interface)
add_test(NAME viewer_pause COMMAND rdnx-test-interface --pause)
add_test(NAME viewer_sort_ui COMMAND rdnx-test-interface --sort)
add_test(NAME viewer_game_preferences COMMAND rdnx-test-interface --preferences)
add_test(NAME viewer_display_options COMMAND rdnx-test-interface --display)
add_test(NAME viewer_navigation COMMAND rdnx-test-interface --navigation)

rdnx_add_native_test(rdnx-test-regression src/regression.cpp rdnx-audio viewer_regression)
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
  viewer_display_options viewer_navigation
  PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
)
set_tests_properties(
  viewer_song_features viewer_side_visuals viewer_hit_sound
  viewer_sort_ui viewer_game_preferences viewer_navigation
  PROPERTIES LABELS smoke
)
set_tests_properties(viewer_regression PROPERTIES LABELS exhaustive)
