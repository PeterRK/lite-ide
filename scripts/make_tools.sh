#!/bin/sh

set -eu

scripts=$(CDPATH= cd -- "$(dirname "$0")" && pwd -P)
output=${1:-"$scripts/../build/tools"}
mkdir -p "$output"
output=$(cd "$output" && pwd -P)

target=$(go env GOOS GOARCH | paste -sd _ -)
host=$(go env GOHOSTOS GOHOSTARCH | paste -sd _ -)
exe=$(go env GOEXE)

if [ "$target" = "$host" ]; then
    export GOBIN="$output"
    install_dir=$output
else
    # Go installs cross-compiled executables in GOPATH/bin/GOOS_GOARCH.
    GOMODCACHE=$(go env GOMODCACHE)
    tool_gopath=$(mktemp -d "${TMPDIR:-/tmp}/liteide-go-tools.XXXXXX")
    trap 'rm -rf "$tool_gopath"' 0
    go_env=$(go env GOENV)
    if [ "$go_env" != off ] && [ -f "$go_env" ]; then
        # An empty environment variable still falls back to GOBIN saved by go env -w.
        sed '/^GOBIN=/d' "$go_env" > "$tool_gopath/go.env"
        export GOENV="$tool_gopath/go.env"
    fi
    export GOMODCACHE GOPATH="$tool_gopath" GOBIN=
    install_dir="$tool_gopath/bin/$target"
fi

go build -trimpath -ldflags="-s -w" -o "$output/liteide-go$exe" "$scripts/../liteidex/src/tools/liteide-go/main.go"

module=$(cat "$scripts/gopls.version")
go install -v -trimpath -ldflags="-s -w" "$module"
if [ "$install_dir" != "$output" ]; then
    cp "$install_dir/gopls$exe" "$output/"
fi
