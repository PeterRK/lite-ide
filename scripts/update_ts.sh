#!/bin/sh
set -eu

root=${LITEIDE_ROOT:-"$(dirname "$0")/../liteidex"}
if [ -n "${QTDIR:-}" ]; then
    PATH="$QTDIR/bin:$PATH"
fi

lupdate -no-obsolete "$root/liteidex.pro"
