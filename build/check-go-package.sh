#!/bin/sh

set -eu

bin=$1
defaults=$2
extension=${3:-}

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

for tool in gopls gomodifytags liteide-go; do
    test -x "$bin/$tool$extension" || fail "Missing executable: $bin/$tool$extension"
done

if [ "${LITEIDE_LEGACY_GO_TOOLS:-1}" = 0 ]; then
    for tool in gocode gotools; do
        test ! -e "$bin/$tool$extension" || fail "Unexpected compatibility tool: $bin/$tool$extension"
    done
    test -f "$defaults" || fail "Missing Go defaults: $defaults"
    tr -d '\r' < "$defaults" | grep -qx '\[gopls\]' || fail "Missing gopls settings section: $defaults"
    tr -d '\r' < "$defaults" | grep -qx 'usefeatures=true' || fail "gopls is not enabled by default: $defaults"
else
    for tool in gocode gotools; do
        test -x "$bin/$tool$extension" || fail "Missing compatibility tool: $bin/$tool$extension"
    done
    test ! -e "$defaults" || fail "Unexpected Go defaults in compatibility package: $defaults"
fi

"$bin/gopls$extension" version

fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT
cat > "$fixture/package test_test.go" <<'GO'
package fixture

import "testing"

func TestPackagedHelper(t *testing.T) {}
GO
pattern=$("$bin/liteide-go$extension" test-pattern "$fixture/package test_test.go")
test "$pattern" = '^(TestPackagedHelper)$' || fail "Unexpected result from liteide-go: $pattern"
