#!/bin/sh

set -eu

plugins=$1
resources=$2
test -d "$plugins"
test -d "$resources"
for name in liteenv golangast bookmarks fakevimedit filebrowser liteide_smoke golangcode golangpresent gdbdebugger golanglint golangpackage golangplay golangtool makefileproject profileproject qsqleditor rustedit; do
    rm -f "$plugins/lib$name.so" "$plugins/lib$name.dylib" "$plugins/lib${name}_debug.dylib"
done
rm -f "$resources/liteapp/mimetype/qsqleditor.xml" "$resources/packages/go/godoc/finddoc.html"
rm -rf "$resources/liteapp/qrc/default/bookmarks" "$resources/liteapp/qrc/gray/bookmarks"
rm -rf "$resources/liteapp/qrc/default/golangast" "$resources/liteapp/qrc/gray/golangast"
rm -rf "$resources/liteapp/template/goslide" "$resources/liteapp/template/goarticle"
rm -rf "$resources/packages/gopresent" "$resources/liteapp/qrc/default/golangpresent" "$resources/liteapp/qrc/gray/golangpresent"
rm -f "$resources/liteapp/config/go-tools.ini"
# A reused macOS app bundle may still contain previously shipped themes.
for name in detroit-future evilworks vs-dark-hdpi; do
    rm -f "$resources/liteapp/qss/$name.qss"
done
for name in detroit-future solarized-dark solarized-light; do
    rm -f "$resources/liteeditor/color/$name.xml"
done
