#!/bin/sh
set -eu

root=${LITEIDE_ROOT:-"$(dirname "$0")/../liteide"}
if [ -n "${QTDIR:-}" ]; then
    PATH="$QTDIR/bin:$PATH"
fi

for locale in zh zh_TW de fr ja ru uk; do
    lrelease -compress "$root/i18n/liteide_$locale.ts" -qm "$root/resources/translations/liteide_$locale.qm"
done
