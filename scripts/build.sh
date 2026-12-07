#!/bin/sh
set -eu

scripts=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
repo=$(dirname "$scripts")
src=$repo/liteidex
out=$repo/build
obj=$out/obj
host=$(uname -s)
case "$host" in
    Linux|Darwin|FreeBSD|OpenBSD) ;;
    NetBSD) QTDIR=${QTDIR:-/usr/pkg/qt6} ;;
    *) echo "Unsupported host: $host" >&2; exit 1 ;;
esac
if [ -n "${QTDIR:-}" ]; then
    PATH="$QTDIR/bin:$PATH"
    export PATH
fi

stage_package() (
    case "$1" in
        /*) pkg=$1 ;;
        *) pkg=$PWD/$1 ;;
    esac
    mkdir -p "$(dirname "$pkg")"
    mkdir "$pkg"
    trap 'rm -rf "$pkg"' 0

    cp "$src/LGPL_EXCEPTION.TXT" "$repo/LICENSE.LGPL" "$repo/README.md" \
        "$repo/README.zh-CN.md" "$repo/CONTRIBUTORS" "$pkg/"
    plugin_source=$out/ide/lib/liteide/plugins
    extension=so
    case "$host" in
        Darwin)
            bundle=$out/ide/bin/LiteIDE.app
            cp -R "$bundle" "$pkg/"
            contents=$pkg/LiteIDE.app/Contents
            bin=$contents/MacOS
            plugins=$contents/PlugIns
            resources=$contents/Resources
            plugin_source=$bundle/Contents/PlugIns
            extension=dylib
            rm -rf "$plugins"
            rm -f "$bin/gocode" "$bin/gotools" "$bin/gomodifytags"
            ;;
        *)
            prefix=$pkg
            case "$host" in OpenBSD|NetBSD) prefix=$pkg/local ;; esac
            bin=$prefix/bin
            plugins=$prefix/lib/liteide/plugins
            resources=$prefix/share/liteide
            mkdir -p "$bin" "$plugins"
            cp "$out/ide/bin/liteide" "$bin/"
            cp -P "$out/ide/lib/liteide/"libliteapp.so* "$plugins/../"
            if [ "$prefix" != "$pkg" ]; then
                mkdir -p "$prefix/share/pixmaps"
                cp "$src/resources/welcome/images/"liteide-logo*.png "$prefix/share/pixmaps/"
            fi
            ;;
    esac
    cp "$out/tools/liteide-go" "$out/tools/gopls" "$bin/"
    mkdir -p "$plugins" "$resources"
    test -s "$src/src/plugins/components.list"
    while read -r component || [ -n "$component" ]; do
        [ -n "$component" ] || continue
        cp "$plugin_source/lib$component.$extension" "$plugins/"
    done < "$src/src/plugins/components.list"
    cp -R "$src/resources/." "$resources/"
    if [ "$host" = Linux ]; then cp "$repo/packaging/linux/qt.conf" "$resources/"; fi
    (cd "$src" && go run "$repo/tools/exportqrc/main.go" -root . -out "$resources/liteapp/qrc")
    while IFS= read -r resource || [ -n "$resource" ]; do
        [ -n "$resource" ] || continue
        rm -rf "$resources/$resource"
    done < "$scripts/retired-resources.list"

    trap - 0
)

case "${1:-}" in
    --stage) stage_package "${2:?Specify a new package directory}"; exit ;;
    --compile) obj=${2:?Specify the build directory} ;;
esac

if [ -z "${QMAKE:-}" ]; then
    if command -v qmake6 >/dev/null 2>&1; then QMAKE=qmake6; else QMAKE=qmake; fi
fi
"$QMAKE" -query QT_VERSION | grep -q '^6\.' || { echo "Qt 6 qmake is required" >&2; exit 1; }
mkdir -p "$obj"
(
    cd "$obj"
    if [ "$host" = Darwin ]; then
        "$QMAKE" "$src" CONFIG+=release -spec macx-clang 'QMAKE_LIBS_OPENGL=-framework OpenGL'
    else
        "$QMAKE" "$src" CONFIG+=release
    fi
    make
)
if [ "${1:-}" = --compile ]; then
    exit 0
fi
cd "$src"
if [ "$host" = Darwin ]; then
    GOOS=darwin GOARCH=arm64 "$scripts/make_tools.sh" "$out/tools"
else
    "$scripts/make_tools.sh" "$out/tools"
fi
pkg=$out/package/liteide
rm -rf "$pkg"
stage_package "$pkg"
if [ "$host" = Darwin ]; then
    codesign --force --deep --options runtime --entitlements "$src/src/liteide/LiteIDE.entitlements" --sign - "$pkg/LiteIDE.app"
fi
