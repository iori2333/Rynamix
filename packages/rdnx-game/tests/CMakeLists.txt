rdnx_test(rdnx-test-judgments unit/judgment.cpp rdnx-game viewer_judgments judgment smoke)
rdnx_test(rdnx-test-chart-rules unit/chart_rules.cpp rdnx-game rdnx_chart_rules judgment smoke)
rdnx_test(rdnx-test-playfield component/playfield.cpp rdnx-game rdnx_playfield render smoke)
rdnx_test(rdnx-test-game-background component/game_background.cpp rdnx-game rdnx_game_background render smoke)
rdnx_test(rdnx-test-timing unit/timing.cpp rdnx-game rdnx_timing timing smoke)
rdnx_test(rdnx-test-session unit/session.cpp rdnx-game rdnx_game_session judgment smoke)

# Compile every public header in isolation.
file(GLOB_RECURSE headers CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/../include"
  "../include/dnx/game/*.h")
foreach(header IN LISTS headers)
  string(MAKE_C_IDENTIFIER "${header}" name)
  set(probe "${CMAKE_CURRENT_BINARY_DIR}/${name}.cpp")
  file(GENERATE OUTPUT "${probe}" CONTENT "#include <${header}>\n")
  target_sources(rdnx-test-judgments PRIVATE "${probe}")
endforeach()
