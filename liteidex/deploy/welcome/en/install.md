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
cd build
./build_linux_qt6.sh
./liteide/bin/liteide
```

### macOS

Install the Qt 6 SDK and Go, add its Qt 6 binaries to PATH, then run

```sh
cd build
./build_macos_qt6.sh
open liteide/LiteIDE.app
```

### Windows

Open the MSVC developer prompt matching the Qt 6 SDK, set QTDIR and add Go to PATH, then run

```bat
cd build
build_windows_msvc_qt6.cmd
deploy_windows_qt6.cmd
liteide\bin\liteide.exe
```

### Build without compatibility tools

Set `LITEIDE_LEGACY_GO_TOOLS=0` before running one of the Qt 6 packaging scripts above. The resulting package includes gopls and LiteIDE's `liteide-go` helper. If the profile has no saved language-server setting, the package enables gopls on demand. A saved choice takes precedence.

The bundled gopls uses `GOGC=60` to reduce memory use. An explicit `GOGC` or `GOMEMLIMIT` in the Go environment takes precedence.

The compatibility package includes gocode, gotools, and gomodifytags. To edit struct tags in the slim package, install `gomodifytags` separately and make it available on LiteIDE's PATH.

Use the Go SDK for Build and Run, Test Package, Test All Packages, and Test Current File. Both packages include Run in Terminal. When gotools is absent, package documentation uses `go doc`, and Find Usages and Rename Symbol use gopls. The compatibility package provides the legacy search scopes.
In LiteIDE's options, open **Editor → Code Assistance** to enable gopls. If it fails to start, check the installation and PATH, then select **Retry gopls**.
