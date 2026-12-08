liteide_library(liteapp SHARED
    ai/assistantpanel.cpp ai/assistantsessions.cpp ai/assistantmodelpicker.cpp
    ai/assistanttranscript.cpp ai/assistantattachments.cpp ai/assistantsettings.cpp
    ai/codexclient.cpp ai/keystore.cpp ai/assistantpanel.h ai/assistantconversation.h
    ai/assistantmodelpicker.h ai/assistanttranscript.h ai/assistantattachments.h
    ai/assistantsettings.h ai/codexclient.h ai/keystore.h environment/environmentsettings.cpp
    environment/envmanager.cpp environment/liteenvoption.cpp
    environment/liteenvoptionfactory.cpp environment/environmentsettings.h
    environment/envmanager.h environment/liteenvoption.h environment/liteenvoptionfactory.h
    environment/liteenvoption.ui main.cpp mainwindow.cpp liteapp.cpp filemanager.cpp
    editormanager.cpp projectmanager.cpp actionmanager.cpp aboutdialog.cpp mimetypemanager.cpp
    optionmanager.cpp newfiledialog.cpp optionsbrowser.cpp liteappoption.cpp
    liteappoptionfactory.cpp toolmainwindow.cpp toolwindowmanager.cpp folderproject.cpp
    folderprojectfactory.cpp goproxy.cpp htmlwidgetmanager.cpp textbrowserhtmlwidget.cpp
    sidewindowstyle.cpp outputoption.cpp idletimer.cpp recentmanager.cpp multifolderwindow.cpp
    splitfolderwindow.cpp mainwindow.h liteapp.h liteapp_global.h filemanager.h editormanager.h
    projectmanager.h actionmanager.h aboutdialog.h mimetypemanager.h optionmanager.h
    newfiledialog.h optionsbrowser.h liteappoption.h liteappoptionfactory.h toolmainwindow.h
    toolwindowmanager.h folderproject.h folderprojectfactory.h goproxy.h cdrv.h
    htmlwidgetmanager.h textbrowserhtmlwidget.h sidewindowstyle.h outputoption.h idletimer.h
    recentmanager.h multifolderwindow.h splitfolderwindow.h aboutdialog.ui newfiledialog.ui
    optionswidget.ui liteappoption.ui outputoption.ui liteapp.qrc
)
target_compile_definitions(liteapp PRIVATE LITEAPP_LIBRARY)
target_link_libraries(liteapp PRIVATE
    liteapi fileutil processex liteenvapi mimetype textoutput extension folderview
    symboltreeview colorstyle tabwidget elidedlabel qtc_editutil Qt6::PrintSupport
)

set_target_properties(liteapp PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${ide_bin}"
    LIBRARY_OUTPUT_DIRECTORY "${ide_lib}")
if(WIN32)
    target_sources(liteapp PRIVATE ../liteide/liteide.rc)
    target_include_directories(liteapp PRIVATE ../liteide)
    target_link_libraries(liteapp PRIVATE advapi32)
    target_compile_definitions(liteapp PRIVATE "$<$<CONFIG:Debug>:LITEIDE_COMPONENT_SUFFIX=\"d\">")
elseif(APPLE)
    find_library(appkit AppKit REQUIRED)
    find_library(core_foundation CoreFoundation REQUIRED)
    find_library(security Security REQUIRED)
    target_sources(liteapp PRIVATE macsupport.mm macsupport.h)
    target_link_libraries(liteapp PRIVATE Qt6::Xml "${appkit}" "${core_foundation}" "${security}")
    set_target_properties(liteapp PROPERTIES
        BUILD_WITH_INSTALL_NAME_DIR ON INSTALL_NAME_DIR "@executable_path")
    target_compile_definitions(liteapp PRIVATE "$<$<CONFIG:Debug>:LITEIDE_COMPONENT_SUFFIX=\"_debug\">")
else()
    set_target_properties(liteapp PROPERTIES SOVERSION 1 VERSION 1.0.0)
    # The Linux release bundles Qt in lib/, one level above lib/liteide/.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set_target_properties(liteapp PROPERTIES BUILD_RPATH "$ORIGIN/..")
    endif()
endif()
