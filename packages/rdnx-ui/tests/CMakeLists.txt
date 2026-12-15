rdnx_test(rdnx-test-ui-visuals component/visuals.cpp rdnx-ui rdnx_ui_visuals ui smoke)
rdnx_test(rdnx-test-ui-background component/background.cpp rdnx-ui rdnx_ui_background ui smoke)
rdnx_test(rdnx-test-ui-screens component/screen_host.cpp rdnx-ui rdnx_ui_screens ui smoke rdnx-font-fixture)
rdnx_test(rdnx-test-ui-layout unit/layout.cpp rdnx-ui rdnx_ui_layout ui smoke)
rdnx_test(rdnx-test-ui-components component/components.cpp rdnx-ui rdnx_ui_components ui smoke)

rdnx_test(rdnx-test-ui-settings component/settings.cpp rdnx-ui rdnx_ui_settings ui smoke rdnx-font-fixture)

rdnx_test(rdnx-test-ui-selection component/selection.cpp rdnx-ui rdnx_ui_selection ui smoke rdnx-font-fixture)

rdnx_test(rdnx-test-ui-menu-pages component/menu_pages.cpp rdnx-ui rdnx_ui_menu_pages ui smoke rdnx-font-fixture)

rdnx_test(rdnx-test-ui-hud component/gameplay.cpp rdnx-ui rdnx_ui_hud ui smoke rdnx-font-fixture)

rdnx_check_headers(rdnx-test-ui-layout)
