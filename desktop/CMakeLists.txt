add_executable(rdnx main.cpp)
target_link_libraries(rdnx PRIVATE rdnx-app)
if(WIN32)
  target_sources(rdnx PRIVATE rdnx.rc)
endif()
rdnx_target_defaults(rdnx)

set(IMGUI_DIR "${PROJECT_SOURCE_DIR}/third_party/imgui")
add_library(rdnx-imgui STATIC
  "${IMGUI_DIR}/imgui.cpp"
  "${IMGUI_DIR}/imgui_draw.cpp"
  "${IMGUI_DIR}/imgui_tables.cpp"
  "${IMGUI_DIR}/imgui_widgets.cpp"
  "${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp"
  "${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp"
)
target_include_directories(rdnx-imgui SYSTEM PUBLIC
  "${IMGUI_DIR}"
  "${IMGUI_DIR}/backends"
)
target_link_libraries(rdnx-imgui PUBLIC SDL3::SDL3)
target_compile_features(rdnx-imgui PUBLIC cxx_std_23)

add_executable(rdnx-editor
  editor/main.cpp
  editor/preview.cpp
  editor/ipc.cpp
  editor/gui.cpp
)
target_link_libraries(rdnx-editor PRIVATE rdnx-editor-core rdnx-app rdnx-imgui)
if(WIN32)
  target_link_libraries(rdnx-editor PRIVATE ws2_32)
endif()
rdnx_target_defaults(rdnx-editor)
