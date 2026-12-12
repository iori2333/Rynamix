cmake_minimum_required(VERSION 3.24)
project(rynamix LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(OHOS)
  # The API 26 SDK's libc++ gates std::format and ranges algorithms behind this flag.
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fexperimental-library>)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build configuration")
endif()

set(RDNX_ASSET_DIR "${PROJECT_SOURCE_DIR}/assets/v1" CACHE PATH "Versioned runtime assets")
set(RDNX_THEMES_DIR "${PROJECT_SOURCE_DIR}/themes" CACHE STRING "Desktop gameplay theme directory")
set(RDNX_MUSIC_PACKAGES_DIR "${PROJECT_SOURCE_DIR}/bundles" CACHE STRING "Desktop external music package directory")
if(ANDROID OR OHOS)
  set(RDNX_RESOURCE_SOURCE "resources.rpak" CACHE STRING "Default runtime resource source")
else()
  set(RDNX_RESOURCE_SOURCE "${RDNX_ASSET_DIR}" CACHE STRING "Default runtime resource source")
endif()


function(rdnx_target_defaults target)
  target_compile_features(${target} PUBLIC cxx_std_23)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter)
  endif()
endfunction()

include(CTest)
add_subdirectory(third_party)
add_subdirectory(tools)
add_subdirectory(packages)
include(cmake/Formatting.cmake)
