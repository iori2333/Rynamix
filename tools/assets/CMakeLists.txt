if(BUILD_TESTING)
  add_test(NAME rdnx_theme_assets
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/test_theme.py")
  set_tests_properties(rdnx_theme_assets PROPERTIES LABELS "tools;component;themes;smoke" TIMEOUT 30)
endif()
