# .deb- und .rpm-Pakete: Interpreter, Shared Library, Dev-Paket
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# C-API (cpp/fling.h) mit in die Library
target_sources(fling PRIVATE cpp/fling_c.cpp)

set(FLING_ABI "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
set_target_properties(fling PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION ${FLING_ABI})
set_target_properties(fling-lang PROPERTIES OUTPUT_NAME fling)

install(TARGETS fling-lang RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT runtime)
install(TARGETS fling EXPORT flingTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT lib NAMELINK_COMPONENT dev
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/fling)
install(DIRECTORY cpp/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/fling COMPONENT dev
    FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h"
    PATTERN "wasm" EXCLUDE PATTERN "rustffi" EXCLUDE PATTERN "data" EXCLUDE)

set(FLING_CMAKE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/fling)
install(EXPORT flingTargets NAMESPACE fling:: FILE flingConfig.cmake
    DESTINATION ${FLING_CMAKE_DIR} COMPONENT dev)
write_basic_package_version_file(flingConfigVersion.cmake
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/flingConfigVersion.cmake
    DESTINATION ${FLING_CMAKE_DIR} COMPONENT dev)

set(FLING_PKG_runtime fling-lang)
set(FLING_PKG_lib libfling${FLING_ABI})
set(FLING_PKG_dev libfling-dev)
foreach(comp runtime lib dev)
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/${FLING_PKG_${comp}}
        RENAME copyright COMPONENT ${comp})
endforeach()

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_PACKAGE_CONTACT "shadowdara <shadowdara@users.noreply.github.com>")
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_ALL runtime lib dev)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_ENABLE_COMPONENT_DEPENDS ON)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_GENERATE_SHLIBS ON)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS ${CMAKE_CURRENT_BINARY_DIR})
set(CPACK_STRIP_FILES ON)

set(CPACK_DEBIAN_RUNTIME_PACKAGE_NAME fling-lang)
set(CPACK_DEBIAN_RUNTIME_DESCRIPTION "Fling scripting language interpreter")
set(CPACK_DEBIAN_LIB_PACKAGE_NAME libfling${FLING_ABI})
set(CPACK_DEBIAN_LIB_DESCRIPTION "Fling shared library")
set(CPACK_DEBIAN_DEV_PACKAGE_NAME libfling-dev)
set(CPACK_DEBIAN_DEV_DESCRIPTION "Fling development files")
set(CPACK_DEBIAN_DEV_PACKAGE_DEPENDS "libcurl4-openssl-dev")

# RPM (cpack -G RPM)
set(CPACK_RPM_COMPONENT_INSTALL ON)
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "Apache-2.0")
set(CPACK_RPM_RUNTIME_PACKAGE_NAME fling-lang)
set(CPACK_RPM_RUNTIME_PACKAGE_SUMMARY "Fling scripting language interpreter")
set(CPACK_RPM_RUNTIME_PACKAGE_REQUIRES "libfling = ${PROJECT_VERSION}")
set(CPACK_RPM_LIB_PACKAGE_NAME libfling)
set(CPACK_RPM_LIB_PACKAGE_SUMMARY "Fling shared library")
set(CPACK_RPM_DEV_PACKAGE_NAME libfling-devel)
set(CPACK_RPM_DEV_PACKAGE_SUMMARY "Fling development files")
set(CPACK_RPM_DEV_PACKAGE_REQUIRES "libfling = ${PROJECT_VERSION}, libcurl-devel")
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/lib64/cmake /usr/lib/cmake /usr/lib/x86_64-linux-gnu /usr/lib/x86_64-linux-gnu/cmake)

include(CPack)
include(CPackComponent)
cpack_add_component(lib)
cpack_add_component(runtime DEPENDS lib)
cpack_add_component(dev DEPENDS lib)
