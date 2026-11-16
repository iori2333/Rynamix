cmake_minimum_required(VERSION 3.24)
project(dnxviewer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------- SDL3
# Built from source as a subproject so no package manager is required.
get_filename_component(DNX_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON  CACHE BOOL "" FORCE)
set(SDL_TEST OFF   CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
add_subdirectory(${DNX_REPO_ROOT}/third_party/sdl3 ${CMAKE_BINARY_DIR}/sdl3 EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------- SDL3_ttf
# Brings its own FreeType + harfbuzz when vendored, so there is nothing to
# install. This is the text renderer; no hand-rolled glyph atlas.
set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
set(SDLTTF_INSTALL OFF CACHE BOOL "" FORCE)
set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(${DNX_REPO_ROOT}/third_party/sdl3_ttf ${CMAKE_BINARY_DIR}/sdl3_ttf EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------- SDL3_mixer
# Audio playback. Same SDL3 family as the rest of the program, and vendored so
# its ogg/vorbis path needs nothing installed. The chart audio is ogg, so the
# other codecs are switched off to keep their submodules out of the build.
set(SDLMIXER_VENDORED ON CACHE BOOL "" FORCE)
set(SDLMIXER_INSTALL OFF CACHE BOOL "" FORCE)
set(SDLMIXER_TESTS OFF CACHE BOOL "" FORCE)
set(SDLMIXER_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDLMIXER_OPUS OFF CACHE BOOL "" FORCE)
set(SDLMIXER_FLAC OFF CACHE BOOL "" FORCE)
set(SDLMIXER_GME OFF CACHE BOOL "" FORCE)
set(SDLMIXER_MOD OFF CACHE BOOL "" FORCE)
set(SDLMIXER_MP3 OFF CACHE BOOL "" FORCE)
set(SDLMIXER_MIDI OFF CACHE BOOL "" FORCE)
set(SDLMIXER_WAVPACK OFF CACHE BOOL "" FORCE)
add_subdirectory(${DNX_REPO_ROOT}/third_party/sdl3_mixer ${CMAKE_BINARY_DIR}/sdl3_mixer EXCLUDE_FROM_ALL)

add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE ${DNX_REPO_ROOT}/third_party/nlohmann/include)
add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)

add_library(imgui STATIC
  ${DNX_REPO_ROOT}/third_party/imgui/imgui.cpp
  ${DNX_REPO_ROOT}/third_party/imgui/imgui_draw.cpp
  ${DNX_REPO_ROOT}/third_party/imgui/imgui_tables.cpp
  ${DNX_REPO_ROOT}/third_party/imgui/imgui_widgets.cpp
  ${DNX_REPO_ROOT}/third_party/imgui/backends/imgui_impl_sdl3.cpp
  ${DNX_REPO_ROOT}/third_party/imgui/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui PUBLIC ${DNX_REPO_ROOT}/third_party/imgui ${DNX_REPO_ROOT}/third_party/imgui/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)

add_library(dnx_data STATIC src/json.cpp src/pathutil.cpp src/chart.cpp src/layout.cpp src/note_geometry.cpp src/calibration.cpp src/settings.cpp src/judgment.cpp src/chart_modifiers.cpp src/game_options.cpp)
target_include_directories(dnx_data PUBLIC include)
target_link_libraries(dnx_data PUBLIC nlohmann_json::nlohmann_json)
target_compile_definitions(dnx_data PUBLIC
  DNX_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
  DNX_SONGS_DIR="${DNX_REPO_ROOT}/assets/Dynamix_3.20.01_extracted/songs"
)

add_library(dnx_audio STATIC src/audio.cpp src/hit_sound.cpp)
target_link_libraries(dnx_audio PUBLIC dnx_data SDL3_mixer::SDL3_mixer SDL3::SDL3)

add_library(dnx_render STATIC src/render.cpp src/text.cpp src/note_renderer.cpp src/field_renderer.cpp src/hit_effects.cpp src/particles.cpp src/frame_pacer.cpp src/interface.cpp src/ui_widgets.cpp src/scene_presentation.cpp src/side_cue.cpp)
target_include_directories(dnx_render PRIVATE ${DNX_REPO_ROOT}/third_party/stb)
target_link_libraries(dnx_render PUBLIC dnx_data SDL3::SDL3 SDL3_ttf::SDL3_ttf imgui)

add_library(dnx_app STATIC src/app.cpp src/stage_songselect.cpp src/stage_gameplay.cpp src/stage_settings.cpp src/stage_results.cpp src/gameplay_ending.cpp src/gameplay_hud.cpp src/song_order.cpp)
target_link_libraries(dnx_app PUBLIC dnx_audio dnx_render)
add_executable(dnxviewer src/main.cpp)
target_link_libraries(dnxviewer PRIVATE dnx_app)

foreach(target dnx_data dnx_audio dnx_render dnx_app dnxviewer)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter)
  endif()
endforeach()

include(CTest)
if(BUILD_TESTING)
  add_executable(viewer_song_features tests/song_features.cpp)
  target_link_libraries(viewer_song_features PRIVATE dnx_app)
  add_test(NAME viewer_song_features COMMAND viewer_song_features)
  add_executable(viewer_side_visuals tests/side_visuals.cpp)
  target_link_libraries(viewer_side_visuals PRIVATE dnx_render)
  add_test(NAME viewer_side_visuals COMMAND viewer_side_visuals)
  set_tests_properties(viewer_side_visuals PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")
  add_executable(viewer_scene_transition tests/scene_transition.cpp)
  target_link_libraries(viewer_scene_transition PRIVATE dnx_render)
  add_test(NAME viewer_scene_transition COMMAND viewer_scene_transition)
  set_tests_properties(viewer_scene_transition PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")
  add_executable(viewer_hit_sound tests/hit_sound.cpp)
  target_link_libraries(viewer_hit_sound PRIVATE dnx_audio)
  add_test(NAME viewer_hit_sound COMMAND viewer_hit_sound)
  set_tests_properties(viewer_hit_sound PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy")
  add_executable(viewer_audio_fade tests/audio_fade.cpp)
  target_link_libraries(viewer_audio_fade PRIVATE dnx_audio)
  add_test(NAME viewer_audio_fade COMMAND viewer_audio_fade)
  set_tests_properties(viewer_audio_fade PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy")
  add_executable(viewer_judgments tests/judgment.cpp)
  target_link_libraries(viewer_judgments PRIVATE dnx_data)
  add_test(NAME viewer_judgments COMMAND viewer_judgments)
  add_executable(viewer_interface tests/interface.cpp)
  target_link_libraries(viewer_interface PRIVATE dnx_app)
  add_test(NAME viewer_interface COMMAND viewer_interface)
  add_test(NAME viewer_pause COMMAND viewer_interface --pause)
  add_test(NAME viewer_sort_ui COMMAND viewer_interface --sort)
  add_test(NAME viewer_game_preferences COMMAND viewer_interface --preferences)
  set_tests_properties(viewer_game_preferences PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  add_test(NAME viewer_display_options COMMAND viewer_interface --display)
  set_tests_properties(viewer_display_options PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  add_test(NAME viewer_navigation COMMAND viewer_interface --navigation)
  set_tests_properties(viewer_navigation PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  set_tests_properties(viewer_sort_ui PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  set_tests_properties(viewer_pause PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  set_tests_properties(viewer_interface PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  add_executable(viewer_regression tests/regression.cpp)
  target_link_libraries(viewer_regression PRIVATE dnx_data dnx_audio)
  target_compile_definitions(viewer_regression PRIVATE DNX_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
  add_test(NAME viewer_regression COMMAND viewer_regression)
  add_test(NAME viewer_preview_audio COMMAND viewer_regression --preview)
  set_tests_properties(viewer_preview_audio PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy")
  add_test(NAME viewer_timing COMMAND viewer_regression --timing)
  add_test(NAME viewer_scroll COMMAND viewer_regression --scroll)
  set_tests_properties(viewer_regression PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy")
endif()
