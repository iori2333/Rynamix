if(RDNX_ASSET_TOOLS)
  add_custom_target(pack-assets
    COMMAND ${Python3_EXECUTABLE} -m tools.assets.pack
      --source "${RDNX_ASSET_DIR}"
      --output "${CMAKE_BINARY_DIR}/bin/resources.rpak"
      --core-only
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Packing the runtime resource dependency closure"
    VERBATIM
  )
endif()

if(BUILD_TESTING)
  add_test(NAME rdnx_theme_assets
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/test_theme.py")
  set_tests_properties(rdnx_theme_assets PROPERTIES LABELS "tools;component;themes;smoke" TIMEOUT 30)

  add_test(NAME rdnx_asset_pack
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/test_pack.py")
  set_tests_properties(rdnx_asset_pack PROPERTIES LABELS "tools;component;resources;smoke" TIMEOUT 15)

  add_test(NAME rdnx_json_schemas
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/test_schemas.py")
  set_tests_properties(rdnx_json_schemas PROPERTIES LABELS "tools;component;resources;smoke" TIMEOUT 15)
endif()
