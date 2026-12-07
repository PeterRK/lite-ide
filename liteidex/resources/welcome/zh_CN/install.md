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
./scripts/build.sh
./build/package/liteide/bin/liteide
```

### macOS

安装 Qt 6 SDK 和 Go，把 Qt 6 的 `bin` 加入 PATH，然后执行

```sh
./scripts/build.sh
open build/package/liteide/LiteIDE.app
```

### BSD

FreeBSD、OpenBSD 和 NetBSD 都从仓库根目录运行 `./scripts/build.sh`，使用系统的 Qt 6 qmake。FreeBSD 安装树位于 `build/package/liteide`，OpenBSD 和 NetBSD 位于其 `local` 子目录。可通过 `QMAKE` 指定 Qt 6 SDK。

### Windows

在与 Qt 6 SDK 匹配的 MSVC 开发者命令提示符中，设置 QTDIR 并将 Go 加入 PATH，再执行

```bat
scripts\build.cmd
build\package\liteide\bin\liteide.exe
```

### Go 开发工具

LiteIDE 随附 gopls，按需提供语义补全和跨模块跳转。liteide-go 辅助测试当前文件和外部终端运行。格式化、构建、测试及包文档使用 Go SDK。如需编辑结构体标签，可单独安装 gomodifytags 并加入 PATH。

在「编辑器 → 代码辅助」中启用 gopls。启动失败后，点击「重试 gopls」。随附的 gopls 默认使用 GOGC=60，Go 环境中显式设置的 GOGC 或 GOMEMLIMIT 优先。
