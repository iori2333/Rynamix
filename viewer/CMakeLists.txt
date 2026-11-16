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

# ---------------------------------------------------------------- deps
# stb_image: single-header PNG decode (SDL does not cover image files)
set(DNX_STB_DIR ${DNX_REPO_ROOT}/third_party/stb)

# ---------------------------------------------------------------- app
add_executable(dnxviewer
  src/main.cpp
  src/app.cpp
  src/json.cpp
  src/pathutil.cpp
  src/chart.cpp
  src/layout.cpp
  src/audio.cpp
  src/render.cpp
  src/text.cpp
  src/stage_songselect.cpp
  src/stage_gameplay.cpp
)

target_include_directories(dnxviewer PRIVATE
  include
  ${DNX_STB_DIR}
)

target_link_libraries(dnxviewer PRIVATE SDL3::SDL3 SDL3_ttf::SDL3_ttf SDL3_mixer::SDL3_mixer)

if(MSVC)
  target_compile_options(dnxviewer PRIVATE /W4 /WX- /utf-8)
else()
  target_compile_options(dnxviewer PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
