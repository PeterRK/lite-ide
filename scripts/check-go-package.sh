#!/bin/sh

set -eu

bin=$1
extension=${2:-}

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

for tool in gopls liteide-go; do
    test -x "$bin/$tool$extension" || fail "Missing executable: $bin/$tool$extension"
done

for tool in gocode gotools gomodifytags; do
    test ! -e "$bin/$tool$extension" || fail "Unexpected bundled tool: $tool"
done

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
