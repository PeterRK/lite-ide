# LiteIDE Y

[English](README.md)

LiteIDE Y 是面向 Linux、Windows 和 macOS 的轻量级 Go IDE，专注于 Go 开发的基本流程，并提供可选的 AI 助手。

LiteIDE Y 基于 [visualfc（七叶）创建的 LiteIDE X](https://github.com/visualfc/liteide)。感谢[上游贡献者](docs/LiteIDE-X-contributors.txt)、译者和所有[参与 LiteIDE Y 开发的人](https://github.com/PeterRK/lite-ide/graphs/contributors)。

- **编辑与跳转。** 支持 Go 语法高亮、保存时格式化和跨文件搜索。外部语言服务器 gopls 按需启动，提供补全、跨模块跳转、引用查询和重命名。
- **构建、运行与调试。** 一键编译运行 Go 项目、执行包测试，并在工作区查看输出。支持 Go 模块、工作区和 vendor 依赖。调试使用 [Delve](https://github.com/go-delve/delve)。
- **AI 助手。** 面板使用单独安装的 Codex CLI，可通过 ChatGPT 登录或接入 DeepSeek API。支持接续本地会话、切换项目、添加文件和图片，以及审批待执行的操作。

## 快速开始

先安装 [Go SDK](https://go.dev/doc/install)，再到[本仓库的发布页](https://github.com/PeterRK/lite-ide/releases)选择对应平台的包，或按[构建与安装指南](docs/zh_CN/install.md)使用 CMake 和 Ninja 从源码构建。发布工作流使用 Qt 6.10.2，覆盖 Linux x86-64、Windows x86-64（MSVC）和 Apple 芯片的 macOS。

打开项目目录和其中的 Go 文件，选择 **编译 → 编译并运行**。

### 外部工具

- **Go SDK**。缺少 SDK 时仍可打开、编辑和搜索文件。找不到 `go` 时，事件记录会给出提示。编译、从源码运行和测试需要 `go`，标准 Go 格式化需要 `gofmt`。
- **gopls**。缺少时无法使用由语言服务器提供的 Go 补全、定义跳转和重命名等功能。装有 Go SDK 时仍可格式化、编译和测试。可在 **设置 → 编辑器 → 代码辅助** 指定可执行文件，或在自动查找失败时安装。
- **Delve**。缺少时无法调试 Go 程序。发起调试时若找不到 Delve，LiteIDE 会打开 **设置 → 构建与运行 → 调试器**，可在这里指定可执行文件或一键安装。
- **Codex CLI**。找不到可执行文件时，LiteIDE 会禁用 AI 助手，并隐藏 **查看** 菜单中的入口。可将 Codex 加入 `PATH`，或在 **设置 → AI 助手** 指定可执行文件，也可在这里填写 DeepSeek 密钥。随后从 **查看 → AI 助手** 打开面板，用项目选择器设置工作目录。

快捷键、面板布局、Go 环境和 AI 操作详见[使用指南](docs/zh_CN/guide.md)。

## 仓库目录

- `liteide/src/` 存放 IDE 主程序、内置组件和随包分发的辅助程序。
- `liteide/i18n/` 存放 Qt 翻译源文件。`liteide/resources/` 存放运行时资源，其中 `translations/` 保存编译好的语言包。
- `scripts/` 存放本地构建和打包入口。`packaging/` 存放各平台的打包文件。手动触发的 GitHub 构建和发布流程位于 `.github/workflows/`。
- `tests/smoke-ide/` 用于验证打包后的 IDE。`tools/` 存放图标生成、导出等维护工具。

本地构建脚本将 CMake 和 Ninja 的产物写入 `build/cmake/`，把可直接启动的安装树组装到 `build/package/liteide/`。
