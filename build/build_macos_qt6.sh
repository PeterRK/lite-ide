#!/bin/sh

set -e

BUILD_ROOT=$PWD
LITEIDE_ROOT=${LITEIDE_ROOT:-$PWD/../liteidex}

if [ -n "$QTDIR" ]; then
	PATH="$QTDIR/bin:$PATH"
	export PATH
fi

command -v qmake >/dev/null 2>&1 || { echo 'error, qmake not found in PATH'; exit 1; }
qmake -query QT_VERSION | grep -q '^6\.' || { echo 'error, qmake is not Qt 6'; exit 1; }

qmake "$LITEIDE_ROOT" -spec macx-clang "CONFIG+=release" \
	'QMAKE_LIBS_OPENGL=-framework OpenGL' \
	'QMAKE_CXXFLAGS+=-include arm_acle.h'
make

cd "$LITEIDE_ROOT"
./make_tools.sh
go run src/tools/exportqrc/main.go -root .

cd "$BUILD_ROOT"
rm -rf liteide
mkdir -p liteide
cp -R "$LITEIDE_ROOT/liteide/bin/LiteIDE.app" liteide/
plugins_dir=liteide/LiteIDE.app/Contents/PlugIns
rm -f "$plugins_dir"/*.a
for plugin in fakevimedit filebrowser golangpackage golangplay golanglint rustedit; do
    rm -f "$plugins_dir/lib$plugin.dylib" "$plugins_dir/lib${plugin}_debug.dylib"
done
cp -R "$LITEIDE_ROOT/src/liteide/Info.plist" liteide/LiteIDE.app/Contents/
cp "$LITEIDE_ROOT/LICENSE.LGPL" "$LITEIDE_ROOT/LGPL_EXCEPTION.TXT" liteide/
cp "$LITEIDE_ROOT/../README.md" "$LITEIDE_ROOT/../CONTRIBUTORS" liteide/
cp "$LITEIDE_ROOT/bin/liteide-go" "$LITEIDE_ROOT/bin/gomodifytags" "$LITEIDE_ROOT/bin/gopls" liteide/LiteIDE.app/Contents/MacOS/
if [ "${LITEIDE_LEGACY_GO_TOOLS:-1}" != 0 ]; then
    cp "$LITEIDE_ROOT/bin/gocode" "$LITEIDE_ROOT/bin/gotools" liteide/LiteIDE.app/Contents/MacOS/
fi
cp -R "$LITEIDE_ROOT/deploy/." liteide/LiteIDE.app/Contents/Resources/
if [ "${LITEIDE_LEGACY_GO_TOOLS:-1}" = 0 ]; then
    rm -f liteide/LiteIDE.app/Contents/MacOS/gocode liteide/LiteIDE.app/Contents/MacOS/gotools
    mkdir -p liteide/LiteIDE.app/Contents/Resources/liteapp/config
    printf '[gopls]\nusefeatures=true\n' > liteide/LiteIDE.app/Contents/Resources/liteapp/config/go-tools.ini
fi
# Hardened Runtime is required on Apple Silicon so CoreText/ImageIO can decode
# Apple Color Emoji (otherwise the editor crashes at 0xbad4007 while painting).
codesign --force --deep --options runtime --entitlements "$LITEIDE_ROOT/src/liteide/LiteIDE.entitlements" --sign - liteide/LiteIDE.app
