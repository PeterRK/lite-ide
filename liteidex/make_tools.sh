#!/bin/sh

set -eu

cd "$(dirname "$0")"
output=${1:-bin}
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

go build -trimpath -ldflags="-s -w" -o "$output/liteide-go$exe" ./src/tools/liteide-go/main.go

while read -r profile module; do
    if [ "$profile" = legacy ] && [ "${LITEIDE_LEGACY_GO_TOOLS:-1}" = 0 ]; then
        continue
    fi
    echo "install $module ..."
    go install -v -trimpath -ldflags="-s -w" "$module"
    if [ "$install_dir" != "$output" ]; then
        tool=${module##*/}
        cp "$install_dir/${tool%@*}$exe" "$output/"
    fi
done < go-tools.versions
