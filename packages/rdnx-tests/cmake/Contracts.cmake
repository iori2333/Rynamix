# Each registered case owns one failure contract. Layer and gate are separate:
# unit = synthetic rules, component = adapter/resource contracts,
# integration = application state crossing real subsystems.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test-catalog.tsv"
  "name\tlayer\tdomain\tgate\tcontract\n")

function(rdnx_case name command layer domain gate contract)
  if(NOT layer MATCHES "^(unit|component|integration)$" OR
     NOT gate MATCHES "^(smoke|full)$" OR NOT domain OR NOT contract)
    message(FATAL_ERROR "${name}: explicit layer, domain, gate and contract required")
  endif()
  get_property(contracts GLOBAL PROPERTY RDNX_TEST_CONTRACTS)
  if(contract IN_LIST contracts)
    message(FATAL_ERROR "${name}: duplicate failure contract '${contract}'")
  endif()
  set_property(GLOBAL APPEND PROPERTY RDNX_TEST_CONTRACTS "${contract}")
  add_test(NAME ${name} COMMAND ${command} ${ARGN})
  if(layer STREQUAL "integration")
    set(timeout 60)
  else()
    set(timeout 15)
  endif()
  set_tests_properties(${name} PROPERTIES
    LABELS "${layer};${domain};${gate}"
    TIMEOUT ${timeout}
  )
  if(NOT layer STREQUAL "unit")
    set_tests_properties(${name} PROPERTIES
      ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  endif()
  file(APPEND "${CMAKE_CURRENT_BINARY_DIR}/test-catalog.tsv"
    "${name}\t${layer}\t${domain}\t${gate}\t${contract}\n")
endfunction()

function(rdnx_executable target source library layer)
  if(NOT source MATCHES "^${layer}/")
    message(FATAL_ERROR "${target}: source '${source}' must live in ${layer}/")
  endif()
  if(layer STREQUAL "unit")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
      "${CMAKE_CURRENT_SOURCE_DIR}/${source}")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/${source}" implementation)
    if(implementation MATCHES "SDL_|gameAssets|runFor\\(|dnx/(app|audio|render|resources)[.]h|std::this_thread|test::(waitUntil|waitFor|TempDirectory|AppFixture)|\"(app|wait|fixtures|runtime|render)[.]h\"")
      message(FATAL_ERROR "${target}: unit contracts cannot start SDL, load assets or wait")
    endif()
  endif()
  add_executable(${target} ${source} support/main.cpp)
  target_include_directories(${target} PRIVATE support "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(${target} PRIVATE ${library})
  target_compile_definitions(${target} PRIVATE RDNX_TEST_NAME="${target}")
  if(NOT layer STREQUAL "unit")
    target_compile_definitions(${target} PRIVATE RDNX_TEST_PLATFORM=1)
  endif()
  rdnx_target_defaults(${target})
endfunction()

function(rdnx_native target source library name layer domain gate contract)
  rdnx_executable(${target} ${source} ${library} ${layer})
  rdnx_case(${name} ${target} ${layer} ${domain} ${gate} ${contract})
endfunction()
