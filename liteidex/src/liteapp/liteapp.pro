#-------------------------------------------------
#
# Project created by QtCreator 2011-03-18T16:21:43
#
#-------------------------------------------------
include (../../liteidex.pri)
include (../rpath.pri)
include (../api/liteapi/liteapi.pri)
include (../utils/fileutil/fileutil.pri)
include (../utils/processex/processex.pri)
include (../api/liteenvapi/liteenvapi.pri)
include (../utils/mimetype/mimetype.pri)
include (../utils/textoutput/textoutput.pri)
include (../utils/extension/extension.pri)
include (../utils/folderview/folderview.pri)
include (../utils/symboltreeview/symboltreeview.pri)
include (../utils/colorstyle/colorstyle.pri)
include (../utils/tabwidget/tabwidget.pri)
include (../3rdparty/elidedlabel/elidedlabel.pri)
include (../3rdparty/qtc_editutil/qtc_editutil.pri)

isEmpty(PRECOMPILED_HEADER):PRECOMPILED_HEADER = $$IDE_SOURCE_TREE/src/pch/liteide_gui_pch.h

QT += core gui

macx {
    QT += xml
}

DESTDIR = $$IDE_APP_PATH
TEMPLATE = app
TARGET = $$qtLibraryName(liteapp)

contains(DEFINES, LITEAPP_LIBRARY) {
    TEMPLATE = lib
    win32 {
        DESTDIR = $$IDE_APP_PATH
    } else:macx {
        DESTDIR = $$IDE_BIN_PATH
    } else {
        DESTDIR = $$IDE_LIBRARY_PATH
    }
}

LIBS += -L$$IDE_LIBRARY_PATH

macx {
    LIBS += -framework AppKit
}

INCLUDEPATH += $$IDE_SOURCE_TREE/src/api
INCLUDEPATH += $$IDE_SOURCE_TREE/src/utils
INCLUDEPATH += $$IDE_SOURCE_TREE/src/3rdparty

componentName = $$qtLibraryName(component)
equals(componentName, componentd): DEFINES += LITEIDE_COMPONENT_SUFFIX=\\\"d\\\"
equals(componentName, component_debug): DEFINES += LITEIDE_COMPONENT_SUFFIX=\\\"_debug\\\"

SOURCES += ai/assistantpanel.cpp ai/assistantsessions.cpp ai/assistantmodelpicker.cpp ai/assistanttranscript.cpp ai/assistantattachments.cpp ai/assistantsettings.cpp ai/codexclient.cpp ai/keystore.cpp
HEADERS += ai/assistantpanel.h ai/assistantconversation.h ai/assistantmodelpicker.h ai/assistanttranscript.h ai/assistantattachments.h ai/assistantsettings.h ai/codexclient.h ai/keystore.h
win32: LIBS += -ladvapi32
macx: LIBS += -framework Security

SOURCES += environment/environmentsettings.cpp \
    environment/envmanager.cpp \
    environment/liteenvoption.cpp \
    environment/liteenvoptionfactory.cpp
HEADERS += environment/environmentsettings.h \
    environment/envmanager.h \
    environment/liteenvoption.h \
    environment/liteenvoptionfactory.h
FORMS += environment/liteenvoption.ui

SOURCES += main.cpp\
        mainwindow.cpp \
    liteapp.cpp \
    filemanager.cpp \
    editormanager.cpp \
    projectmanager.cpp \
    actionmanager.cpp \
    aboutdialog.cpp \
    mimetypemanager.cpp \
    optionmanager.cpp \
    newfiledialog.cpp \
    optionsbrowser.cpp \
    liteappoption.cpp \
    liteappoptionfactory.cpp \
    toolmainwindow.cpp \
    toolwindowmanager.cpp \
    folderproject.cpp \
    folderprojectfactory.cpp \
    goproxy.cpp \
    htmlwidgetmanager.cpp \
    textbrowserhtmlwidget.cpp \
    sidewindowstyle.cpp \
    outputoption.cpp \
    idletimer.cpp \
    recentmanager.cpp \
    multifolderwindow.cpp \
    splitfolderwindow.cpp

HEADERS  += mainwindow.h \
    liteapp.h \
    liteapp_global.h \
    filemanager.h \
    editormanager.h \
    projectmanager.h \
    actionmanager.h \
    aboutdialog.h \
    mimetypemanager.h \
    optionmanager.h \
    newfiledialog.h \
    optionsbrowser.h \
    liteappoption.h \
    liteappoptionfactory.h \
    toolmainwindow.h \
    toolwindowmanager.h \
    folderproject.h \
    folderprojectfactory.h \
    goproxy.h \
    cdrv.h \
    htmlwidgetmanager.h \
    textbrowserhtmlwidget.h \
    sidewindowstyle.h \
    outputoption.h \
    idletimer.h \
    recentmanager.h \
    multifolderwindow.h \
    splitfolderwindow.h

FORMS += \
    aboutdialog.ui \
    newfiledialog.ui \
    optionswidget.ui \
    liteappoption.ui \
    outputoption.ui

RESOURCES += \
    liteapp.qrc

macx {
    HEADERS  += macsupport.h
    OBJECTIVE_SOURCES += macsupport.mm
}

contains(DEFINES, LITEAPP_LIBRARY) {
    win32 {
        target.path = /bin
        INSTALLS += target
        RC_FILE += ../liteide/liteide.rc
        RC_INCLUDEPATH += $$PWD/../liteide
    } else:macx {
        ICON = $$PWD/../liteide/liteide.icns
        QMAKE_INFO_PLIST = $$PWD/../liteide/Info.plist
    } else {
        target.path  = $$LIBPREFIX
        INSTALLS    += target
    }
}
