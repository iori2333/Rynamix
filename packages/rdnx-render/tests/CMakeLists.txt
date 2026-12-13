rdnx_test(rdnx-test-font component/font.cpp rdnx-render rdnx_render_font render smoke rdnx-font-fixture)
rdnx_test(rdnx-test-frame-pacer unit/frame_pacer.cpp rdnx-render rdnx_frame_pacer timing smoke)
target_include_directories(rdnx-test-frame-pacer PRIVATE "$<TARGET_PROPERTY:rdnx-render,SOURCE_DIR>/src")
rdnx_test(rdnx-test-video-player component/video_player.cpp rdnx-render rdnx_video_player render smoke)
rdnx_test(rdnx-test-animation unit/animation.cpp rdnx-render rdnx_animation animation smoke)
rdnx_test(rdnx-test-render-audio component/audio.cpp rdnx-render rdnx_render_audio audio smoke)
rdnx_test(rdnx-test-layered-clip component/layered_clip.cpp rdnx-render rdnx_layered_clip animation smoke)
rdnx_test(rdnx-test-viewport unit/viewport.cpp rdnx-render rdnx_render_viewport render smoke)
rdnx_test(rdnx-test-canvas component/canvas.cpp rdnx-render rdnx_render_canvas render smoke)

rdnx_test(rdnx-test-sdl3-state backend/sdl3/state.cpp rdnx-render rdnx_sdl3_state render smoke SDL3::SDL3)
target_include_directories(rdnx-test-sdl3-state PRIVATE "$<TARGET_PROPERTY:rdnx-render,SOURCE_DIR>/src")

rdnx_check_headers(rdnx-test-viewport)
