TARGET = golangast
TEMPLATE = lib

include (../../liteideplugin.pri)
include (../../api/golangastapi/golangastapi.pri)
include (../../api/quickopenapi/quickopenapi.pri)
include (../../api/liteenvapi/liteenvapi.pri)
include (../../utils/fileutil/fileutil.pri)

DEFINES += GOLANGAST_LIBRARY

SOURCES += golangastplugin.cpp \
    golangast.cpp \
    golangasticon.cpp \
    golangsymbol.cpp \
    golangastoption.cpp \
    golangastoptionfactory.cpp

HEADERS += golangastplugin.h\
        golangast_global.h \
    golangast.h \
    golangasticon.h \
    golangsymbol.h \
    golangastoption.h \
    golangastoptionfactory.h

RESOURCES += \
    golangast.qrc

FORMS += \
    golangastoption.ui
