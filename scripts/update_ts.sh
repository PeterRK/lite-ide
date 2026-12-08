#!/bin/sh
set -eu

root=${LITEIDE_ROOT:-"$(dirname "$0")/../liteide"}
project=$(CDPATH='' cd -- "$root/.." && pwd -P)
if [ -n "${QTDIR:-}" ]; then
    CMAKE_PREFIX_PATH="$QTDIR${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
    export CMAKE_PREFIX_PATH
fi

build=$project/build/translations
cmake -S "$project" -B "$build" -G Ninja -DLITEIDE_UPDATE_TRANSLATIONS=ON
cmake --build "$build" --target update_translations
