# Preserve the Vulkan vertex ring across command buffers until SDL fixes it.
get_target_property(sdl_target SDL3::SDL3 ALIASED_TARGET)
get_target_property(sdl_sources "${sdl_target}" SOURCES)
set(vulkan_source_dir "${CMAKE_CURRENT_SOURCE_DIR}/sdl3/src/render/vulkan")
set(vulkan_source "${vulkan_source_dir}/SDL_render_vulkan.c")
if(NOT vulkan_source IN_LIST sdl_sources)
  return()
endif()

find_package(Git REQUIRED)
set(vulkan_patch "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-vulkan-vertex-buffer.patch")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${vulkan_patch}")

set(patch_stage "${CMAKE_CURRENT_BINARY_DIR}/sdl-vulkan-patch")
set(patch_input "${patch_stage}/src/render/vulkan/SDL_render_vulkan.c")
configure_file("${vulkan_source}" "${patch_input}" COPYONLY)
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env "GIT_CEILING_DIRECTORIES=${CMAKE_CURRENT_BINARY_DIR}"
          "${GIT_EXECUTABLE}" apply --no-index --ignore-space-change "${vulkan_patch}"
  WORKING_DIRECTORY "${patch_stage}"
  COMMAND_ERROR_IS_FATAL ANY
)
file(SHA256 "${vulkan_source}" original_hash)
file(SHA256 "${patch_input}" patched_hash)
if(original_hash STREQUAL patched_hash)
  message(FATAL_ERROR "SDL Vulkan workaround did not change ${patch_input}")
endif()

set(patched_source "${CMAKE_CURRENT_BINARY_DIR}/sdl-vulkan/SDL_render_vulkan.c")
configure_file("${patch_input}" "${patched_source}" COPYONLY)
set_property(SOURCE "${patched_source}" TARGET_DIRECTORY "${sdl_target}"
             APPEND PROPERTY INCLUDE_DIRECTORIES "${vulkan_source_dir}")
list(REMOVE_ITEM sdl_sources "${vulkan_source}")
list(APPEND sdl_sources "${patched_source}")
set_property(TARGET "${sdl_target}" PROPERTY SOURCES "${sdl_sources}")
