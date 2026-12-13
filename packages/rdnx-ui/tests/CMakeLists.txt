rdnx_test(rdnx-test-ui-visuals component/visuals.cpp rdnx-ui rdnx_ui_visuals ui smoke)
rdnx_test(rdnx-test-ui-background component/background.cpp rdnx-ui rdnx_ui_background ui smoke)
rdnx_test(rdnx-test-ui-screens component/screen_host.cpp rdnx-ui rdnx_ui_screens ui smoke)
rdnx_test(rdnx-test-ui-layout unit/layout.cpp rdnx-ui rdnx_ui_layout ui smoke)
rdnx_test(rdnx-test-ui-components component/components.cpp rdnx-ui rdnx_ui_components ui smoke)

rdnx_test(rdnx-test-ui-settings component/settings.cpp rdnx-ui rdnx_ui_settings ui smoke rdnx-font-fixture)

rdnx_test(rdnx-test-ui-selection component/selection.cpp rdnx-ui rdnx_ui_selection ui smoke rdnx-font-fixture)

rdnx_test(rdnx-test-ui-menu-pages component/menu_pages.cpp rdnx-ui rdnx_ui_menu_pages ui smoke rdnx-font-fixture)

rdnx_test(rdnx-test-ui-hud component/gameplay.cpp rdnx-ui rdnx_ui_hud ui smoke rdnx-font-fixture)

# Each translation unit sees only the normal consumer include directories.
file(GLOB_RECURSE headers CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/../include"
  "../include/dnx/ui/*.h")
foreach(header IN LISTS headers)
  string(MAKE_C_IDENTIFIER "${header}" name)
  set(probe "${CMAKE_CURRENT_BINARY_DIR}/${name}.cpp")
  file(GENERATE OUTPUT "${probe}" CONTENT "#include <${header}>\n")
  target_sources(rdnx-test-ui-layout PRIVATE "${probe}")
endforeach()
