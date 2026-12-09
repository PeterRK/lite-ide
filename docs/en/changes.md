# Changes in this fork

- The workbench uses Qt 6, and the release workflow targets Linux x86-64, Windows x86-64 and Apple Silicon macOS.
- Go editing starts the external gopls server on demand. LiteIDE offers to install gopls and Delve when needed.
- Go project templates create modules. Go environment overrides and per-project build settings are managed from Settings and Build Configuration.
- Removed the project-specific GOPATH override and templates specific to GOPATH mode.
- Removed legacy project import, GDB/MI code, debugger selection, and the bundled shortcut scheme.
- The main menus focus on daily operations. Advanced commands are available in the command palette. Panels can be moved or collapsed independently.
- The optional AI assistant uses Codex CLI for local conversations with ChatGPT or DeepSeek.

See [this fork's releases](https://github.com/PeterRK/lite-ide/releases) for published changes and [upstream LiteIDE releases](https://github.com/visualfc/liteide/releases) for the project's earlier history.
