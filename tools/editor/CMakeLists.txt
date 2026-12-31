if(BUILD_TESTING AND NOT ANDROID AND NOT OHOS)
  add_test(
    NAME rdnx_editor_mcp
    COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}" -p "test_*.py"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  )
  set_tests_properties(rdnx_editor_mcp PROPERTIES LABELS "tools;editor;smoke")
endif()
