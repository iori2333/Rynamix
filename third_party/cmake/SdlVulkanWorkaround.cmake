# Apply renderer fixes to build-local copies of SDL.
get_target_property(sdl_target SDL3::SDL3 ALIASED_TARGET)

function(rdnx_patch_sdl_renderer backend)
  get_target_property(sdl_sources "${sdl_target}" SOURCES)
  set(relative "src/render/${backend}/SDL_render_${backend}.c")
  set(source "${CMAKE_CURRENT_SOURCE_DIR}/sdl3/${relative}")
  if(NOT source IN_LIST sdl_sources)
    return()
  endif()

  find_package(Git REQUIRED)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${ARGN})
  set(patch_stage "${CMAKE_CURRENT_BINARY_DIR}/sdl-${backend}-patch")
  set(patch_input "${patch_stage}/${relative}")
  configure_file("${source}" "${patch_input}" COPYONLY)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "GIT_CEILING_DIRECTORIES=${CMAKE_CURRENT_BINARY_DIR}"
            "${GIT_EXECUTABLE}" apply --no-index --ignore-space-change ${ARGN}
    WORKING_DIRECTORY "${patch_stage}"
    COMMAND_ERROR_IS_FATAL ANY
  )

  set(patched_source "${CMAKE_CURRENT_BINARY_DIR}/sdl-${backend}/SDL_render_${backend}.c")
  configure_file("${patch_input}" "${patched_source}" COPYONLY)
  cmake_path(GET source PARENT_PATH source_directory)
  set_property(SOURCE "${patched_source}" TARGET_DIRECTORY "${sdl_target}"
               APPEND PROPERTY INCLUDE_DIRECTORIES "${source_directory}")
  if(backend STREQUAL "vulkan")
    set_property(SOURCE "${patched_source}" TARGET_DIRECTORY "${sdl_target}"
                 APPEND PROPERTY INCLUDE_DIRECTORIES
                   "${CMAKE_CURRENT_FUNCTION_LIST_DIR}"
                   "${PROJECT_SOURCE_DIR}/packages/rdnx-render/backend/sdl3/include")
  endif()
  list(REMOVE_ITEM sdl_sources "${source}")
  list(APPEND sdl_sources "${patched_source}")
  set_property(TARGET "${sdl_target}" PROPERTY SOURCES "${sdl_sources}")
endfunction()

rdnx_patch_sdl_renderer(vulkan
  "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-vulkan-vertex-buffer.patch"
  "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-vulkan-video-upload.patch")
rdnx_patch_sdl_renderer(gpu "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-gpu-frame-commands.patch")
