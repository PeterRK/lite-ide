# 本分支的改动

- LiteIDE Y 使用独立的用户配置文件和 macOS 应用标识。首次使用时会迁移[用户设置](guide.md)。重新编译运行时，如果文件保存失败，原程序会继续运行并保留输出。
- 已移除 Markdown 排版菜单、Go 结构体标签对话框，以及覆盖率报告、代码生成和依赖图等专用入口。Markdown 仍支持编辑、高亮和自动换行。
- Go 编译命令中仅编译并运行、编译包和测试包保留默认快捷键。仍可在命令面板查找运行当前文件、测试所有包等操作并自行绑定快捷键。已移除命令的旧绑定不再生效。
- 自定义构建 XML 中的 `folder` 和 `separator` 项会被忽略。要让命令显示在编译菜单和工具栏，请在对应的 `action` 上设置 `primary="true"`。
- 工作区已迁移到 Qt 6。发布工作流覆盖 Linux x86-64、Windows x86-64 和 Apple 芯片的 macOS。
- 按需启动外部 gopls 语言服务器。缺少 gopls 或 Delve 时可在 LiteIDE 中安装。
- Go 项目模板会创建模块。通过设置和编译配置管理 Go 环境覆盖值及项目构建参数。
- 已移除项目专用 GOPATH 覆盖和旧的 GOPATH 模式专用模板。
- 已移除旧项目导入、GDB/MI 残留代码、调试器切换和随包快捷键方案。
- 主菜单集中展示日常操作，高级命令在命令面板中查找。各面板可单独移动和折叠。
- 可选的 AI 助手通过 Codex CLI 使用 ChatGPT 或 DeepSeek，支持接续本地会话。

本分支的发布记录见[本仓库的发布页](https://github.com/PeterRK/lite-ide/releases)，早期项目历史见[上游 LiteIDE 发布页](https://github.com/visualfc/liteide/releases)。
