TARGET = gopls
TEMPLATE = lib

include (../../liteideplugin.pri)
include (../../api/liteenvapi/liteenvapi.pri)
include (../../api/quickopenapi/quickopenapi.pri)
include (../../api/liteeditorapi/liteeditorapi.pri)
include (../../api/litefindapi/litefindapi.pri)
include (../../utils/fileutil/fileutil.pri)

SOURCES += goplsplugin.cpp \
    goplsclient.cpp \
    goplssearchresults.cpp \
    goplsoption.cpp \
    goplsoptionfactory.cpp \
    golangsymbol.cpp \
    golangastoption.cpp \
    golangastoptionfactory.cpp

HEADERS += goplsplugin.h \
    goplsclient.h \
    goplssearchresults.h \
    gopls_global.h \
    goplsoption.h \
    goplsoptionfactory.h \
    gosymbolicon.h \
    golangsymbol.h \
    golangastoption.h \
    golangastoptionfactory.h

FORMS += goplsoption.ui golangastoption.ui
RESOURCES += gosymbolicons.qrc
