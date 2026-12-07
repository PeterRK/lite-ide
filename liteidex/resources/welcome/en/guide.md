<!-- Feature Guide -->

# LiteIDE Feature Guide

On macOS, open Settings from the LiteIDE application menu.

## Workspace layout

Folders occupy the left side and the AI Assistant opens on the right when Codex is available. Switch between build output, search results, logs, debug output and terminal below the editor. Reopen hidden panels from the View menu.

## Go Environment Variables

Open **File > Settings > Environment Variables > Go**. Add a name and value for each override. For example, set `GOROOT` to your Go installation and `GOMODCACHE` to the module cache directory. Multiple GOPATH directories use the platform path separator (`:` on Unix or `;` on Windows). Remove a row to inherit the environment or Go default. If you used a LiteEnv profile, enter the overrides you still need here. Use the adjacent LiteIDE page for LiteIDE variables.

LiteIDE terminal and external command overrides such as `LITEIDE_EXEC` are under **Environment Variables > LiteIDE**. Existing overrides are imported automatically when upgrading. Linux selects an available terminal, macOS uses Terminal, and Windows uses the system command interpreter (`ComSpec`).

## Quick Open

* View > Command Palette... (Ctrl+Shift+P) searches commands by name or ID.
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
LiteIDE File > Settings > Editor > Editing and Saving-> Use goimports instead of gofmt, for code format

This tool updates your Go import lines, adding missing ones and
removing unreferenced ones.

## Go code assistance

Go to **File → Settings → Editor → Code Assistance** to enable gopls. In a Go module or workspace it provides completion, go to definition, find references and rename.

## Editor display and file types

Set the default word wrap and whitespace display under `File > Settings > Editor > Display and Navigation`. Under **File Types**, each type can inherit the default wrap setting or override it. Tab width and indentation with spaces are also set there. **Edit > Convert Text** changes the document's text. To print the current text document or export it as PDF, use **File > Print and Export**.

## Build System
LiteIDE's build system is highly configurable, allowing you to define your own custom build actions using XML files.

### Configuring Build Actions
Use `Build > Build Configuration` to change a project's executable name, arguments, and build flags. Select **Show advanced parameters** for commands such as debugging and coverage.

Use `File > Settings > Build and Run > Build and Output` for output wrapping, scrolling, clearing, and line limits. Expand **Advanced settings** to open an XML command template. Restart LiteIDE after editing a template.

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
You can modify the shortcut keys used for all of LiteIDE's features.  Open `File > Settings > General > Keyboard Shortcuts` to modify the hotkeys.  Double click on the shortcut in the list to edit it, and press `Apply` to apply the changes.

Shortcut keys must follow a specific format.  You can separate items using a comma (`,`) to form an AND relationship (i.e. both shortcuts must be pressed to activate the item).  Separate items with a semicolon (`;`) to form an OR relationship (i.e. any of the shortcuts will activate the item).  This is normally what you want.

Examples:
* `Ctrl+B`
* `Ctrl+Shift+B`
* `Ctrl+K,Ctrl+U`
* `Ctrl+Y;Ctrl+Shift+Z`
