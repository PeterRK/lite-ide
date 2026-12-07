<!-- Welcome to LiteIDE X -->

LiteIDE X
=========

![liteide-logo](liteidex/liteide-logo/liteide.png)

### Introduction

_LiteIDE is a simple, open source, cross-platform Go IDE._

This fork focuses on Go syntax highlighting, formatting, completion, cross-module navigation, and one-click build and run.
FakeVim was removed along with its modal editing commands and startup mappings.

* Version: X38.4
* Author: [visualfc](mailto:visualfc@gmail.com)

### Features

* Core features
    * System environment management
    * MIME type management 
    * Configurable build commands
    * Support files search replace and revert
    * Quick open file, symbol and commands
    * Integrated terminal

* Advanced code editor
    * Syntax highlighting for Go, Markdown and Go presentation files
    * Rapid code navigation tools
    * Syntax highlighting and color scheme
    * Code completion
    * Code folding
    * Display save revision
    * Reload file by internal diff way

* Go support
    * Go modules, workspaces, generics, vendoring, and legacy GOPATH projects
    * Go environment overrides and per-project build settings
    * Format on save, build and run projects, and run tests using the Go SDK
    * On-demand gopls for completion, cross-module definition lookup, find usages, and rename
    * Current-file symbol navigation and Go package documentation
    * Optional struct tag editing with [gomodifytags](https://github.com/fatih/gomodifytags)
    * Debugging with a separately installed [Delve](https://github.com/go-delve/delve)

### Building with Qt 6

LiteIDE uses Qt Widgets and qmake. The CI builds Qt 6.10.2 for Linux, macOS and Windows.
Qt 6 Core5Compat provides the codecs and regular expressions used by the editor.
Qt SVG enables the image viewer's SVG support.

On Ubuntu 26.04, run these commands from the repository root:

```sh
sudo apt update
sudo apt install build-essential qt6-base-dev qt6-5compat-dev qt6-svg-dev
qmake6 -query QT_VERSION
mkdir -p build/qt6
(cd build/qt6 && qmake6 ../../liteidex CONFIG+=release && make -j4)
```

The executable is written to `build/ide/bin/liteide`. For a runnable distribution
with resources and Go tools, see the [installation guide](liteidex/resources/welcome/en/install.md). The Go tools build requires Go 1.27.0 or newer. The [gopls version](scripts/gopls.version) is pinned.

Use **Run Current File** for a standalone Go example and **Build and Run** for a project.
Files saved in the former Go Playground can be opened from the `goplay` subdirectory of the
LiteIDE data directory.

### LiteIDE Command Line
	liteide [files|folder] [--local-setting] [--user-setting] [--reset-setting]

	--local-setting   force use local setting
	--user-setting    force use user setting
	--reset-setting   reset current setting ( clear setting file)	
	
### Go language service

LiteIDE includes gopls and respects the saved language service preference.
Use **Editor → Code Assistance** in LiteIDE's options to enable gopls or retry a failed startup.
For struct tag editing, install gomodifytags separately and add it to PATH.

### Documents
* How to Install
[Build and installation](liteidex/resources/welcome/en/install.md)
* FAQ
[Feature guide](liteidex/resources/welcome/en/guide.md)
* 安装 LiteIDE
[构建和安装](liteidex/resources/welcome/zh_CN/install.md)
* FAQ 中文
[功能手册](liteidex/resources/welcome/zh_CN/guide.md)

### Links
* LiteIDE Source code
<https://github.com/visualfc/liteide>
* Release downloads
    * <https://github.com/visualfc/liteide/releases/latest>
    * <https://sourceforge.net/projects/liteide/files>
    * [百度网盘](https://pan.baidu.com/s/1wYHSEfG1TJRC2iOkE_saJg)  密码:jzrc
* Google group
<https://groups.google.com/group/liteide-dev>
* Changes
<https://github.com/visualfc/liteide/blob/master/liteidex/deploy/welcome/en/changes.md>


### Donate
* https://visualfc.github.io/support
