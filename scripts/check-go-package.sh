#!/bin/sh

set -eu

bin=$1
extension=${2:-}

fail() {
    printf '%s\n' "$*" >&2
    exit 1
}

test -x "$bin/liteide-go$extension" || fail "Missing executable: $bin/liteide-go$extension"

for tool in gocode gotools gomodifytags gopls dlv; do
    test ! -e "$bin/$tool$extension" || fail "Unexpected bundled tool: $tool"
done

fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT
cat > "$fixture/package test_test.go" <<'GO'
package fixture

import "testing"

func TestPackagedHelper(t *testing.T) {}
GO
pattern=$("$bin/liteide-go$extension" test-pattern "$fixture/package test_test.go")
test "$pattern" = '^(TestPackagedHelper)$' || fail "Unexpected result from liteide-go: $pattern"
