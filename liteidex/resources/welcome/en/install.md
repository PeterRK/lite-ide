# Build and install LiteIDE

## Use a release package

Install the [Go SDK](https://go.dev/doc/install) for formatting, building and running Go projects. Choose a package from the [fork's releases](https://github.com/PeterRK/lite-ide/releases).

- **Linux x86-64.** Run the AppImage or extract the `tar.gz` archive and run `bin/liteide`.
- **Windows x86-64.** Extract the ZIP and run `bin\liteide.exe` from the extracted directory.
- **Apple Silicon macOS.** Extract the ZIP and open `LiteIDE.app`.

## Build from source

Use Qt 6 with Qt Widgets, Core5Compat, Qt SVG and qmake. The release workflow builds with Qt 6.10.2. The full build scripts use Go 1.27.0 or newer to build the bundled tools. An initial build may need network access to fetch Go modules.

### Ubuntu 26.04

Run from the repository root.

```sh
sudo apt update
sudo apt install build-essential qt6-base-dev qt6-5compat-dev qt6-svg-dev
qmake6 -query QT_VERSION
./scripts/build.sh
./build/package/liteide/bin/liteide
```

### macOS

Install Xcode or its command-line tools, the ARM64 Qt 6 SDK and Go. Add the Qt kit's `bin` directory to `PATH` or set `QTDIR` to the kit directory.

```sh
./scripts/build.sh
open build/package/liteide/LiteIDE.app
```

### Windows

Use an x64 MSVC Developer Command Prompt with the Qt 6 MSVC kit. Set `QTDIR` to the kit directory or add its `bin` directory to `PATH`. Ensure `go` is on `PATH`.

```bat
scripts\build.cmd
build\package\liteide\bin\liteide.exe
```

### BSD

Run `./scripts/build.sh` with the system's Qt 6 qmake. Set `QMAKE` to select a kit. FreeBSD stages into `build/package/liteide`. OpenBSD and NetBSD stage into `build/package/liteide/local`.

## Optional tools

Install [Delve](https://github.com/go-delve/delve) for Go debugging, [goimports](https://pkg.go.dev/golang.org/x/tools/cmd/goimports) for import-aware formatting, or [gomodifytags](https://github.com/fatih/gomodifytags) for struct tags. Add the tools you use to `PATH`. Install Codex CLI separately to use the AI panel.
