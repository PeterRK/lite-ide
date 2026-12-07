#!/bin/sh
set -eu

scripts=$(CDPATH='' cd -- "$(dirname "$0")" && pwd -P)
repo=$(dirname "$scripts")
src=$repo/liteidex
out=$repo/build
obj=$out/obj
if [ "${1:-}" = --compile ]; then
    obj=${2:?Specify the build directory}
fi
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
mkdir -p "$pkg"
cp LICENSE.LGPL LGPL_EXCEPTION.TXT "$repo/README.md" "$repo/README.zh-CN.md" "$repo/CONTRIBUTORS" "$pkg/"
case "$host" in
    Darwin)
        cp -R "$out/ide/bin/LiteIDE.app" "$pkg/"
        contents=$pkg/LiteIDE.app/Contents
        cp src/liteide/Info.plist "$contents/"
        bin=$contents/MacOS
        plugins=$contents/PlugIns
        resources=$contents/Resources
        rm -f "$plugins"/*.a
        ;;
    *)
        prefix=$pkg
        case "$host" in OpenBSD|NetBSD) prefix=$pkg/local ;; esac
        bin=$prefix/bin
        plugins=$prefix/lib/liteide/plugins
        resources=$prefix/share/liteide
        mkdir -p "$bin" "$plugins" "$resources"
        cp "$out/ide/bin/liteide" "$bin/"
        cp -P "$out/ide/lib/liteide/"libliteapp.so* "$plugins/../"
        cp "$out/ide/lib/liteide/plugins/"*.so "$plugins/"
        if [ "$prefix" != "$pkg" ]; then
            mkdir -p "$prefix/share/pixmaps"
            cp resources/welcome/images/liteide-logo*.png "$prefix/share/pixmaps/"
        fi
        ;;
esac
cp "$out/tools/liteide-go" "$out/tools/gopls" "$bin/"
rm -f "$bin/gocode" "$bin/gotools" "$bin/gomodifytags"
mkdir -p "$resources"
cp -R resources/. "$resources/"
if [ "$host" = Linux ]; then cp "$repo/packaging/linux/qt.conf" "$resources/"; fi
go run "$repo/tools/exportqrc/main.go" -root . -out "$resources/liteapp/qrc"
sh "$scripts/clean-retired-plugins.sh" "$plugins" "$resources"
if [ "$host" = Darwin ]; then
    codesign --force --deep --options runtime --entitlements src/liteide/LiteIDE.entitlements --sign - "$pkg/LiteIDE.app"
fi
