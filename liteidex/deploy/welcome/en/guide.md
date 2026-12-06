<!-- Feature Guide -->

# LiteIDE Feature Guide

## Window Style Setup
LiteIDE now support splitter style and side style.

View > Options > Appearance > Theme and Layout

## Go Environment Variables

Open **View > Options > Environment Variables > Go**. Add a name and value for each override. For example, set `GOROOT` to your Go installation and `GOMODCACHE` to the module cache directory. Multiple GOPATH directories use the platform path separator (`:` on Unix or `;` on Windows). Remove a row to inherit the environment or Go default.

LiteIDE terminal and external command overrides such as `LITEIDE_EXEC` are under **Environment Variables > LiteIDE**. Existing overrides are imported automatically when upgrading. Linux selects an available terminal, macOS uses Terminal, and Windows uses the system command interpreter (`ComSpec`).

## Quick Open

* QuickOpen Ctrl+P
* QuickOpenEditor Ctrl+Alt+P or QuickOpen window input ~
* QuickOpenSymbol Ctrl+Shift+O or QuickOpen window input @
* QuickOpenLines  Ctrl+L or QuickOpen window input :
* Help QuickOpen window input ?

## Cross-compilation

Set the target operating system (`GOOS`) and architecture (`GOARCH`) in **Environment Variables > Go**, then build the project. Remove these overrides to restore Go’s native target.

## Golang Code Format	
Automatic formatting when saving.

### Goimports
LiteIDE View > Options > Editor > Editing and Saving-> Use goimports instead of gofmt, for code format

This tool updates your Go import lines, adding missing ones and
removing unreferenced ones.

## Gocode
Code completion use gocode <https://github.com/nsf/gocode>. gocode works by inspecting the .a files from the project dependencies, so if the code completion is not working properly, please update project dependant packages/libraries.

### update dependant packages
update dependant packages for gocode, click build menu or toolbar `Get`(go get)

### auto update dependant packages
LiteIDE View->Options->Gocode-> auto update depends packages

## Build System
LiteIDE's build system is highly configurable, allowing you to define your own custom build actions using XML files.

### Configuring Build Actions
To modify the available build options, open `View > Options > Build and Run > Build`.  You can add your own images in this directory to define new icons.  Any XML files in this directory are read to load action buttons.  Double click on an XML file to edit it.  Each XML file defines all of the build actions for one particular type of file.

LiteIDE includes build definitions for [Go source files](../../litebuild/gosrc.xml)
and [Go modules](../../litebuild/gomod.xml).

## Godoc Viewer
LiteIDE includes an integrated viewer for godoc output.  Documentation can be viewed for the Go language itself or for your own packages.  Open the viewer using `View > Godoc Viewer` for more details.

## Search and replace
The editor provides search and replace functionality in the `Find` menu.  Regular expressions are supported.  For example:

    Find: (Colo)(u)(r)
    Replace: \1\3

The above example will replace all instances of `Colour` with `Color`.

Search functionality is also provided for the filesystem through `Find > File Search`.

## Debugging

LiteIDE uses Delve for Go debugging. Set debugger flags in **Build and Run > Debug**.

## Keybord Mapping Scheme
You can modify the shortcut keys used for all of LiteIDE's features.  Open `View > Options > General > Keyboard Shortcuts` to modify the hotkeys.  Double click on the shortcut in the list to edit it, and press `Apply` to apply the changes.

Shortcut keys must follow a specific format.  You can separate items using a comma (`,`) to form an AND relationship (i.e. both shortcuts must be pressed to activate the item).  Separate items with a semicolon (`;`) to form an OR relationship (i.e. any of the shortcuts will activate the item).  This is normally what you want.

Examples:
* `Ctrl+B`
* `Ctrl+Shift+B`
* `Ctrl+K,Ctrl+U`
* `Ctrl+Y;Ctrl+Shift+Z`
