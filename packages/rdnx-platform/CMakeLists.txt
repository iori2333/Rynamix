if(ANDROID)
  set(platform_dirs src/mobile src/android)
elseif(OHOS)
  set(platform_dirs src/mobile src/harmonyos)
elseif(WIN32)
  set(platform_dirs src/desktop src/windows)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(platform_dirs src/desktop src/linux)
else()
  message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

rdnx_library(rdnx-platform DIRECTORIES src/common ${platform_dirs})
target_include_directories(rdnx-platform PRIVATE src)
target_link_libraries(rdnx-platform PUBLIC SDL3::SDL3 PRIVATE PhysFS::PhysFS-static Threads::Threads)

if(WIN32)
  target_link_libraries(rdnx-platform PRIVATE d3d11 dxguid mfplat mfreadwrite mfuuid ole32)
elseif(ANDROID)
  target_link_libraries(rdnx-platform PRIVATE mediandk)
elseif(OHOS)
  target_link_libraries(rdnx-platform PRIVATE ace_napi.z ohinput qos
    native_vsync native_buffer native_image native_window native_media_avsource
    native_media_avdemuxer native_media_vdec native_media_codecbase
    native_media_core)
  if(HMOS_SDK_NATIVE)
    target_compile_definitions(rdnx-platform PRIVATE RDNX_HARMONY_GAME_PERFORMANCE)
    target_include_directories(rdnx-platform PRIVATE "${HMOS_SDK_NATIVE}/sysroot/usr/include")
    target_link_libraries(rdnx-platform PRIVATE
      "${HMOS_SDK_NATIVE}/sysroot/usr/lib/aarch64-linux-ohos/libgame_performance.z.so")
  endif()
endif()

foreach(key RESOURCE_SOURCE MUSIC_PACKAGES_DIR THEMES_DIR)
  cmake_path(CONVERT "${RDNX_${key}}" TO_CMAKE_PATH_LIST path)
  target_compile_definitions(rdnx-platform PRIVATE DNX_${key}="${path}")
endforeach()
