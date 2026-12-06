#!/bin/sh

set -e
LITEIDE_ROOT=${LITEIDE_ROOT:-$PWD/../liteidex}
cd "$LITEIDE_ROOT"
exec ./make_tools.sh
