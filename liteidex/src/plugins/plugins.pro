# USE .subdir AND .depends !
# OTHERWISE PLUGINS WILL BUILD IN WRONG ORDER (DIRECTORIES ARE COMPILED IN PARALLEL)
include (../../liteidex.pri)

TEMPLATE  = subdirs

SUBDIRS = \
    welcome \
    liteenv \
    litebuild \
    liteeditor \
    litefind    \
    litedebug   \
    litetty \
    quickopen \
    golangast \
    golangedit \
    golangfmt \
    golangcode \
    gopls \
    golangdoc \
    golangplay \
    golangpresent \
    markdown \
    jsonedit \
    rustedit \
    dlvdebugger \
    bookmarks \
    imageeditor \
    terminal
