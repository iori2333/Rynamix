set(RDNX_VERSION "" CACHE STRING "Override displayed application version string")

if(RDNX_VERSION)
  set(_rdnx_version "${RDNX_VERSION}")
else()
  set(_rdnx_version "dev")
  find_package(Git QUIET)
  if(GIT_FOUND)
    execute_process(
      COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" rev-parse --is-inside-work-tree
      OUTPUT_VARIABLE _rdnx_in_git
      OUTPUT_STRIP_TRAILING_WHITESPACE
      ERROR_QUIET
      RESULT_VARIABLE _rdnx_in_git_result
    )
    if(_rdnx_in_git_result EQUAL 0 AND _rdnx_in_git STREQUAL "true")
      execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" describe --tags --exact-match
        OUTPUT_VARIABLE _rdnx_git_tag
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE _rdnx_git_tag_result
      )
      if(_rdnx_git_tag_result EQUAL 0 AND _rdnx_git_tag)
        set(_rdnx_version "${_rdnx_git_tag}")
      else()
        execute_process(
          COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" rev-parse --short HEAD
          OUTPUT_VARIABLE _rdnx_git_hash
          OUTPUT_STRIP_TRAILING_WHITESPACE
          ERROR_QUIET
          RESULT_VARIABLE _rdnx_git_hash_result
        )
        if(_rdnx_git_hash_result EQUAL 0 AND _rdnx_git_hash)
          set(_rdnx_version "${_rdnx_git_hash}")
        endif()
      endif()

      if(NOT _rdnx_version STREQUAL "dev")
        execute_process(
          COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" status --porcelain --untracked-files=no
          OUTPUT_VARIABLE _rdnx_git_status
          OUTPUT_STRIP_TRAILING_WHITESPACE
          ERROR_QUIET
          RESULT_VARIABLE _rdnx_git_status_result
        )
        if(_rdnx_git_status_result EQUAL 0 AND NOT _rdnx_git_status STREQUAL "")
          set(_rdnx_version "${_rdnx_version}-dev")
        endif()
      endif()

      set(_rdnx_git_refs HEAD packed-refs)
      execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" symbolic-ref -q HEAD
        OUTPUT_VARIABLE _rdnx_git_symref
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE _rdnx_git_symref_result
      )
      if(_rdnx_git_symref_result EQUAL 0 AND _rdnx_git_symref)
        list(APPEND _rdnx_git_refs "${_rdnx_git_symref}")
      endif()

      foreach(_rdnx_ref IN LISTS _rdnx_git_refs)
        execute_process(
          COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" rev-parse --git-path "${_rdnx_ref}"
          OUTPUT_VARIABLE _rdnx_ref_path
          OUTPUT_STRIP_TRAILING_WHITESPACE
          ERROR_QUIET
          RESULT_VARIABLE _rdnx_ref_result
        )
        if(_rdnx_ref_result EQUAL 0 AND _rdnx_ref_path)
          if(NOT IS_ABSOLUTE "${_rdnx_ref_path}")
            set(_rdnx_ref_path "${CMAKE_CURRENT_SOURCE_DIR}/${_rdnx_ref_path}")
          endif()
          if(EXISTS "${_rdnx_ref_path}")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_rdnx_ref_path}")
          endif()
        endif()
      endforeach()
    endif()
  endif()
endif()

message(STATUS "Rynamix version: ${_rdnx_version}")
add_compile_definitions(RDNX_VERSION="${_rdnx_version}")
