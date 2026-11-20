set(BUILD_TESTING OFF)

# Replay dependencies, shared by the desktop and Android builds.
include(FetchContent)
FetchContent_Declare(
  rdnx_sqlite_source
  URL https://sqlite.org/2026/sqlite-amalgamation-3540100.zip
  URL_HASH SHA256=0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9
  TLS_VERIFY TRUE
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
)
FetchContent_Declare(
  rdnx_picosha2_source
  URL https://codeload.github.com/okdshin/PicoSHA2/tar.gz/161cb3fc4170fa7a3eca9e582cebd27cc4d1fe29
  URL_HASH SHA256=6cf473a00c98298d3ddee0aed853e3c799791f49dbc01c996ea46cb248e85802
  TLS_VERIFY TRUE
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  # PicoSHA2 is header-only; skip the upstream examples and tests.
  SOURCE_SUBDIR include
)
FetchContent_MakeAvailable(rdnx_sqlite_source rdnx_picosha2_source)

find_package(Threads REQUIRED)
add_library(rdnx_sqlite STATIC "${rdnx_sqlite_source_SOURCE_DIR}/sqlite3.c")
target_include_directories(rdnx_sqlite SYSTEM PUBLIC "${rdnx_sqlite_source_SOURCE_DIR}")
target_compile_definitions(rdnx_sqlite PRIVATE SQLITE_OMIT_LOAD_EXTENSION)
target_link_libraries(rdnx_sqlite PRIVATE Threads::Threads)
if(UNIX)
  target_link_libraries(rdnx_sqlite PRIVATE m)
endif()
add_library(rdnx_picosha2 INTERFACE)
target_include_directories(rdnx_picosha2 SYSTEM INTERFACE "${rdnx_picosha2_source_SOURCE_DIR}")

# ---------------------------------------------------------------- SDL3
# Built from source as a subproject so no package manager is required.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
if(OHOS)
  # ArkTS loads SDL's Node-API module before SDL loads the game library.
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
else()
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()
set(SDL_TEST OFF   CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
add_subdirectory(sdl3 EXCLUDE_FROM_ALL)
include(cmake/SdlVulkanWorkaround.cmake)

# ---------------------------------------------------------------- SDL3_mixer
# Audio playback. Same SDL3 family as the rest of the program, and vendored so
# its ogg/vorbis path needs nothing installed. Songs use OGG and hit sounds use WAV; the
# unused codecs are switched off to keep their submodules out of the build.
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
if(OHOS)
  set(SDLMIXER_VORBIS_VORBISFILE_SHARED OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory(sdl3_mixer EXCLUDE_FROM_ALL)

add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/nlohmann/include)
add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)

add_library(glm INTERFACE)
target_include_directories(glm SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/glm)
add_library(glm::glm ALIAS glm)

add_library(imgui STATIC
  ${CMAKE_CURRENT_SOURCE_DIR}/imgui/imgui.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/imgui/imgui_draw.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/imgui/imgui_tables.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/imgui/imgui_widgets.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends/imgui_impl_sdl3.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/imgui ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)

# Resource archives and mount points.
set(PHYSFS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(PHYSFS_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
foreach(format 7Z GRP WAD HOG MVL QPAK SLB ISO9660 VDF)
  set(PHYSFS_ARCHIVE_${format} OFF CACHE BOOL "" FORCE)
endforeach()
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(physfs EXCLUDE_FROM_ALL)
