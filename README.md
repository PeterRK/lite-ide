# LiteIDE X

[简体中文](README.zh-CN.md)

LiteIDE X is a lightweight Go IDE for Linux, Windows and macOS. This fork of [LiteIDE by visualfc](https://github.com/visualfc/liteide) pares down the workbench to core Go development tasks and adds an optional AI assistant.

- **Edit and navigate.** Use Go syntax highlighting, format on save, search across files, and jump to definitions across modules. The bundled gopls starts on demand and provides completion, references and renames.
- **Build, run and debug.** Build and run a Go project with one shortcut, run package tests, and inspect output in the workbench. LiteIDE works with Go modules, workspaces, vendored dependencies and GOPATH projects. Debugging uses [Delve](https://github.com/go-delve/delve).
- **Work with an AI assistant.** The optional panel uses a separately installed Codex CLI with ChatGPT sign-in or a DeepSeek API key. It supports local session history, project switching, file and image attachments, and interactive review of proposed actions.

## Get started

Install the [Go SDK](https://go.dev/doc/install), then use a package for your platform from the [fork's releases](https://github.com/PeterRK/lite-ide/releases) or follow the [build and installation guide](liteidex/resources/welcome/en/install.md). The release workflow targets Linux x86-64, Windows x86-64 with MSVC, and Apple Silicon macOS. It uses Qt 6.10.2 and qmake.

Open a project folder and a Go file, then choose **Build → Build and Run**. Use **Settings → Editor → Code Assistance** to configure gopls or retry a failed launch.

If Codex is installed, open **View → AI Assistant**. The assistant's project selector determines its working directory. Use **Settings → AI Assistant** to select the Codex executable or enter a DeepSeek key.

See the [user guide](liteidex/resources/welcome/en/guide.md) for keyboard shortcuts, panel layout, Go environment settings and AI controls. In an installed copy, open **Help → Welcome** to read the bundled guides.
