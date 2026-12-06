#!/bin/sh

set -eu

plugins=$1
resources=$2
test -d "$plugins"
test -d "$resources"
config="$resources/liteapp/config"
mkdir -p "$config"

if [ "${LITEIDE_LEGACY_GO_TOOLS:-1}" != 0 ]; then
    printf '[package]\nprofile=compatibility\n' > "$config/go-tools.ini"
    exit 0
fi

rm -f "$plugins/libgolangpresent.so" "$plugins/libgolangpresent.dylib" "$plugins/libgolangpresent_debug.dylib"
rm -rf "$resources/packages/gopresent" \
    "$resources/liteapp/qrc/default/golangpresent" "$resources/liteapp/qrc/gray/golangpresent"
printf '[package]\nprofile=core\n[gopls]\nusefeatures=true\n' > "$config/go-tools.ini"
