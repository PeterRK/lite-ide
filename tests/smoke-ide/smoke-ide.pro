TARGET = liteide_smoke
TEMPLATE = lib

include(../../liteidex/src/liteideplugin.pri)

# Keep the test plugin outside the application and its release archives.
DESTDIR = $$OUT_PWD/plugin
SOURCES += smoke-ide.cpp assistant.cpp
