add_library(rdnx-platform STATIC
  src/common.cpp
  src/pathutil.cpp
  src/resources.cpp
  $<$<PLATFORM_ID:Windows>:src/windows.cpp>
  $<$<PLATFORM_ID:Linux>:src/linux.cpp>
  $<$<PLATFORM_ID:Android>:src/android.cpp>
)
target_include_directories(rdnx-platform PUBLIC include)
target_link_libraries(rdnx-platform PUBLIC SDL3::SDL3 PRIVATE PhysFS::PhysFS-static)
cmake_path(CONVERT "${RDNX_RESOURCE_SOURCE}" TO_CMAKE_PATH_LIST RDNX_RESOURCE_SOURCE_PATH)
target_compile_definitions(rdnx-platform PRIVATE DNX_RESOURCE_SOURCE="${RDNX_RESOURCE_SOURCE_PATH}")
cmake_path(CONVERT "${RDNX_MUSIC_PACKAGES_DIR}" TO_CMAKE_PATH_LIST RDNX_MUSIC_PACKAGES_PATH)
target_compile_definitions(rdnx-platform PRIVATE DNX_MUSIC_PACKAGES_DIR="${RDNX_MUSIC_PACKAGES_PATH}")
rdnx_target_defaults(rdnx-platform)
