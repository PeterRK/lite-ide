<!-- 功能手册 -->

# LiteIDE 功能手册

## 窗口样式设置
LiteIDE目前有两种窗口样式分离式和侧边栏式。

查看 → 选项 → 外观 → 主题与布局。


## Go 环境变量

打开「查看 → 选项 → 环境变量 → Go」，点击「添加」逐条填写名称和值。例如，用 `GOROOT` 指定 Go 安装目录，用 `GOMODCACHE` 指定模块缓存目录。GOPATH 的多个目录在 Unix 上用冒号分隔，在 Windows 上用分号分隔。移除一行后使用继承值或 Go 默认值。

终端和外部命令使用的 `LITEIDE_EXEC` 等变量在「环境变量 → LiteIDE」中配置。升级时会自动导入旧设置。Linux 自动选择可用的终端，macOS 使用 Terminal，Windows 使用系统命令解释器（`ComSpec`）。

## 快速打开窗口

* 快速打开 Ctrl+P
* 快速打开文档 Ctrl+Alt+P 或者在快速打开窗口输入 ~
* 快速跳转符号 Ctrl+Shift+O 或者在快速打开窗口输入 @
* 快速跳转到行  Ctrl+L 或者在快速打开窗口输入 :
* 获取帮助 在快速打开窗口输入 ?
	

## 交叉编译

在「环境变量 → Go」中设置目标系统 `GOOS` 和架构 `GOARCH`，再编译项目。移除这两项后，Go 使用本机目标。

## Go语言代码格式化
存盘时自动格式化	

### Goimports样式格式化
LiteIDE 查看 → 选项 → 编辑器 → 编辑与保存-> 使用Goimports代替gofmt进行代码格式化

这个工具自动更新您的Go语言import行，增加缺少的pkg和移除未引用的pkg。

## Gocode代码完成
Go语言代码完成使用gocode <https://github.com/nsf/gocode>，gocode的工作原理是从项目的依赖库.a文件中读取，所以不能代码完成时请更新项目的依赖库。

### 更新依赖库
更新当前项目的依赖库, 点击编译菜单或工具栏`Get`(go get)

### 自动更新依赖库
LiteIDE 查看->选项->Gocode-> 自动更新依赖库

## 编译系统
LiteIDE的编译系统是高度可配置的，可使用XML文件自定义生成相应的命令操作。

### 配置编译行为

要修改现有的编译选项，打开`查看 → 选项 → 构建与运行 → 构建`。你可以在这个目录中添加自己的图片来定义新的图标。双击一个XML文件进行编辑。每个XML文件都使用Mime格式定义了针对特定文件类型的相应操作。

内置构建动作见 [Go 源文件配置](../../litebuild/gosrc.xml) 和 [Go 模块配置](../../litebuild/gomod.xml)。

## Go文档查看

LiteIDE可使用godoc来输出需要Go文档并浏览。可以查看标准包文档或自定义包文档。打开使用`查看> Godoc文档查看`可以查看关于此的更多细节。


## 查找和替换

编辑器提供了搜索和替换功能，并支持正则表达式。例如：

    Find: (Colo)(u)(r)
    Replace: \1\3

The above example will replace all instances of `Colour` with `Color`.
上面的例子将取代`Colour`为`Color`

文件系统的搜索功能可通过 `查找 -> 文件搜索`实现.

## 调试

内置 Go 调试器使用 Delve。可在「构建与运行 → 调试」中设置调试器参数。

## 键盘映射
您可以修改用于LiteIDE所有的功能快捷键。打开 `查看 → 选项 → 常规 → 快捷键` 并修改快捷键。双击该快捷键列表进行编辑，然后按'应用'以执行更改。

快捷键必须遵循特定的格式。快捷键通常可以使用逗号（`，`）分隔，即按顺序按下对应的快捷键以启动功能。而定义支持多个快捷键则用分号（';'）进行分隔。

举例:
* `Ctrl+B`
* `Ctrl+Shift+B`
* `Ctrl+K,Ctrl+U`
* `Ctrl+Y;Ctrl+Shift+Z`
