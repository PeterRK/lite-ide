#!/bin/sh

set -e

BUILD_ROOT=$PWD
LITEIDE_ROOT=${LITEIDE_ROOT:-$PWD/../liteidex}

if [ -n "$QTDIR" ]; then
	PATH="$QTDIR/bin:$PATH"
	export PATH
fi

if [ -z "${QMAKE:-}" ]; then
    if [ -n "$QTDIR" ] && [ -x "$QTDIR/bin/qmake" ]; then
        QMAKE="$QTDIR/bin/qmake"
    elif command -v qmake6 >/dev/null 2>&1; then
        QMAKE=qmake6
    else
        QMAKE=qmake
    fi
fi
"$QMAKE" -query QT_VERSION | grep -q '^6\.' || { echo 'error, qmake is not Qt 6'; exit 1; }

"$QMAKE" "$LITEIDE_ROOT" -spec linux-g++ "CONFIG+=release"
make

cd "$LITEIDE_ROOT"
./make_tools.sh
go run src/tools/exportqrc/main.go -root .

cd "$BUILD_ROOT"
rm -rf liteide
mkdir -p liteide/bin liteide/share/liteide liteide/lib/liteide/plugins

cp -a "$LITEIDE_ROOT/LICENSE.LGPL" "$LITEIDE_ROOT/LGPL_EXCEPTION.TXT" liteide/
cp -a "$LITEIDE_ROOT/../README.md" "$LITEIDE_ROOT/../CONTRIBUTORS" liteide/
cp -a "$LITEIDE_ROOT/liteide/bin/liteide" liteide/bin/
cp "$LITEIDE_ROOT/bin/liteide-go" "$LITEIDE_ROOT/bin/gomodifytags" "$LITEIDE_ROOT/bin/gopls" liteide/bin/
if [ "${LITEIDE_LEGACY_GO_TOOLS:-1}" != 0 ]; then
    cp "$LITEIDE_ROOT/bin/gocode" "$LITEIDE_ROOT/bin/gotools" liteide/bin/
fi
cp -a "$LITEIDE_ROOT/liteide/lib/liteide/"libliteapp.so* liteide/lib/liteide/
cp -a "$LITEIDE_ROOT/liteide/lib/liteide/plugins/"*.so liteide/lib/liteide/plugins/
rm -f liteide/lib/liteide/plugins/libfakevimedit.so liteide/lib/liteide/plugins/libfilebrowser.so \
    liteide/lib/liteide/plugins/libgolangpackage.so liteide/lib/liteide/plugins/libgolangplay.so \
    liteide/lib/liteide/plugins/libgolanglint.so liteide/lib/liteide/plugins/librustedit.so
cp -R "$LITEIDE_ROOT/deploy/." liteide/share/liteide/
cp -R "$LITEIDE_ROOT/os_deploy/linux/." liteide/share/liteide/
if [ "${LITEIDE_LEGACY_GO_TOOLS:-1}" = 0 ]; then
    mkdir -p liteide/share/liteide/liteapp/config
    printf '[gopls]\nusefeatures=true\n' > liteide/share/liteide/liteapp/config/go-tools.ini
fi
