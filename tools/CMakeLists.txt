add_subdirectory(assets)

option(RDNX_BUILD_BGA_TOOL "Build the offline BGA renderer" OFF)
if(RDNX_BUILD_BGA_TOOL AND NOT CMAKE_CROSSCOMPILING)
  add_subdirectory(bga)
endif()
