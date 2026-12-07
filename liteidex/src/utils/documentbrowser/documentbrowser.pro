TARGET = documentbrowser
TEMPLATE = lib
CONFIG += staticlib
QT += core5compat

include (../../liteideutils.pri)
include (../../api/docbrowserapi/docbrowserapi.pri)
include (../extension/extension.pri)

SOURCES += documentbrowser.cpp \
    documentbrowserfactory.cpp

HEADERS += documentbrowser.h \
    documentbrowserfactory.h
