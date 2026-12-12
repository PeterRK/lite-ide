# Changes in this fork

- LiteIDE Y now has a separate user settings file and macOS bundle identifier. [User settings](guide.md) are migrated on first use. If saving fails during Build and Run, the running program and its output are preserved.
- Removed the Markdown formatting menus, Go struct tag dialogs and dedicated actions for coverage reports, code generation and dependency graphs. Markdown editing, highlighting and word wrap remain available.
- Only **Build and Run**, **Build Package** and **Test Package** keep default shortcuts among Go build commands. You can still find commands such as Run Current File and Test All Packages in the command palette and assign your own shortcuts. Bindings for removed commands no longer work.
- Custom build XML files now ignore `folder` and `separator` entries. Set `primary="true"` on an `action` to show it in the Build menu and toolbar.
- The workbench uses Qt 6, and the release workflow targets Linux x86-64, Windows x86-64 and Apple Silicon macOS.
- Go editing starts the external gopls server on demand. LiteIDE offers to install gopls and Delve when needed.
- Go project templates create modules. Go environment overrides and per-project build settings are managed from Settings and Build Configuration.
- Removed the project-specific GOPATH override and templates specific to GOPATH mode.
- Removed legacy project import, GDB/MI code, debugger selection, and the bundled shortcut scheme.
- The main menus focus on daily operations. Advanced commands are available in the command palette. Panels can be moved or collapsed independently.
- The optional AI assistant uses Codex CLI for local conversations with ChatGPT or DeepSeek.

See [this fork's releases](https://github.com/PeterRK/lite-ide/releases) for published changes and [upstream LiteIDE releases](https://github.com/visualfc/liteide/releases) for the project's earlier history.
