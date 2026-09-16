# Copyright (c) 2026 MQSS Maintainers
# All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# EXPORT_NAME (not the real target name, mqss_submitter) is what the NAMESPACE
# below prefixes, so the installed, imported target is mqss::submitter -- the
# same name docs/usage.md already uses for this library, and the same one the
# in-tree ALIAS in src/CMakeLists.txt exposes.
set_target_properties(mqss_submitter PROPERTIES EXPORT_NAME submitter)

install(
  TARGETS mqss_submitter
  EXPORT mqss-submitterTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Only include/ -- never src/internal/, never a QDMI header -- matches the
# public/internal header split described in CLAUDE.md.
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(
  EXPORT mqss-submitterTargets
  FILE mqss-submitterTargets.cmake
  NAMESPACE mqss::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mqss-submitter)

configure_package_config_file(
  ${PROJECT_SOURCE_DIR}/cmake/mqss-submitterConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/mqss-submitterConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mqss-submitter)

write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/mqss-submitterConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/mqss-submitterConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/mqss-submitterConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mqss-submitter)
