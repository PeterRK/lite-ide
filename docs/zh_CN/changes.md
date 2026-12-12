# 本分支的改动

- LiteIDE Y 使用独立的用户配置文件和 macOS 应用标识。首次使用时会迁移[用户设置](guide.md)。重新编译运行时，如果文件保存失败，原程序会继续运行并保留输出。
- 已移除 Markdown 排版菜单和 Go 结构体标签对话框。Markdown 仍支持编辑、高亮和自动换行。
- 调试中切换 Go 文件后，`F5` 仍用于继续。快捷键设置会提示重复绑定，切换“隐藏标准命令”会保留未应用的修改。编辑器和文档视图可分别设置字号快捷键。
- 编译菜单保留常用命令，并直接提供清理、运行 Benchmark 和覆盖率测试。其他运行方式放在“运行”子菜单，批量编译和测试、测试当前文件、安装、代码生成、检查和依赖管理放在“其他操作”。详见[常用快捷键](shortcuts.html)。
- 自定义构建 XML 中，`primary="true"` 的命令显示在编译菜单顶层和工具栏，`menu="main"` 的命令只显示在菜单顶层。其他可见命令按 `menu` 分组，未指定分组的放在“更多命令”。旧的 `folder` 和 `separator` 项会被忽略。
- 工作区已迁移到 Qt 6。发布工作流覆盖 Linux x86-64、Windows x86-64 和 Apple 芯片的 macOS。
- 按需启动外部 gopls 语言服务器。缺少 gopls 或 Delve 时可在 LiteIDE 中安装。
- Go 项目模板会创建模块。在设置中管理 Go 环境覆盖值和各目录的编译参数。编译菜单保留直达编译配置的入口。
- 已移除项目专用 GOPATH 覆盖和旧的 GOPATH 模式专用模板。
- 已移除旧项目导入、GDB/MI 残留代码、调试器切换和随包快捷键方案。
- 主菜单集中展示日常操作，高级命令在命令面板中查找。各面板可单独移动和折叠。
- 可选的 AI 助手通过 Codex CLI 使用 ChatGPT 或 DeepSeek，支持接续本地会话。

本分支的发布记录见[本仓库的发布页](https://github.com/PeterRK/lite-ide/releases)，早期项目历史见[上游 LiteIDE 发布页](https://github.com/visualfc/liteide/releases)。
