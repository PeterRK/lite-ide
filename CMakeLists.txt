cmake_minimum_required(VERSION 3.21)

if(CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "macOS target architecture")
endif()

project(LiteIDE VERSION 1.0.0 LANGUAGES C CXX)

set(LITEIDE_RELEASE_TAG "" CACHE STRING "Git tag for a release build")
set(LITEIDE_VERSION "${PROJECT_VERSION}-dev")
set(LITEIDE_BUNDLE_VERSION "${PROJECT_VERSION}")
if(LITEIDE_RELEASE_TAG MATCHES "^v(([0-9]+\\.[0-9]+\\.[0-9]+)(-[0-9A-Za-z.-]+)?(\\+[0-9A-Za-z.-]+)?)$")
    set(LITEIDE_VERSION "${CMAKE_MATCH_1}")
    set(LITEIDE_BUNDLE_VERSION "${CMAKE_MATCH_2}")
endif()

if(WIN32)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" OR NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
        message(FATAL_ERROR "LiteIDE requires the x64 MSVC toolchain on Windows.")
    endif()
    enable_language(RC)
endif()
if(APPLE)
    if(NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        message(FATAL_ERROR "LiteIDE requires the arm64 toolchain on macOS.")
    endif()
    enable_language(OBJCXX)
endif()

get_property(multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(multi_config)
    set(build_output "${CMAKE_BINARY_DIR}/$<CONFIG>")
else()
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    endif()
    set(build_output "${CMAKE_BINARY_DIR}")
endif()

find_package(Qt6 6 REQUIRED
    COMPONENTS Widgets PrintSupport Network Xml
    OPTIONAL_COMPONENTS SvgWidgets)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 17)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)

set(ide_src "${CMAKE_CURRENT_SOURCE_DIR}/liteide/src")
set(ide_output "${build_output}/ide")
set(ide_bin "${ide_output}/bin")
if(APPLE)
    set(ide_lib "${ide_bin}/LiteIDE.app/Contents/MacOS")
    set(ide_plugins "${ide_bin}/LiteIDE.app/Contents/PlugIns")
else()
    set(ide_lib "${ide_output}/lib/liteide")
    set(ide_plugins "${ide_lib}/plugins")
endif()

add_library(liteide_qt INTERFACE)
target_link_libraries(liteide_qt INTERFACE Qt6::Widgets)
target_include_directories(liteide_qt INTERFACE
    "${ide_src}/api" "${ide_src}/api/liteapi" "${ide_src}/utils" "${ide_src}/3rdparty")
target_compile_definitions(liteide_qt INTERFACE
    IDE_LIBRARY_BASENAME="lib" QT_NO_CAST_TO_ASCII)
if(APPLE)
    # Qt 6.10.2 uses __yield before including its ARM declaration.
    target_compile_options(liteide_qt INTERFACE
        "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:SHELL:-include arm_acle.h>")
else()
    target_compile_definitions(liteide_qt INTERFACE
        QT_USE_FAST_OPERATOR_PLUS QT_USE_FAST_CONCATENATION)
endif()
if(MSVC)
    target_compile_options(liteide_qt INTERFACE "$<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>")
    target_compile_definitions(liteide_qt INTERFACE _CRT_SECURE_NO_WARNINGS)
endif()

function(liteide_library target kind)
    add_library(${target} ${kind} ${ARGN})
    target_link_libraries(${target} PRIVATE liteide_qt)
    set_target_properties(${target} PROPERTIES
        CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT kind STREQUAL "STATIC")
        target_link_options(${target} PRIVATE "LINKER:--no-undefined")
    endif()
endfunction()

function(liteide_plugin_output target directory)
    set_target_properties(${target} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${directory}"
        RUNTIME_OUTPUT_DIRECTORY "${directory}")
    if(WIN32)
        set_target_properties(${target} PROPERTIES DEBUG_POSTFIX d)
    elseif(APPLE)
        set_target_properties(${target} PROPERTIES SUFFIX ".dylib" DEBUG_POSTFIX _debug)
    endif()
endfunction()

add_subdirectory(liteide/src/api)
add_subdirectory(liteide/src/3rdparty)
add_subdirectory(liteide/src/utils)
add_subdirectory(liteide/src/liteapp)
add_subdirectory(liteide/src/liteide)
add_subdirectory(liteide/src/plugins)

if(WIN32)
    add_executable(liteide_ctrlc_stub "${ide_src}/tools/liteide_ctrlc_stub/liteide_ctrlc_stub.cpp")
    target_compile_definitions(liteide_ctrlc_stub PRIVATE UNICODE _UNICODE)
    target_link_libraries(liteide_ctrlc_stub PRIVATE user32 shell32)
    set_target_properties(liteide_ctrlc_stub PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${ide_bin}" AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_dependencies(liteide liteide_ctrlc_stub)
endif()

option(LITEIDE_UPDATE_TRANSLATIONS "Enable the translation catalog update target" OFF)
if(LITEIDE_UPDATE_TRANSLATIONS)
    find_package(Qt6 6.7 REQUIRED COMPONENTS LinguistTools)
    qt_collect_translation_source_targets(translation_targets)
    foreach(locale IN ITEMS zh zh_TW ru ja fr de uk)
        list(APPEND translation_catalogs "${CMAKE_CURRENT_SOURCE_DIR}/liteide/i18n/liteide_${locale}.ts")
    endforeach()
    if(WIN32)
        # Keep the Unix terminal messages when updating catalogs on Windows.
        set(translation_sources SOURCES "${ide_src}/plugins/litetty/fifotty.cpp")
    endif()
    qt_add_lupdate(
        SOURCE_TARGETS ${translation_targets}
        ${translation_sources}
        TS_FILES ${translation_catalogs}
        OPTIONS -no-obsolete)
endif()

add_subdirectory(tests/smoke-ide EXCLUDE_FROM_ALL)
