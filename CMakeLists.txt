cmake_minimum_required(VERSION 3.16)

# Clang d Commpile Commands
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version" FLING_PROJECT_VERSION)
string(STRIP "${FLING_PROJECT_VERSION}" FLING_PROJECT_VERSION)

if(NOT FLING_PROJECT_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR
        "Ungültige Version in ${CMAKE_CURRENT_SOURCE_DIR}/version: "
        "'${FLING_PROJECT_VERSION}'. Erwartet: MAJOR.MINOR.PATCH"
    )
endif()

set(CMAKE_COLOR_MAKEFILE ON)

if (POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

if (MSVC)
  add_compile_options(/utf-8)
  add_compile_options(/arch:AVX2)
  add_compile_options(/Gy)
  add_link_options(/OPT:REF)
endif()

set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)

project("fling-lang" VERSION ${FLING_PROJECT_VERSION} LANGUAGES C CXX)

include(CTest)

# Android projects normally embed Fling through an NDK CMake target. Keep the
# Android build focused on the library and use a shared library by default.
if(ANDROID AND NOT DEFINED FLING_ANDROID_LIBRARY_ONLY)
    set(FLING_ANDROID_LIBRARY_ONLY ON)
endif()
option(FLING_ANDROID_LIBRARY_ONLY
    "Build only the Fling library for Android" OFF)

if(ANDROID AND NOT DEFINED FLING_ANDROID_SHARED)
    set(FLING_ANDROID_SHARED ON)
endif()
option(FLING_ANDROID_SHARED
    "Build libfling.so instead of a static library on Android" OFF)

if(ANDROID AND NOT DEFINED FLING_ANDROID_DISABLE_CURL)
    set(FLING_ANDROID_DISABLE_CURL ON)
endif()
option(FLING_ANDROID_DISABLE_CURL
    "Disable the native curl module on Android" OFF)

if(ANDROID AND NOT DEFINED FLING_ANDROID_DISABLE_FFI)
    set(FLING_ANDROID_DISABLE_FFI ON)
endif()
option(FLING_ANDROID_DISABLE_FFI
    "Disable the native DLL/FFI module on Android" OFF)

set(FLING_SOURCES
    cpp/frontend/ast.cpp
    cpp/frontend/lexer.cpp
    cpp/frontend/parser.cpp
    cpp/fling.cpp

    cpp/runtime/interpreter.cpp
    cpp/runtime/envirments.cpp
    cpp/runtime/eval/statements.cpp
    cpp/runtime/eval/expressions.cpp
    cpp/runtime/cxxstd/dllloader.cpp
    cpp/std/stdcpp.cpp
    cpp/std/stdmanager.cpp

    cpp/util.cpp
    cpp/fling.cpp
    cpp/fling_c.cpp
)

if(NOT FLING_ANDROID_DISABLE_FFI)
    list(APPEND FLING_SOURCES cpp/runtime/cxxstd/dllffi.cpp)
endif()

# Library erstellen
option(FLING_PACKAGING "Shared Library und .deb-Pakete bauen" OFF)
if(FLING_ANDROID_SHARED AND ANDROID)
    set(FLING_LIB_TYPE SHARED)
    set(FLING_DEP_SCOPE PRIVATE)
elseif(FLING_PACKAGING)
    set(FLING_LIB_TYPE SHARED)
    set(FLING_DEP_SCOPE PRIVATE)
else()
    set(FLING_LIB_TYPE STATIC)
    set(FLING_DEP_SCOPE PUBLIC)
endif()

add_library(fling ${FLING_LIB_TYPE}
    ${FLING_SOURCES}

    cpp/frontend/ast.hpp
    cpp/frontend/lexer.hpp
    cpp/frontend/parser.hpp
    cpp/runtime/values.hpp
    cpp/runtime/interpreter.hpp
    cpp/fling.hpp
    cpp/fling_low_level.hpp
    cpp/util.hpp
)

target_compile_definitions(fling PUBLIC
    FLING_PROJECT_VERSION="${FLING_PROJECT_VERSION}"
    $<$<CONFIG:Debug>:DEBUG_MODE>
    $<$<CONFIG:Release>:RELEASE_MODE>
)

if(FLING_ANDROID_DISABLE_CURL)
    target_compile_definitions(fling PUBLIC FLING_DISABLE_CURL)
endif()
if(FLING_ANDROID_DISABLE_FFI)
    target_compile_definitions(fling PUBLIC FLING_DISABLE_FFI)
endif()

target_include_directories(fling PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/cpp>
)

if(NOT WIN32)
    target_link_libraries(fling ${FLING_DEP_SCOPE} ${CMAKE_DL_LIBS})
endif()

if(NOT FLING_ANDROID_DISABLE_CURL)
    find_package(CURL REQUIRED)
    target_link_libraries(fling ${FLING_DEP_SCOPE} CURL::libcurl)
endif()

if(NOT FLING_ANDROID_DISABLE_FFI)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LIBFFI QUIET IMPORTED_TARGET libffi)
    endif()

    if(TARGET PkgConfig::LIBFFI)
        target_link_libraries(fling ${FLING_DEP_SCOPE} PkgConfig::LIBFFI)
    else()
        find_path(LIBFFI_INCLUDE_DIR NAMES ffi.h)
        find_library(LIBFFI_LIBRARY NAMES ffi libffi)
        if(NOT LIBFFI_INCLUDE_DIR OR NOT LIBFFI_LIBRARY)
            message(FATAL_ERROR
                "libffi is required for the Fling DLL API")
        endif()
        target_include_directories(fling ${FLING_DEP_SCOPE} ${LIBFFI_INCLUDE_DIR})
        target_link_libraries(fling ${FLING_DEP_SCOPE} ${LIBFFI_LIBRARY})
    endif()
endif()

set_target_properties(fling PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)


if(NOT FLING_ANDROID_LIBRARY_ONLY)
    # Hauptprogramm
    add_executable(fling-lang
        main.cpp
    )

target_link_libraries(fling-lang PRIVATE fling)

set_target_properties(fling-lang PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

add_executable(low-level-std-example
    examples/low_level_std.cpp
)

target_link_libraries(low-level-std-example PRIVATE fling)

set_target_properties(low-level-std-example PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

add_executable(macro-tets
    examples/macro_tets.cpp
    cpp/data/macroparser.cpp
)

target_link_libraries(macro-tets PRIVATE fling)

set_target_properties(macro-tets PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

    if(BUILD_TESTING)
    add_executable(fling-cpp-tests
        test/test_main.cpp
        test/test_parser.cpp
    )

    target_link_libraries(fling-cpp-tests PRIVATE fling)

    set_target_properties(fling-cpp-tests PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
    )

    add_test(NAME fling-cpp-tests COMMAND fling-cpp-tests)
    add_test(NAME fling-tests
        COMMAND fling-lang "${CMAKE_CURRENT_SOURCE_DIR}/test/fling_tests.fling"
    )
    endif()
endif()

if(FLING_PACKAGING AND NOT FLING_ANDROID_LIBRARY_ONLY)
    include(cmake/Packaging.cmake)
endif()
