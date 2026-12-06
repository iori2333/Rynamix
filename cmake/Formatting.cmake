set(RDNX_CLANG_FORMAT clang-format CACHE STRING "clang-format executable")
set(RDNX_FORMAT_PATTERNS)
foreach(module rdnx rdnx-*)
  foreach(directory include src unit component integration support)
    foreach(extension c cc cpp cxx h hh hpp hxx)
      list(APPEND RDNX_FORMAT_PATTERNS
        "${PROJECT_SOURCE_DIR}/packages/${module}/${directory}/*.${extension}"
      )
    endforeach()
  endforeach()
endforeach()
file(GLOB_RECURSE RDNX_FORMAT_FILES CONFIGURE_DEPENDS ${RDNX_FORMAT_PATTERNS})

add_custom_target(format
  COMMAND ${RDNX_CLANG_FORMAT} --style=file -i ${RDNX_FORMAT_FILES}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  COMMENT "Formatting packages C/C++ sources with LLVM style"
  VERBATIM
)
add_custom_target(format-check
  COMMAND ${RDNX_CLANG_FORMAT} --style=file --dry-run --Werror ${RDNX_FORMAT_FILES}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  COMMENT "Checking packages C/C++ formatting"
  VERBATIM
)
