# LiteIDE X

[English](README.md)

LiteIDE X 是面向 Linux、Windows 和 macOS 的轻量级 Go IDE。本项目基于 [visualfc 的 LiteIDE](https://github.com/visualfc/liteide)，精简了传统 IDE 的功能，集中维护 Go 开发的基本流程，并引入可选的 AI 助手。

- **编辑与跳转。** 支持 Go 语法高亮、保存时格式化、跨文件搜索和跨模块定义跳转。随附的 gopls 按需启动，提供补全、引用查询和重命名。
- **构建、运行与调试。** 一键编译运行 Go 项目、执行包测试，并在工作区查看输出。支持 Go 模块、工作区、vendor 依赖和 GOPATH 项目。调试使用 [Delve](https://github.com/go-delve/delve)。
- **AI 助手。** 面板使用单独安装的 Codex CLI，可通过 ChatGPT 登录或接入 DeepSeek API。支持接续本地会话、切换项目、添加文件和图片，以及审批待执行的操作。

## 快速开始

先安装 [Go SDK](https://go.dev/doc/install)，再到[本仓库的发布页](https://github.com/PeterRK/lite-ide/releases)选择对应平台的包，或按[构建与安装指南](liteidex/resources/welcome/zh_CN/install.md)从源码构建。发布工作流使用 Qt 6.10.2 和 qmake，覆盖 Linux x86-64、Windows x86-64（MSVC）和 Apple 芯片的 macOS。

打开项目目录和其中的 Go 文件，选择 **编译 → 编译并运行**。可在 **设置 → 编辑器 → 代码辅助** 配置 gopls 或重试启动。

安装 Codex 后，从 **查看 → AI 助手** 打开面板。面板的项目选择器决定其工作目录。在 **设置 → AI 助手** 选择 Codex 可执行文件或填写 DeepSeek 密钥。

快捷键、面板布局、Go 环境和 AI 操作详见[使用指南](liteidex/resources/welcome/zh_CN/guide.md)。安装后也可以从 **帮助 → 起始页** 阅读内置文档。
