# Build and install LiteIDE

## Use a release package

Install the [Go SDK](https://go.dev/doc/install) for formatting, building and running Go projects. Choose a package from the [fork's releases](https://github.com/PeterRK/lite-ide/releases).

- **Linux x86-64.** Run the AppImage or extract the `tar.gz` archive and run `bin/liteide`.
- **Windows x86-64.** Extract the ZIP and run `bin\liteide.exe` from the extracted directory.
- **Apple Silicon macOS.** Extract the ZIP and open `LiteIDE.app`.

## Build from source

Use CMake 3.21 or newer, Ninja, and Qt 6.8 or newer with Qt Widgets and Qt SVG. The release workflow builds with Qt 6.10.2. The full build scripts use Go 1.27.0 or newer to build the bundled tools. An initial build may need network access to fetch Go modules.

### Ubuntu 26.04

Run from the repository root.

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-svg-dev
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

Set the gopls executable in **Settings → Editor → Code Assistance** and the Delve executable in **Settings → Build and Run → Debug**. Leave either path blank to search `GOBIN` and the configured `PATH`, which includes the Go tool directories. If automatic detection fails, click **Install** on the corresponding settings page. Starting a debug session without Delve opens the Debug settings.

The installers use the configured Go SDK and module proxy to build the latest stable releases. They install into `GOBIN` or the first `GOPATH` entry's `bin` directory. A custom path selects an existing executable. If that path is invalid, correct or clear it in Settings.

Install [goimports](https://pkg.go.dev/golang.org/x/tools/cmd/goimports) for import-aware formatting, [gomodifytags](https://github.com/fatih/gomodifytags) for struct tags, or Codex CLI for the AI panel. Add the tools you use to `PATH`.
