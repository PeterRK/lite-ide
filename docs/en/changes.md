# Changes in this fork

- The View menu groups navigation, panels and layout controls. The Find menu groups text search and code navigation. Find Next and Find Previous remain on the find bar. Line editing, folding and panel commands no longer have default shortcuts.
- The Edit menu places Organize Imports next to Format Code. Use the command palette to join lines or fold and unfold individual blocks.
- Find in Files and Find Usages now preview unsaved edits without saving open files. Changing line endings marks the file as modified until you save or revert the change.
- Run Benchmarks skips regular tests by default. Test Current File reports a skipped file when there are no runnable tests.
- Build and Run respects `-C`. Clean verifies custom outputs inside the build directory before removing them.
- Use `Ctrl+J` to show completions, `Ctrl+G` to go to a line, `F12` to go to a definition and `Shift+F12` to find usages. Existing custom bindings still work.
- LiteIDE Y now has a separate user settings file and macOS bundle identifier. [User settings](guide.md) are migrated on first use. If saving fails during Build and Run, the running program and its output are preserved.
- Removed the Markdown formatting menus and Go struct tag dialogs. Markdown editing, highlighting and word wrap remain available.
- During debugging, `F5` still continues execution after switching Go files. Keyboard settings warn about duplicate bindings and keep pending edits when you toggle **Hide standard commands**. The editor and document viewer now have independent zoom shortcuts.
- The **Build** menu now includes **Clean**, **Run Benchmarks** and **Test with Coverage**. **Run** groups the other ways to run a program. **Other Actions** groups commands for building and testing all packages, testing the current file, installation, code generation, checks and dependency management. See [keyboard shortcuts](shortcuts.html).
- In custom build XML, `primary="true"` puts a command at the top level of the Build menu and on the toolbar. `menu="main"` puts it at the top level only. Other visible commands are grouped by the `menu` attribute and default to More Commands. Legacy `folder` and `separator` entries are ignored.
- The workbench uses Qt 6, and the release workflow targets Linux x86-64, Windows x86-64 and Apple Silicon macOS.
- Go editing starts the external gopls server on demand. LiteIDE offers to install gopls and Delve when needed.
- Go project templates create modules. Settings now includes Go environment overrides and per-directory build parameters. The Build menu links directly to Build Configuration.
- Removed the project-specific GOPATH override and templates specific to GOPATH mode.
- Removed legacy project import, GDB/MI code, debugger selection, and the bundled shortcut scheme.
- The main menus focus on daily operations. Advanced commands are available in the command palette. Panels can be moved or collapsed independently.
- The optional AI assistant uses Codex CLI for local conversations with ChatGPT or DeepSeek.

See [this fork's releases](https://github.com/PeterRK/lite-ide/releases) for published changes and [upstream LiteIDE releases](https://github.com/visualfc/liteide/releases) for the project's earlier history.
