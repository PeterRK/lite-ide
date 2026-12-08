# Build and install LiteIDE

## Use a release package

Install the [Go SDK](https://go.dev/doc/install) for formatting, building and running Go projects. Choose a package from the [fork's releases](https://github.com/PeterRK/lite-ide/releases).

- **Linux x86-64.** Run the AppImage or extract the `tar.gz` archive and run `bin/liteide`.
- **Windows x86-64.** Extract the ZIP and run `bin\liteide.exe` from the extracted directory.
- **Apple Silicon macOS.** Extract the ZIP and open `LiteIDE.app`.

## Build from source

Use CMake 3.21 or newer, Ninja, and Qt 6 with Qt Widgets, Core5Compat and Qt SVG. The release workflow builds with Qt 6.10.2. The full build scripts use Go 1.27.0 or newer to build the bundled tools. An initial build may need network access to fetch Go modules.

### Ubuntu 26.04

Run from the repository root.

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-5compat-dev qt6-svg-dev
./scripts/build.sh
./build/package/liteide/bin/liteide
```

### macOS

Install Xcode or its command-line tools, the ARM64 Qt 6 SDK and Go. Set `QTDIR` to the Qt kit directory when using a separate Qt SDK.

```sh
./scripts/build.sh
open build/package/liteide/LiteIDE.app
```

### Windows

Use an x64 MSVC Developer Command Prompt with the Qt 6 MSVC kit. Set `QTDIR` to the kit directory. Ensure that `cmake`, `ninja` and `go` are in `PATH`.

```bat
scripts\build.cmd
build\package\liteide\bin\liteide.exe
```

### BSD

Run `./scripts/build.sh` with the system's Qt 6 development libraries. Set `QTDIR` to select a separate Qt SDK. FreeBSD stages into `build/package/liteide`. OpenBSD and NetBSD stage into `build/package/liteide/local`.

### Compile the IDE only

Run the following commands from the repository root. The full build scripts add resources and Go tools to the runnable installation under `build/package/liteide`.

```sh
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake
```

## Optional tools

Install [Delve](https://github.com/go-delve/delve) for Go debugging, [goimports](https://pkg.go.dev/golang.org/x/tools/cmd/goimports) for import-aware formatting, or [gomodifytags](https://github.com/fatih/gomodifytags) for struct tags. Add the tools you use to `PATH`. Install Codex CLI separately to use the AI panel.
