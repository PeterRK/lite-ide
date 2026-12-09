# 本分支的改动

- 工作区已迁移到 Qt 6。发布工作流覆盖 Linux x86-64、Windows x86-64 和 Apple 芯片的 macOS。
- 按需启动外部 gopls 语言服务器。缺少 gopls 或 Delve 时可在 LiteIDE 中安装。
- Go 项目模板会创建模块。通过设置和编译配置管理 Go 环境覆盖值及项目构建参数。
- 已移除项目专用 GOPATH 覆盖和旧的 GOPATH 模式专用模板。
- 已移除旧项目导入、GDB/MI 残留代码、调试器切换和随包快捷键方案。
- 主菜单集中展示日常操作，高级命令在命令面板中查找。各面板可单独移动和折叠。
- 可选的 AI 助手通过 Codex CLI 使用 ChatGPT 或 DeepSeek，支持接续本地会话。

本分支的发布记录见[本仓库的发布页](https://github.com/PeterRK/lite-ide/releases)，早期项目历史见[上游 LiteIDE 发布页](https://github.com/visualfc/liteide/releases)。
