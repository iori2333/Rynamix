option(RDNX_FORMAT_CHECK "Check C/C++ formatting before building project targets" ON)
find_program(RDNX_CLANG_FORMAT NAMES clang-format NO_CMAKE_FIND_ROOT_PATH)
if(NOT RDNX_CLANG_FORMAT)
  if(RDNX_FORMAT_CHECK)
    message(FATAL_ERROR "Install clang-format, set RDNX_CLANG_FORMAT, or disable RDNX_FORMAT_CHECK")
  endif()
  return()
endif()

set(patterns)
foreach(extension c cc cpp cxx h hh hpp hxx)
  list(APPEND patterns "${PROJECT_SOURCE_DIR}/desktop/*.${extension}")
  foreach(directory include src tests)
    list(APPEND patterns "${PROJECT_SOURCE_DIR}/packages/rdnx*/${directory}/*.${extension}")
  endforeach()
endforeach()
file(GLOB_RECURSE files CONFIGURE_DEPENDS RELATIVE "${PROJECT_SOURCE_DIR}" ${patterns})

# Keep long file lists out of the Windows command line.
set(format_dir "${CMAKE_CURRENT_BINARY_DIR}/formatting")
file(MAKE_DIRECTORY "${format_dir}")
list(JOIN files "\n" manifest)
file(GENERATE OUTPUT "${format_dir}/files.txt" CONTENT "${manifest}\n")
add_custom_target(format
  COMMAND "${RDNX_CLANG_FORMAT}" --style=file -i "--files=${format_dir}/files.txt"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  VERBATIM
)

# Only successful checks get a stamp. An edit invalidates just that file.
set(stamps)
foreach(file IN LISTS files)
  set(stamp "${format_dir}/${file}.stamp")
  get_filename_component(parent "${stamp}" DIRECTORY)
  file(MAKE_DIRECTORY "${parent}")
  add_custom_command(OUTPUT "${stamp}"
    COMMAND "${RDNX_CLANG_FORMAT}" --style=file --dry-run --Werror "${file}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
    DEPENDS "${PROJECT_SOURCE_DIR}/${file}" "${PROJECT_SOURCE_DIR}/.clang-format"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "Checking format of ${file}"
    VERBATIM
  )
  list(APPEND stamps "${stamp}")
endforeach()
add_custom_target(format-check DEPENDS ${stamps})
