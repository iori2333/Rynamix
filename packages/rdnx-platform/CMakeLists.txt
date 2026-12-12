add_library(rdnx-platform STATIC
  src/common.cpp
  src/pathutil.cpp
  src/resources.cpp
  $<$<PLATFORM_ID:Windows>:src/windows.cpp>
  $<$<PLATFORM_ID:Linux>:src/linux.cpp>
  $<$<PLATFORM_ID:Android>:src/android.cpp>
  $<$<PLATFORM_ID:OHOS>:src/harmonyos.cpp>
)
if(WIN32)
  target_sources(rdnx-platform PRIVATE src/video_windows.cpp)
  target_link_libraries(rdnx-platform PRIVATE d3d11 dxguid mfplat mfreadwrite mfuuid ole32)
elseif(ANDROID)
  target_sources(rdnx-platform PRIVATE src/video_android.cpp)
  target_link_libraries(rdnx-platform PRIVATE mediandk)
elseif(OHOS)
  target_sources(rdnx-platform PRIVATE src/video_harmonyos.cpp)
  target_link_libraries(rdnx-platform PRIVATE native_media_avsource native_media_avdemuxer
    native_media_vdec native_media_codecbase native_media_core)
else()
  target_sources(rdnx-platform PRIVATE src/video_unsupported.cpp)
endif()
target_include_directories(rdnx-platform PUBLIC include)
target_link_libraries(rdnx-platform PUBLIC SDL3::SDL3 PRIVATE PhysFS::PhysFS-static)
if(OHOS)
  target_link_libraries(rdnx-platform PRIVATE ace_napi.z)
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
