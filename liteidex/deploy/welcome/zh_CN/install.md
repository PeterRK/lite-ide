<!-- Install -->

# 安装 LiteIDE
## 先决条件
使用LiteIDE开发golang需要安装Go语言开发环境。

### Go
先要安装Go语言，详细情况请参看<http://golang.org/doc/install.html>. 
在安装LiteIDE之前一定要先安装Go语言。

## 安装二进制文件
<https://sourceforge.net/projects/liteide/>

### Windows
下载压缩包并解压至c:\盘

### Linux and MacOSX
下载压缩包并解压到/usr/local或者是$HOME

## 从源代码编译

本项目使用 Qt 6、Qt Widgets 和 qmake。编辑器依赖 Qt 6 Core5Compat，SVG 图片预览使用 Qt SVG。

### Ubuntu 26.04

从仓库根目录编译 IDE

```sh
sudo apt update
sudo apt install build-essential qt6-base-dev qt6-5compat-dev qt6-svg-dev
qmake6 -query QT_VERSION
mkdir -p build/qt6
(cd build/qt6 && qmake6 ../../liteidex CONFIG+=release && make -j4)
```

如需包含资源和 Go 工具的可运行目录，请安装 Go，再从仓库根目录执行。首次安装辅助工具需要网络。

```sh
cd build
./build_linux_qt6.sh
./liteide/bin/liteide
```

### macOS

安装 Qt 6 SDK 和 Go，把 Qt 6 的 `bin` 加入 PATH，然后执行

```sh
cd build
./build_macos_qt6.sh
open liteide/LiteIDE.app
```

### Windows

在与 Qt 6 SDK 匹配的 MSVC 开发者命令提示符中，设置 QTDIR 并将 Go 加入 PATH，再执行

```bat
cd build
build_windows_msvc_qt6.cmd
deploy_windows_qt6.cmd
liteide\bin\liteide.exe
```

### 构建精简包

执行上述 Qt 6 打包脚本前，将环境变量 `LITEIDE_LEGACY_GO_TOOLS` 设为 `0`。精简包包含 gopls 和本项目的 `liteide-go` 工具。配置中没有语言服务开关时，精简包默认按需启用 gopls。已保存的选择优先。

随包的 gopls 使用 `GOGC=60` 降低内存占用。Go 环境中显式设置的 `GOGC` 或 `GOMEMLIMIT` 优先。

兼容包附带 gocode、gotools 和 gomodifytags。如需在精简包中编辑结构体标签，可单独安装 `gomodifytags` 并将其加入 LiteIDE 的 PATH。

一键编译运行、测试当前包、测试全部包和测试当前文件使用 Go SDK。两种包都提供外部终端运行。缺少 gotools 时，包文档使用 `go doc`，查找用法和重命名使用 gopls。兼容包提供旧版查找范围。
在「选项 → 编辑器 → 代码辅助」中可启用 gopls。启动失败时可检查安装和 PATH，再点击「重试 gopls」。
