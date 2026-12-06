<!-- Welcome to LiteIDE X -->

LiteIDE X
=========

![liteide-logo](liteidex/liteide-logo/liteide.png)

### Introduction

_LiteIDE is a simple, open source, cross-platform Go IDE._

This fork focuses on Go syntax highlighting, formatting, cross-module navigation, and one-click build and run. The core edition removes FakeVim, including its modal editing commands and startup mappings.

* Version: X38.4
* Author: [visualfc](mailto:visualfc@gmail.com)

### Features

* Core features
    * System environment management
    * MIME type management 
    * Configurable build commands
    * Support files search replace and revert
    * Quick open file, symbol and commands
    * Plug-in system
    * Integrated terminal

* Advanced code editor
    * Code editor supports Golang, Markdown and Golang Present
    * Rapid code navigation tools
    * Syntax highlighting and color scheme
    * Code completion
    * Code folding
    * Display save revision
    * Reload file by internal diff way

* Golang support
    * Support Go1.18~Go1.21 generics
    * Support Go1.18 go.work
    * Support Go1.11 Go modules
    * Support Go1.5 Go vendor
    * Support Go1 GOPATH
    * Golang build environment management
    * Compile and test using standard Golang tools
    * Optional GOPATH overrides
    * Custom project build configuration
    * Go file outline
    * Go package documentation
    * Source code navigation and information tips
    * Source code find usages
    * Source code refactoring and revert
    * Integrated  [gocode](https://github.com/visualfc/gocode) clone of [nsf/gocode](https://github.com/nsf/gocode)
    * Optional Go struct tag editing with [gomodifytags](https://github.com/fatih/gomodifytags)
    * Support source query tools guru
    * Debug with GDB and [Delve](https://github.com/derekparker/delve)

### Building with Qt 6

LiteIDE uses Qt Widgets and qmake. The CI builds Qt 6.8.3 for Linux, macOS and Windows.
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

The executable is written to `liteidex/liteide/bin/liteide`. For a runnable distribution
with resources and Go tools, see the [installation guide](liteidex/deploy/welcome/en/install.md). Set
`LITEIDE_LEGACY_GO_TOOLS=0` for a package with gopls and the built-in `liteide-go` helper. The release
workflow accepts the same repository variable and labels the resulting archives `-core`.
The Go tools build requires Go 1.27.0 or newer and uses the versions in
[liteidex/go-tools.versions](liteidex/go-tools.versions).

Use **Run Current File** for a standalone Go example and **Build and Run** for a project.
Files saved in the former Go Playground can be opened from the `goplay` subdirectory of the
LiteIDE data directory.

### LiteIDE Command Line
	liteide [files|folder] [--local-setting] [--user-setting] [--reset-setting]

	--local-setting   force use local setting
	--user-setting    force use user setting
	--reset-setting   reset current setting ( clear setting file)	
	
### Update liteide tools for support new Golang Version	

	go install github.com/visualfc/gotools@latest
	go install github.com/visualfc/gocode@latest
	
	Windows/Linux: copy GOPATH/bin gotools and gocode to liteide/bin
	MacOS: copy GOPATH/bin gotools and gocode to LiteIDE.app/Contents/MacOS

### Documents
* How to Install
[Build and installation](liteidex/deploy/welcome/en/install.md)
* FAQ
<https://github.com/visualfc/liteide/blob/master/liteidex/deploy/welcome/en/guide.md>
* 安装 LiteIDE
[构建和安装](liteidex/deploy/welcome/zh_CN/install.md)
* FAQ 中文
<https://github.com/visualfc/liteide/blob/master/liteidex/deploy/welcome/zh_CN/guide.md>

### Links
* LiteIDE Source code
<https://github.com/visualfc/liteide>
* Gotools Source code
<https://github.com/visualfc/gotools>
* Gocode Source code
<https://github.com/visualfc/gocode>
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
