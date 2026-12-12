#!/bin/sh
set -eu

root=${LITEIDE_ROOT:-"$(dirname "$0")/../liteide"}
if [ -n "${QTDIR:-}" ]; then
    PATH="$QTDIR/bin:$PATH"
fi

for catalog in "$root"/i18n/liteide_*.ts; do
    name=$(basename "$catalog" .ts)
    lrelease -compress "$catalog" -qm "$root/resources/translations/$name.qm"
done
