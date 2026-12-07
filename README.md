<!-- Welcome to LiteIDE X -->

LiteIDE X
=========

![liteide-logo](liteidex/liteide-logo/liteide.png)

### Introduction

This lightweight, cross-platform Go IDE is based on [LiteIDE](https://github.com/visualfc/liteide). The fork removes many of the original IDE’s tools to focus on editing, navigating, and running Go projects. It also adds an optional [AI assistant](#ai-assistant).

本项目基于 LiteIDE，大幅精简了传统 IDE 功能，保留 Go 代码高亮、格式化、补全、跨模块跳转和一键编译运行，并引入可选的 AI 助手。

* Version: X38.4
* Upstream author: [visualfc](mailto:visualfc@gmail.com)

### Features

* **Edit and navigate.** Go syntax highlighting, format on save, quick file search, and project-wide find and replace. On-demand gopls provides completion, cross-module go-to-definition, find usages, and rename.
* **Build, run, and debug.** Build and run a project in one click, run tests with the Go SDK, or open the integrated terminal. Go modules, workspaces, vendoring, and legacy GOPATH projects are supported. Install [Delve](https://github.com/go-delve/delve) for debugging.
* **Work with an AI assistant.** Open a conversation in the right-hand panel for the selected project, attach source files or screenshots, and review proposed commands and file changes. The panel uses a separately installed Codex CLI and supports ChatGPT sign-in and the DeepSeek API.

The fork removes FakeVim, bookmarks, the embedded Go Playground, and the SQLite editor. It also replaces the old gocode completion backend with gopls and drops Qt 4 and Qt 5 compatibility.

### Building with Qt 6

LiteIDE uses Qt Widgets and qmake. The CI builds Qt 6.10.2 for Linux, macOS and Windows.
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

The executable is written to `build/ide/bin/liteide`. For a runnable distribution
with resources and Go tools, see the [installation guide](liteidex/resources/welcome/en/install.md). The Go tools build requires Go 1.27.0 or newer. The [gopls version](scripts/gopls.version) is pinned.

Use **Run Current File** for a standalone Go example and **Build and Run** for a project.
Files saved in the former Go Playground can be opened from the `goplay` subdirectory of the
LiteIDE data directory.

### LiteIDE Command Line
	liteide [files|folder] [--local-setting] [--user-setting] [--reset-setting]

	--local-setting   force use local setting
	--user-setting    force use user setting
	--reset-setting   reset current setting ( clear setting file)	
	
### Go language service

LiteIDE includes gopls and respects the saved language service preference.
Use **Editor → Code Assistance** in LiteIDE's options to enable gopls or retry a failed startup.
For struct tag editing, install [gomodifytags](https://github.com/fatih/gomodifytags) separately and add it to PATH.

### AI Assistant

LiteIDE detects a separately installed Codex CLI on startup. Open **AI Assistant** on the right to start it for a conversation. If the panel is missing, open **File → Settings → AI Assistant** (on macOS, **LiteIDE → Settings**) to select the executable or detect it again.

The panel opens with the provider, model, reasoning effort, speed and approval mode from your Codex configuration. Choose **ChatGPT** to sign in through your browser, or **DeepSeek** to use an API key from the settings page or `DEEPSEEK_API_KEY`. Keys entered in settings last for the current LiteIDE session unless you choose to save them to the system credential store.

The project selector pins a working directory for the local assistant. Switching editor tabs leaves it pinned. Selecting another directory opens its history and starts Codex there with that project’s configuration. Opening a folder in LiteIDE does not grant it trust in Codex. The panel lists recent local Codex chats for the selected project and provider. Select a chat to reopen its messages and continue in the same thread. Use the history button to switch chats and the new-chat button to start another. For ChatGPT, hover over the connection selector to see the signed-in account.

Click the model name beside Send to select a model and adjust its reasoning effort with the slider. The panel remembers each model’s effort while the connection is open. For supported ChatGPT models, the lightning button toggles fast mode. DeepSeek offers Flash and Pro. Under **Approval mode**, choose **Ask me** for interactive requests or **Auto-review** to let Codex review requests. **No approval prompts** lets Codex work within its existing permissions. Changes take effect on the next message. Changing the connection starts a new conversation and leaves your Codex CLI defaults intact.

Click **+** to select source code, configuration files, logs, or images. To include selected code, select it in the editor, then right-click the prompt and choose **Insert editor selection**. Text attachments include the filename and the contents saved on disk when selected. UTF-8 and BOM-marked UTF-16/32 are supported. Models with image input also accept PNG, JPEG, WebP and pasted screenshots. You can send multiple attachments with or without a prompt. Expand a command or file change in the transcript to inspect its output or diff.

### Documents
* How to Install
[Build and installation](liteidex/resources/welcome/en/install.md)
* FAQ
[Feature guide](liteidex/resources/welcome/en/guide.md)
* 安装 LiteIDE
[构建和安装](liteidex/resources/welcome/zh_CN/install.md)
* FAQ 中文
[功能手册](liteidex/resources/welcome/zh_CN/guide.md)

### Upstream LiteIDE links

* LiteIDE Source code
<https://github.com/visualfc/liteide>
* Release downloads
    * <https://github.com/visualfc/liteide/releases/latest>
    * <https://sourceforge.net/projects/liteide/files>
    * [百度网盘](https://pan.baidu.com/s/1wYHSEfG1TJRC2iOkE_saJg)  密码:jzrc
* Google group
<https://groups.google.com/group/liteide-dev>
* Changes
<https://github.com/visualfc/liteide/blob/master/liteidex/deploy/welcome/en/changes.md>


### Support upstream LiteIDE

* https://visualfc.github.io/support
