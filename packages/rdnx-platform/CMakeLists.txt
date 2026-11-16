add_library(rdnx-platform STATIC
  src/common.cpp
  src/pathutil.cpp
  $<$<PLATFORM_ID:Windows>:src/windows.cpp>
  $<$<PLATFORM_ID:Linux>:src/linux.cpp>
  $<$<PLATFORM_ID:Android>:src/android.cpp>
)
target_include_directories(rdnx-platform PUBLIC include)
target_link_libraries(rdnx-platform PUBLIC SDL3::SDL3)
target_compile_definitions(rdnx-platform PRIVATE DNX_ASSET_DIR="${RDNX_ASSET_DIR}")
if(ANDROID)
  target_compile_definitions(rdnx-platform PUBLIC DNX_SONGS_DIR="songs")
else()
  target_compile_definitions(rdnx-platform PUBLIC DNX_SONGS_DIR="${RDNX_ASSET_DIR}/songs")
endif()
rdnx_target_defaults(rdnx-platform)
