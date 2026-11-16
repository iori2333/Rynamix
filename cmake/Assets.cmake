option(RDNX_ASSET_TOOLS "Enable resource packaging tools" ON)
if(RDNX_ASSET_TOOLS OR BUILD_TESTING)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
endif()
if(RDNX_ASSET_TOOLS)
  set(RDNX_PACK_SONGS "" CACHE STRING "Explicit song IDs to package; empty uses RDNX_BUILTIN_PACKAGES")
  set(RDNX_BUILTIN_PACKAGES "dynamix;dynamix.wave-test;dynamix.extra" CACHE STRING "Music packages included in the built-in archive")
  set(RDNX_PACK_SELECTION --core-only)
  if(RDNX_BUILTIN_PACKAGES)
    set(RDNX_PACK_SELECTION)
    foreach(package IN LISTS RDNX_BUILTIN_PACKAGES)
      list(APPEND RDNX_PACK_SELECTION --package "${package}")
    endforeach()
  endif()
  if(RDNX_PACK_SONGS)
    set(RDNX_PACK_SELECTION)
    foreach(song IN LISTS RDNX_PACK_SONGS)
      list(APPEND RDNX_PACK_SELECTION --song "${song}")
    endforeach()
  endif()
  add_custom_target(pack-assets
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/assets/pack.py"
      --source "${RDNX_ASSET_DIR}"
      --output "${CMAKE_BINARY_DIR}/bin/resources.rpak"
      ${RDNX_PACK_SELECTION}
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Packing the runtime resource dependency closure"
    VERBATIM
  )
endif()
