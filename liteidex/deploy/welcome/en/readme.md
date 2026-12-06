<!-- Welcome to LiteIDE X -->

LiteIDE X
=========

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
	* Plug-in system

* Advanced code editor
	* Code editor supports Golang, Markdown and Golang Present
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

### Release packages

The Qt 6 release workflow targets Linux x86-64, Windows x86-64, and macOS arm64 and universal2.

### LiteIDE Command Line
	liteide [files|folder] [--local-setting] [--user-setting] [--reset-setting]
	 
	--local-setting   force use local setting
	--user-setting    force use user setting
	--reset-setting   reset current setting ( clear setting file)
	
### Go language service

The core package includes gopls and respects the saved language service preference.
Use **Editor → Code Assistance** in LiteIDE's options to enable gopls or retry a failed startup.
The compatibility package also includes gocode, gotools, and gomodifytags.

### Website
* LiteIDE Home
	* <http://liteide.org>
* Source code
	* <https://github.com/visualfc/liteide>
* Binary downloads
	* <https://sourceforge.net/projects/liteide/files>
* Google group
	* <https://groups.google.com/group/liteide-dev>	
* FAQ
	* <https://github.com/visualfc/liteide/blob/master/liteidex/deploy/welcome/en/guide.md>	
* Support LiteIDE
	* <https://visualfc.github.com/support>
