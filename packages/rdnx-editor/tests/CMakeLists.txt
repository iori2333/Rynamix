rdnx_test(rdnx-test-editor-document unit/document.cpp rdnx-editor-core rdnx_editor_document editor smoke)
rdnx_test(rdnx-test-editor-audio-analysis unit/audio_analysis.cpp rdnx-editor-core rdnx_editor_audio_analysis editor smoke)

get_target_property(editor_app_archive rdnx-app-fixtures RDNX_FIXTURE_ARCHIVE)
add_executable(rdnx-test-editor-preview
  component/preview.cpp
  "${PROJECT_SOURCE_DIR}/desktop/editor/preview.cpp"
)
target_include_directories(rdnx-test-editor-preview PRIVATE "${PROJECT_SOURCE_DIR}/desktop/editor")
target_link_libraries(rdnx-test-editor-preview PRIVATE rdnx-editor-core rdnx-app rdnx-tests)
target_compile_definitions(rdnx-test-editor-preview PRIVATE
  "DNX_TEST_ARCHIVE=\"${editor_app_archive}\""
)
add_dependencies(rdnx-test-editor-preview rdnx-app-fixtures)
rdnx_target_defaults(rdnx-test-editor-preview)
add_test(NAME rdnx_editor_preview COMMAND rdnx-test-editor-preview)
set_tests_properties(rdnx_editor_preview PROPERTIES LABELS "component;rdnx-editor;editor;render;audio;smoke")

add_executable(rdnx-test-editor-ipc
  component/ipc.cpp
  "${PROJECT_SOURCE_DIR}/desktop/editor/ipc.cpp"
)
target_include_directories(rdnx-test-editor-ipc PRIVATE "${PROJECT_SOURCE_DIR}/desktop/editor")
target_link_libraries(rdnx-test-editor-ipc PRIVATE rdnx-editor-core rdnx-tests)
if(WIN32)
  target_link_libraries(rdnx-test-editor-ipc PRIVATE ws2_32)
endif()
rdnx_target_defaults(rdnx-test-editor-ipc)
add_test(NAME rdnx_editor_ipc COMMAND rdnx-test-editor-ipc)
set_tests_properties(rdnx_editor_ipc PROPERTIES LABELS "component;rdnx-editor;editor;smoke")

add_executable(rdnx-test-editor-gui
  component/gui.cpp
  "${PROJECT_SOURCE_DIR}/desktop/editor/gui.cpp"
  "${PROJECT_SOURCE_DIR}/desktop/editor/ipc.cpp"
  "${PROJECT_SOURCE_DIR}/desktop/editor/preview.cpp"
)
target_include_directories(rdnx-test-editor-gui PRIVATE "${PROJECT_SOURCE_DIR}/desktop/editor")
target_link_libraries(rdnx-test-editor-gui PRIVATE rdnx-editor-core rdnx-app rdnx-imgui rdnx-tests)
if(WIN32)
  target_link_libraries(rdnx-test-editor-gui PRIVATE ws2_32)
endif()
target_compile_definitions(rdnx-test-editor-gui PRIVATE
  "DNX_TEST_ARCHIVE=\"${editor_app_archive}\""
)
add_dependencies(rdnx-test-editor-gui rdnx-app-fixtures)
rdnx_target_defaults(rdnx-test-editor-gui)
add_test(NAME rdnx_editor_gui COMMAND rdnx-test-editor-gui)
set_tests_properties(rdnx_editor_gui PROPERTIES LABELS "component;rdnx-editor;editor;render;smoke")
