rdnx_test(rdnx-test-animation unit/animation.cpp rdnx-render rdnx_animation animation smoke)
rdnx_test(rdnx-test-render-audio component/audio.cpp rdnx-render rdnx_render_audio audio smoke)
rdnx_test(rdnx-test-layered-clip component/layered_clip.cpp rdnx-render rdnx_layered_clip animation smoke)
rdnx_test(rdnx-test-viewport unit/viewport.cpp rdnx-render rdnx_render_viewport render smoke)
rdnx_test(rdnx-test-canvas component/canvas.cpp rdnx-render rdnx_render_canvas render smoke rdnx-render-sdl3)

file(GLOB headers CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/../include"
  "../include/dnx/render/*.h")
foreach(header IN LISTS headers)
  string(MAKE_C_IDENTIFIER "${header}" name)
  set(probe "${CMAKE_CURRENT_BINARY_DIR}/${name}.cpp")
  file(GENERATE OUTPUT "${probe}" CONTENT "#include <${header}>\n")
  target_sources(rdnx-test-viewport PRIVATE "${probe}")
endforeach()
