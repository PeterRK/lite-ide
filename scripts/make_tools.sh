#!/bin/sh

set -eu

scripts=$(CDPATH= cd -- "$(dirname "$0")" && pwd -P)
output=${1:-"$scripts/../build/tools"}
mkdir -p "$output"
output=$(cd "$output" && pwd -P)

exe=$(go env GOEXE)

go build -trimpath -ldflags="-s -w" -o "$output/liteide-go$exe" "$scripts/../liteide/src/tools/liteide-go/main.go"
