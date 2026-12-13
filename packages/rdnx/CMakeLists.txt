file(GLOB_RECURSE diagnostics CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  src/diagnostics/*.cpp)
rdnx_library(rdnx-app EXCLUDE src/entry.cpp ${diagnostics})
if(RDNX_DIAGNOSTICS)
  # The public stage layout must agree across the app and its consumers.
  target_compile_definitions(rdnx-app PUBLIC "$<$<CONFIG:Debug>:RDNX_DIAGNOSTICS>")
  target_sources(rdnx-app PRIVATE "$<$<CONFIG:Debug>:${diagnostics}>")
endif()
target_include_directories(rdnx-app PRIVATE src)
target_link_libraries(rdnx-app
  PUBLIC rdnx-tasks rdnx-game rdnx-render rdnx-ui rdnx-platform nlohmann_json::nlohmann_json
  PRIVATE Threads::Threads SQLite::SQLite3 PicoSHA2::PicoSHA2
)

if(ANDROID OR OHOS)
  add_library(rdnx SHARED src/entry.cpp)
  target_link_libraries(rdnx PRIVATE rdnx-app)
  if(OHOS)
    set_target_properties(rdnx PROPERTIES OUTPUT_NAME main)
    # The SDK's shared libc++ omits the out-of-line std::format symbols.
    target_link_libraries(rdnx PRIVATE c++experimental)
  endif()
  rdnx_target_defaults(rdnx)
endif()
