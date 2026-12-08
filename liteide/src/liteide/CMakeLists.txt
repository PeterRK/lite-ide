qt_add_executable(liteide main.cpp)
target_link_libraries(liteide PRIVATE liteapp liteide_qt)
set_target_properties(liteide PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ide_bin}")

if(WIN32)
    target_sources(liteide PRIVATE liteide.rc)
    target_include_directories(liteide PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    set_target_properties(liteide PROPERTIES WIN32_EXECUTABLE ON)
elseif(APPLE)
    target_sources(liteide PRIVATE liteide.icns)
    set_source_files_properties(liteide.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(liteide PROPERTIES
        OUTPUT_NAME LiteIDE MACOSX_BUNDLE ON
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${LITEIDE_BUNDLE_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${LITEIDE_BUNDLE_VERSION}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist")
else()
    target_link_options(liteide PRIVATE "LINKER:-z,origin")
    set_target_properties(liteide PROPERTIES BUILD_RPATH "$ORIGIN/../lib/liteide;$ORIGIN/../lib")
endif()
