cmake_minimum_required(VERSION 3.24)
project(rynamix_harmonyos LANGUAGES C CXX)

set(RDNX_ASSET_TOOLS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../../../../" rynamix)
