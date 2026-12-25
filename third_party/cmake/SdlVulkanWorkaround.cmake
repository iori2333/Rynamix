# Apply renderer fixes to build-local copies of SDL.
get_target_property(sdl_target SDL3::SDL3 ALIASED_TARGET)

function(rdnx_patch_sdl_source relative output_name include_directory)
  get_target_property(sdl_sources "${sdl_target}" SOURCES)
  set(source "${CMAKE_CURRENT_SOURCE_DIR}/sdl3/${relative}")
  if(NOT source IN_LIST sdl_sources)
    return()
  endif()

  set(patches ${ARGN})
  find_package(Git REQUIRED)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${patches})
  set(patch_stage "${CMAKE_CURRENT_BINARY_DIR}/${output_name}-patch")
  set(patch_input "${patch_stage}/${relative}")
  configure_file("${source}" "${patch_input}" COPYONLY)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "GIT_CEILING_DIRECTORIES=${CMAKE_CURRENT_BINARY_DIR}"
            "${GIT_EXECUTABLE}" apply --no-index --ignore-space-change ${patches}
    WORKING_DIRECTORY "${patch_stage}"
    COMMAND_ERROR_IS_FATAL ANY
  )

  get_filename_component(filename "${relative}" NAME)
  set(patched_source "${CMAKE_CURRENT_BINARY_DIR}/${output_name}/${filename}")
  configure_file("${patch_input}" "${patched_source}" COPYONLY)
  cmake_path(GET source PARENT_PATH source_directory)
  set_property(SOURCE "${patched_source}" TARGET_DIRECTORY "${sdl_target}"
               APPEND PROPERTY INCLUDE_DIRECTORIES "${source_directory}")
  if(include_directory)
    set_property(SOURCE "${patched_source}" TARGET_DIRECTORY "${sdl_target}"
                 APPEND PROPERTY INCLUDE_DIRECTORIES "${include_directory}")
  endif()
  list(REMOVE_ITEM sdl_sources "${source}")
  list(APPEND sdl_sources "${patched_source}")
  set_property(TARGET "${sdl_target}" PROPERTY SOURCES "${sdl_sources}")
endfunction()

rdnx_patch_sdl_source("src/render/vulkan/SDL_render_vulkan.c" "sdl-vulkan"
  "${CMAKE_CURRENT_LIST_DIR}"
  "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-vulkan-vertex-buffer.patch"
  "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-vulkan-video-upload.patch"
  "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-vulkan-ohos-external-memory.patch")
rdnx_patch_sdl_source("src/render/gpu/SDL_render_gpu.c" "sdl-gpu" ""
  "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-gpu-frame-commands.patch")
rdnx_patch_sdl_source("src/video/openharmony/SDL_openharmonywindow.c" "sdl-openharmony" ""
  "${CMAKE_CURRENT_LIST_DIR}/../patches/sdl-openharmony-fullscreen.patch")
