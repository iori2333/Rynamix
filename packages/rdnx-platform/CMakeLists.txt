add_library(rdnx-platform STATIC
  src/common/platform.cpp
  src/common/pathutil.cpp
  src/common/resources.cpp
)
target_include_directories(rdnx-platform PUBLIC include PRIVATE src)
target_link_libraries(rdnx-platform PUBLIC SDL3::SDL3 PRIVATE PhysFS::PhysFS-static)

if(WIN32)
  target_sources(rdnx-platform PRIVATE
    src/common/desktop.cpp
    src/windows/platform.cpp
    src/windows/video_decoder.cpp
  )
  target_link_libraries(rdnx-platform PRIVATE d3d11 dxguid mfplat mfreadwrite mfuuid ole32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_sources(rdnx-platform PRIVATE
    src/common/desktop.cpp
    src/linux/platform.cpp
    src/common/video_unsupported.cpp
  )
elseif(ANDROID)
  target_sources(rdnx-platform PRIVATE
    src/common/mobile.cpp
    src/android/platform.cpp
    src/android/video_decoder.cpp
  )
  target_link_libraries(rdnx-platform PRIVATE mediandk)
elseif(OHOS)
  target_sources(rdnx-platform PRIVATE
    src/common/mobile.cpp
    src/harmonyos/platform.cpp
    src/harmonyos/video_decoder.cpp
  )
  target_link_libraries(rdnx-platform PRIVATE ace_napi.z native_media_avsource
    native_media_avdemuxer native_media_vdec native_media_codecbase native_media_core)
  if(HMOS_SDK_NATIVE)
    target_compile_definitions(rdnx-platform PRIVATE RDNX_HARMONY_GAME_PERFORMANCE)
    target_include_directories(rdnx-platform PRIVATE "${HMOS_SDK_NATIVE}/sysroot/usr/include")
    target_link_libraries(rdnx-platform PRIVATE
      "${HMOS_SDK_NATIVE}/sysroot/usr/lib/aarch64-linux-ohos/libgame_performance.z.so")
  endif()
endif()

cmake_path(CONVERT "${RDNX_RESOURCE_SOURCE}" TO_CMAKE_PATH_LIST RDNX_RESOURCE_SOURCE_PATH)
target_compile_definitions(rdnx-platform PRIVATE DNX_RESOURCE_SOURCE="${RDNX_RESOURCE_SOURCE_PATH}")
cmake_path(CONVERT "${RDNX_MUSIC_PACKAGES_DIR}" TO_CMAKE_PATH_LIST RDNX_MUSIC_PACKAGES_PATH)
target_compile_definitions(rdnx-platform PRIVATE DNX_MUSIC_PACKAGES_DIR="${RDNX_MUSIC_PACKAGES_PATH}")
cmake_path(CONVERT "${RDNX_THEMES_DIR}" TO_CMAKE_PATH_LIST RDNX_THEMES_PATH)
target_compile_definitions(rdnx-platform PRIVATE DNX_THEMES_DIR="${RDNX_THEMES_PATH}")
rdnx_target_defaults(rdnx-platform)
