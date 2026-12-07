<!-- Install -->

# Installing LiteIDE
## Prerequisites
Use LiteIDE development golang need to install the Go language development environment.

### Go
Begin by installing the Go language runtime.  Detailed instructions can be found at <http://golang.org/doc/install.html>.  Testing your installation before continuing is highly recommended.

## Install from binary
<http://sourceforge.net/projects/liteide/files>

### Windows
Download the archive and extract it into c:\

### Linux and MacOSX
Download the archive and extract it into /usr/local or $HOME

## Building from Source

Use Qt 6 with Widgets, Core5Compat for the editor, and Qt SVG for SVG image previews.

### Ubuntu 26.04

Compile the IDE from the repository root

```sh
sudo apt update
sudo apt install build-essential qt6-base-dev qt6-5compat-dev qt6-svg-dev
qmake6 -query QT_VERSION
mkdir -p build/qt6
(cd build/qt6 && qmake6 ../../liteidex CONFIG+=release && make -j4)
```

For a runnable directory with resources and Go tools, install Go and run the following from the repository root. The first tool installation needs network access.

```sh
./scripts/build.sh
./build/package/liteide/bin/liteide
```

### macOS

Install the Qt 6 SDK and Go, add its Qt 6 binaries to PATH, then run

```sh
./scripts/build.sh
open build/package/liteide/LiteIDE.app
```

### BSD

FreeBSD, OpenBSD and NetBSD use the same `./scripts/build.sh` entry point with native Qt 6 qmake. FreeBSD stages the installation in `build/package/liteide`. OpenBSD and NetBSD use its `local` subdirectory. Set `QMAKE` to select a Qt 6 SDK.

### Windows

Open the MSVC developer prompt matching the Qt 6 SDK, set QTDIR and add Go to PATH, then run

```bat
scripts\build.cmd
build\package\liteide\bin\liteide.exe
```

### Go tools

LiteIDE includes gopls for on-demand completion and navigation, and liteide-go for single-file tests and external terminal runs. The Go SDK handles formatting, building, tests and package documentation. To edit struct tags, install gomodifytags separately on PATH.

Enable gopls in **Editor → Code Assistance**. After a startup failure, select **Retry gopls**. The bundled service uses GOGC=60 unless the Go environment sets GOGC or GOMEMLIMIT.
