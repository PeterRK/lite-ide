TARGET = markdown
TEMPLATE = lib

include (../../liteideplugin.pri)
include (../../3rdparty/cmark/cmark.pri)

DEFINES += MARKDOWN_LIBRARY

SOURCES += markdownplugin.cpp \
    markdownedit.cpp \
    markdownbatchbrowser.cpp

HEADERS += markdownplugin.h\
        markdown_global.h \
    markdownedit.h \
    markdownbatchbrowser.h

RESOURCES += \
    markdown.qrc

OTHER_FILES +=

FORMS += \
    markdownbatchwidget.ui
