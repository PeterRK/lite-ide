# LiteIDE Y

[简体中文](README.zh-CN.md)

LiteIDE Y is a lightweight Go IDE for Linux, Windows and macOS. It focuses on core Go development tasks and includes an optional AI assistant.

LiteIDE Y is based on [LiteIDE X, created by visualfc](https://github.com/visualfc/liteide). We thank the [upstream contributors](docs/LiteIDE-X-contributors.txt), translators and everyone who contributes to [LiteIDE Y](https://github.com/PeterRK/lite-ide/graphs/contributors).

- **Edit and navigate.** Use Go syntax highlighting, format on save, and search across files. The external gopls language server starts on demand and provides completion, cross-module navigation, references and renames.
- **Build, run and debug.** Build and run a Go project with one shortcut, run package tests, and inspect output in the workbench. LiteIDE works with Go modules, workspaces, and vendored dependencies. Debugging uses [Delve](https://github.com/go-delve/delve).
- **Work with an AI assistant.** The optional panel uses a separately installed Codex CLI with ChatGPT sign-in or a DeepSeek API key. It supports local session history, project switching, file and image attachments, and interactive review of proposed actions.

## Get started

Install the [Go SDK](https://go.dev/doc/install), then use a package for your platform from the [fork's releases](https://github.com/PeterRK/lite-ide/releases) or follow the [build and installation guide](docs/en/install.md) to build with CMake and Ninja. The release workflow uses Qt 6.10.2 for Linux x86-64, Windows x86-64 with MSVC, and Apple Silicon macOS.

Open a project folder and a Go file, then choose **Build → Build and Run**.

### External tools

- **Go SDK.** LiteIDE can still open, edit, and search files without it. If `go` is missing, the event log reports it. Building, running from source, and testing require `go`. Standard Go formatting requires `gofmt`.
- **gopls.** Without it, language-server features such as Go completion, definition jumps, and rename are unavailable. Formatting, builds, and tests still work with the Go SDK. Use **Settings → Editor → Code Assistance** to select an executable or install gopls when automatic detection cannot find it.
- **Delve.** Without it, Go debugging is unavailable. If LiteIDE cannot find Delve when you start debugging, it opens **Settings → Build and Run → Debugger**, where you can select an executable or install Delve.
- **Codex CLI.** If LiteIDE cannot find the executable, it disables the AI assistant and hides its entry in the **View** menu. Install Codex on `PATH` or select its executable in **Settings → AI Assistant**, where you can also enter a DeepSeek key. Then open **View → AI Assistant** and use the panel's project selector to set its working directory.

See the [user guide](docs/en/guide.md) for keyboard shortcuts, panel layout, Go environment settings and AI controls.

## Repository layout

- `liteide/src/` contains the IDE, its built-in components, and the helper programs shipped with the IDE.
- `liteide/i18n/` contains Qt translation sources. `liteide/resources/` contains runtime files, including the compiled translation catalogs under `translations/`.
- `scripts/` contains local build and staging entry points. `packaging/` contains platform-specific files. The manual GitHub build and release workflows live in `.github/workflows/`.
- `tests/smoke-ide/` checks the packaged IDE. `tools/` contains maintainer utilities, including icon generation and export.

The local build scripts put CMake and Ninja output in `build/cmake/` and stage the runnable installation in `build/package/liteide/`.
