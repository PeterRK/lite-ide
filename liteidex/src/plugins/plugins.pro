include (../../liteidex.pri)

TEMPLATE = subdirs
manifest = $$PWD/components.list
SUBDIRS = $$cat($$manifest, lines)
isEmpty(SUBDIRS): error("Missing LiteIDE component list")
QMAKE_INTERNAL_INCLUDED_FILES += $$manifest
