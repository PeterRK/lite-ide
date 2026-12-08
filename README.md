# LiteIDE Y

[简体中文](README.zh-CN.md)

LiteIDE Y is a lightweight Go IDE for Linux, Windows and macOS. This fork of [LiteIDE by visualfc](https://github.com/visualfc/liteide) pares down the workbench to core Go development tasks and adds an optional AI assistant.

- **Edit and navigate.** Use Go syntax highlighting, format on save, search across files, and jump to definitions across modules. The bundled gopls starts on demand and provides completion, references and renames.
- **Build, run and debug.** Build and run a Go project with one shortcut, run package tests, and inspect output in the workbench. LiteIDE works with Go modules, workspaces, vendored dependencies and GOPATH projects. Debugging uses [Delve](https://github.com/go-delve/delve).
- **Work with an AI assistant.** The optional panel uses a separately installed Codex CLI with ChatGPT sign-in or a DeepSeek API key. It supports local session history, project switching, file and image attachments, and interactive review of proposed actions.

## Get started

Install the [Go SDK](https://go.dev/doc/install), then use a package for your platform from the [fork's releases](https://github.com/PeterRK/lite-ide/releases) or follow the [build and installation guide](liteide/resources/welcome/en/install.md) to build with CMake and Ninja. The release workflow uses Qt 6.10.2 for Linux x86-64, Windows x86-64 with MSVC, and Apple Silicon macOS.

Open a project folder and a Go file, then choose **Build → Build and Run**. Use **Settings → Editor → Code Assistance** to configure gopls or retry a failed launch.

If Codex is installed, open **View → AI Assistant**. The assistant's project selector determines its working directory. Use **Settings → AI Assistant** to select the Codex executable or enter a DeepSeek key.

See the [user guide](liteide/resources/welcome/en/guide.md) for keyboard shortcuts, panel layout, Go environment settings and AI controls. In an installed copy, open **Help → Welcome** to read the bundled guides.

## Repository layout

- `liteide/src/` contains the IDE, its built-in components, and the helper programs shipped with the IDE.
- `liteide/i18n/` contains Qt translation sources. `liteide/resources/` contains runtime files, including the compiled translation catalogs under `translations/`.
- `scripts/` contains local build and staging entry points. `packaging/` contains platform-specific files. The manual GitHub build and release workflows live in `.github/workflows/`.
- `tests/smoke-ide/` checks the packaged IDE. `tools/` contains maintainer utilities, including icon generation and export.

The local build scripts put CMake and Ninja output in `build/cmake/` and stage the runnable installation in `build/package/liteide/`.
