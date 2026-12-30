# Putty_Network CMake integration: PCRE2, highlight engine, tests, and CPack.

include(GNUInstallDirs)

# Locate system libpcre2-8 first (ideal for Linux .deb/.rpm shlibdeps), and
# fall back to fetching official PCRE2 sources on Windows or minimal hosts.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(PCRE2 QUIET libpcre2-8)
endif()

if(PCRE2_FOUND)
  add_library(putty_network_pcre2 INTERFACE)
  target_include_directories(putty_network_pcre2 INTERFACE ${PCRE2_INCLUDE_DIRS})
  target_link_directories(putty_network_pcre2 INTERFACE ${PCRE2_LIBRARY_DIRS})
  target_link_libraries(putty_network_pcre2 INTERFACE ${PCRE2_LIBRARIES})
  target_compile_options(putty_network_pcre2 INTERFACE ${PCRE2_CFLAGS_OTHER})
else()
  include(FetchContent)
  set(PCRE2_BUILD_PCRE2_8 ON CACHE BOOL "" FORCE)
  set(PCRE2_BUILD_PCRE2_16 OFF CACHE BOOL "" FORCE)
  set(PCRE2_BUILD_PCRE2_32 OFF CACHE BOOL "" FORCE)
  set(PCRE2_BUILD_PCRE2GREP OFF CACHE BOOL "" FORCE)
  set(PCRE2_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64|aarch64|ARM64")
    set(PCRE2_SUPPORT_JIT ON CACHE BOOL "" FORCE)
  endif()
  FetchContent_Declare(
    pcre2
    URL https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.44/pcre2-10.44.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(pcre2)

  add_library(putty_network_pcre2 INTERFACE)
  target_include_directories(putty_network_pcre2 INTERFACE
    ${pcre2_SOURCE_DIR}/src ${pcre2_BINARY_DIR})
  target_link_libraries(putty_network_pcre2 INTERFACE pcre2-8-static)
  target_compile_definitions(putty_network_pcre2 INTERFACE PCRE2_STATIC)
endif()

add_library(highlight STATIC
  highlight/highlight.c)
target_include_directories(highlight PUBLIC
  ${CMAKE_SOURCE_DIR}/highlight
  ${CMAKE_SOURCE_DIR}
  ${GENERATED_SOURCES_DIR})
target_compile_definitions(highlight PRIVATE PCRE2_CODE_UNIT_WIDTH=8)
if(NOT WIN32)
  target_compile_definitions(highlight PRIVATE
    PUTTY_NETWORK_PROFILES_DIR="${CMAKE_INSTALL_FULL_DATADIR}/putty-network/profiles")
endif()
target_link_libraries(highlight PUBLIC putty_network_pcre2)

target_include_directories(guiterminal PRIVATE ${CMAKE_SOURCE_DIR}/highlight)
target_link_libraries(guiterminal highlight)

# Unit test runner (also supports --dump <profile> for preview rendering).
enable_testing()
add_executable(test_highlight test/test_highlight.c)
target_link_libraries(test_highlight highlight)
add_test(NAME test_highlight COMMAND test_highlight)
set_tests_properties(test_highlight PROPERTIES
  ENVIRONMENT "PUTTY_NETWORK_PROFILES=${CMAKE_SOURCE_DIR}/profiles")

# Install external highlight profiles and Linux desktop integration.
file(GLOB PUTTY_NETWORK_PROFILE_FILES "${CMAKE_SOURCE_DIR}/profiles/*.conf")
if(WIN32)
  install(FILES ${PUTTY_NETWORK_PROFILE_FILES}
    DESTINATION profiles
    COMPONENT putty_network)
  install(FILES "${CMAKE_SOURCE_DIR}/README.md" "${CMAKE_SOURCE_DIR}/LICENCE"
    DESTINATION .
    COMPONENT putty_network)
  foreach(_pn_target putty puttytel plink pscp psftp pageant puttygen pterm)
    if(TARGET ${_pn_target})
      install(TARGETS ${_pn_target}
        RUNTIME DESTINATION .
        COMPONENT putty_network)
    endif()
  endforeach()
else()
  install(FILES ${PUTTY_NETWORK_PROFILE_FILES}
    DESTINATION ${CMAKE_INSTALL_DATADIR}/putty-network/profiles)
  install(FILES "${CMAKE_SOURCE_DIR}/packaging/putty-network.desktop"
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
endif()

# CPack configuration for DEB, RPM, and portable Windows ZIP packages.
file(STRINGS "${CMAKE_SOURCE_DIR}/LATEST.VER" _pn_upstream_ver LIMIT_COUNT 1)
string(STRIP "${_pn_upstream_ver}" _pn_upstream_ver)
if(NOT _pn_upstream_ver)
  set(_pn_upstream_ver "0.85")
endif()
set(PUTTY_NETWORK_VERSION "" CACHE STRING "Override Putty_Network package version")
if(PUTTY_NETWORK_VERSION)
  set(_pn_pkg_ver "${PUTTY_NETWORK_VERSION}")
else()
  set(_pn_pkg_ver "${_pn_upstream_ver}.0")
endif()
set(CPACK_PACKAGE_NAME "putty-network")
set(CPACK_PACKAGE_VERSION "${_pn_pkg_ver}")
set(CPACK_PACKAGE_VENDOR "Istomin Cyril")
set(CPACK_PACKAGE_CONTACT "https://github.com/WhiteCyril/Putty_Network/issues")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
  "PuTTY with network syntax highlighting for Cisco, Huawei, Eltex, Juniper, Yadro, and SNR")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENCE")

set(CPACK_DEBIAN_PACKAGE_SECTION "net")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Internet")
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
set(CPACK_RPM_PACKAGE_DESCRIPTION
  "Putty_Network is a PuTTY 0.85 build with external PCRE2 syntax highlighting profiles for Cisco, Huawei, Eltex, Juniper, Yadro, and SNR network devices.")
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
  /usr/share/applications
  /usr/share/man
  /usr/share/man/man1)

if(WIN32)
  set(CPACK_GENERATOR "ZIP")
  set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
endif()

include(CPack)
