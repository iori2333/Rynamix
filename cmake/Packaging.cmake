install(TARGETS rdnx RUNTIME DESTINATION ".")

if(WIN32)
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
  set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)
  include(InstallRequiredSystemLibraries)
endif()

set(_rdnx_rpak "${CMAKE_BINARY_DIR}/bin/resources.rpak")
install(CODE "
  if(NOT EXISTS \"${_rdnx_rpak}\")
    message(FATAL_ERROR \"Missing ${_rdnx_rpak}. Build target 'pack-assets' before installing or packaging.\")
  endif()
")
install(FILES "${_rdnx_rpak}" DESTINATION ".")

# Ensure writable bundles/ and themes/ folders exist beside the executable.
install(CODE "
  file(MAKE_DIRECTORY
    \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bundles\"
    \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/themes\")
")

if(_rdnx_version)
  string(REGEX REPLACE "^v([0-9])" "\\1" _rdnx_package_version "${_rdnx_version}")
else()
  set(_rdnx_package_version "${PROJECT_VERSION}")
endif()
if(_rdnx_package_version MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)")
  set(CPACK_PACKAGE_VERSION_MAJOR "${CMAKE_MATCH_1}")
  set(CPACK_PACKAGE_VERSION_MINOR "${CMAKE_MATCH_2}")
  set(CPACK_PACKAGE_VERSION_PATCH "${CMAKE_MATCH_3}")
endif()

set(CPACK_VERBATIM_VARIABLES YES)
set(CPACK_PACKAGE_NAME "Rynamix")
set(CPACK_PACKAGE_VENDOR "Rynamix")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Three-lane rhythm game")
set(CPACK_PACKAGE_VERSION "${_rdnx_package_version}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Rynamix")
set(CPACK_PACKAGE_EXECUTABLES "rdnx" "Rynamix")
set(CPACK_CREATE_DESKTOP_LINKS "rdnx")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)

if(WIN32)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
    set(_rdnx_win_arch "arm64")
    set(CPACK_SYSTEM_NAME "win-arm64")
  else()
    set(_rdnx_win_arch "x64")
    set(CPACK_SYSTEM_NAME "win64")
  endif()

  set(CPACK_INNOSETUP_ARCHITECTURE "${_rdnx_win_arch}")
  set(CPACK_INNOSETUP_INSTALL_ROOT "{localappdata}\\Programs")
  set(CPACK_INNOSETUP_ALLOW_CUSTOM_DIRECTORY ON)
  set(CPACK_INNOSETUP_USE_MODERN_WIZARD ON)
  set(CPACK_INNOSETUP_IGNORE_LICENSE_PAGE ON)
  set(CPACK_INNOSETUP_IGNORE_README_PAGE ON)
  set(CPACK_INNOSETUP_CREATE_UNINSTALL_LINK ON)
  set(CPACK_INNOSETUP_ICON_FILE "${PROJECT_SOURCE_DIR}/desktop/app_icon.ico")
  set(CPACK_INNOSETUP_RUN_EXECUTABLES "rdnx")
  set(CPACK_INNOSETUP_SETUP_AppId "{{6A3E7F92-2C4B-4F8A-9E1D-8B7C5D3A1F04}")
  set(CPACK_INNOSETUP_SETUP_PrivilegesRequired "lowest")
  set(CPACK_INNOSETUP_SETUP_PrivilegesRequiredOverridesAllowed "dialog")
  set(CPACK_INNOSETUP_EXTRA_SCRIPTS "${PROJECT_SOURCE_DIR}/cmake/windows/rynamix.iss")
endif()

include(CPack)
