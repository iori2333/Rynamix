include(FetchContent)
FetchContent_Declare(
  rdnx_nlohmann_json_source
  URL https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp
  URL_HASH SHA256=aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63
  TLS_VERIFY TRUE
  DOWNLOAD_NO_EXTRACT TRUE
  SOURCE_DIR "${FETCHCONTENT_BASE_DIR}/rdnx_nlohmann_json_source-src/nlohmann"
)
FetchContent_MakeAvailable(rdnx_nlohmann_json_source)
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json SYSTEM INTERFACE "${rdnx_nlohmann_json_source_SOURCE_DIR}/..")
add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)

if(RDNX_THIRD_PARTY_JSON_ONLY)
  return()
endif()
set(BUILD_TESTING OFF)

FetchContent_Declare(
  rdnx_sqlite_source
  URL https://sqlite.org/2026/sqlite-amalgamation-3540100.zip
  URL_HASH SHA256=0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9
  TLS_VERIFY TRUE
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
)
FetchContent_Declare(
  rdnx_picosha2_source
  URL https://codeload.github.com/okdshin/PicoSHA2/tar.gz/refs/tags/v1.0.1
  URL_HASH SHA256=9983136544234e573fe07cc1a22fdf978ad7979043e7be2e9082f6d4991ff8a8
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

# SDL_ttf's release archive omits its FreeType submodule. Supply that
# dependency to its find_package call without requiring a host installation.
function(rdnx_add_sdl_ttf)
  foreach(dependency ZLIB BZIP2 PNG HARFBUZZ BROTLI)
    set(FT_DISABLE_${dependency} ON CACHE BOOL "" FORCE)
  endforeach()
  set(SKIP_INSTALL_ALL ON)
  FetchContent_Declare(
    Freetype
    URL https://codeload.github.com/freetype/freetype/tar.gz/refs/tags/VER-2-14-1
    URL_HASH SHA256=44bd69d1f0750603410cfd4f26f1c5523c5a3a087a2dfa8639b757dc7c6677be
    TLS_VERIFY TRUE
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    OVERRIDE_FIND_PACKAGE
  )
  FetchContent_MakeAvailable(Freetype)
  add_library(Freetype::Freetype ALIAS freetype)

  set(SDLTTF_VENDORED OFF)
  set(SDLTTF_INSTALL OFF)
  set(SDLTTF_SAMPLES OFF)
  set(SDLTTF_HARFBUZZ OFF)
  set(SDLTTF_PLUTOSVG OFF)
  FetchContent_Declare(
    rdnx_sdl_ttf
    URL https://github.com/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-3.2.2.tar.gz
    URL_HASH SHA256=63547d58d0185c833213885b635a2c0548201cc8f301e6587c0be1a67e1e045d
    TLS_VERIFY TRUE
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  )
  FetchContent_MakeAvailable(rdnx_sdl_ttf)
endfunction()
rdnx_add_sdl_ttf()

# SDL_image decodes cover art and rasterizes the UI's SVG icons.
set(SDLIMAGE_VENDORED ON)
set(SDLIMAGE_STRICT ON)
set(SDLIMAGE_DEPS_SHARED OFF)
set(SDLIMAGE_INSTALL OFF)
set(SDLIMAGE_SAMPLES OFF)
set(SDLIMAGE_TESTS OFF)
set(SDLIMAGE_BACKEND_STB OFF)
set(SDLIMAGE_BACKEND_WIC OFF)
set(SDLIMAGE_BACKEND_IMAGEIO OFF)
foreach(format ANI AVIF BMP GIF JXL LBM PCX PNM QOI TGA TIF XCF XPM XV)
  set(SDLIMAGE_${format} OFF)
endforeach()
foreach(format JPG PNG WEBP)
  set(SDLIMAGE_${format} ON)
  set(SDLIMAGE_${format}_SAVE OFF)
endforeach()
set(SDLIMAGE_PNG_LIBPNG OFF)
set(SDLIMAGE_SVG ON)
add_subdirectory(sdl3_image EXCLUDE_FROM_ALL)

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
