<!-- 欢迎使用 LiteIDE X -->

LiteIDE X
=========

### 简介

_LiteIDE 是一个轻量级的开源跨平台 Go语言 IDE._

本分支集中维护 Go 代码高亮、格式化、补全、跨模块跳转和一键编译运行。
FakeVim 及其模式编辑命令和启动映射已移除。

* 版本: X38.4
* 作者: [七叶 (visualfc)](mailto:visualfc@gmail.com)

### 功能

* 核心功能
	* 系统环境管理
	* MIME类型管理
	* 可配置编译命令
	* 支持文件搜索替换和恢复
	* 快速打开文件、符号和命令
	* 插件系统
	
* 高级代码编辑器
	* 代码编辑支持 Go语言、Markdown 和 Golang Present
	* 快速代码导航工具
	* 语法高亮和配色方案
	* 代码完成
	* 代码折叠
	* 显示保存修订
	* 重读文件使用代码差异方式
	
* Go 语言支持
	* 支持 Go 模块、工作区、泛型、vendor 目录和旧版 GOPATH 项目
	* 逐条配置 Go 环境变量，按项目配置构建参数
	* 使用 Go SDK 保存时格式化、一键编译运行项目和执行测试
	* 按需启动 gopls，提供补全、跨模块跳转、查找用法和重命名
	* 当前文件符号跳转和 Go 包文档
	* 可通过 [gomodifytags](https://github.com/fatih/gomodifytags) 编辑结构体标签
	* 可通过单独安装的 [Delve](https://github.com/go-delve/delve) 调试
	
### 发布包

Qt 6 发布流程覆盖 Linux x86-64、Windows x86-64，以及 macOS arm64 和 universal2。

### LiteIDE 命令行
	liteide [files|folder] [--local-setting] [--user-setting] [--reset-setting]
	 
	--local-setting   强制使用本地配置
	--user-setting    强制使用用户配置
	--reset-setting   重置当前配置 ( 清除配置文件 )
	
### Go 语言服务

精简包随附 gopls，并沿用已保存的语言服务设置。可在「选项 → 编辑器 → 代码辅助」启用 gopls，或在启动失败后点击「重试 gopls」。兼容包额外随附 gocode、gotools 和 gomodifytags。

### 网址
* LiteIDE 主页
	* <http://liteide.org>
* 源代码下载
	* <https://github.com/visualfc/liteide>
* 发行版下载
	* <http://sourceforge.net/projects/liteide/files>
* Google用户组
	* <https://groups.google.com/group/liteide-dev>
* FAQ
	* <https://github.com/visualfc/liteide/blob/master/liteidex/deploy/welcome/zh_CN/guide.md>	
* 支持LiteIDE
	* <https://visualfc.github.com/support>
