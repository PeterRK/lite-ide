TARGET = liteide_smoke
TEMPLATE = lib

include(../../liteidex/src/liteideplugin.pri)
include(../../liteidex/src/api/litefindapi/litefindapi.pri)
include(../../liteidex/src/utils/fileutil/fileutil.pri)

linux-*: LIBS += -ldl

# Keep the test plugin outside the application and its release archives.
DESTDIR = $$OUT_PWD/plugin
SOURCES += smoke-ide.cpp assistant.cpp
