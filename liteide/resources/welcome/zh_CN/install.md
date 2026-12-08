# 构建与安装 LiteIDE

## 使用发布包

先安装 [Go SDK](https://go.dev/doc/install)，供项目格式化、构建和运行使用。再到[本仓库的发布页](https://github.com/PeterRK/lite-ide/releases)选择对应的包。

- **Linux x86-64**。运行 AppImage，或解压 `tar.gz` 后运行 `bin/liteide`。
- **Windows x86-64**。解压 ZIP 后，在解压目录运行 `bin\liteide.exe`。
- **Apple 芯片的 macOS**。解压 ZIP 后打开 `LiteIDE.app`。

## 从源码构建

使用 CMake 3.21 或更新版本、Ninja，以及 Qt 6 的 Qt Widgets、Core5Compat 和 Qt SVG。发布工作流使用 Qt 6.10.2。完整构建脚本使用 Go 1.27.0 或更新版本编译随附工具，首次构建可能需要联网获取 Go 模块。

### Ubuntu 26.04

在仓库根目录执行。

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-5compat-dev qt6-svg-dev
./scripts/build.sh
./build/package/liteide/bin/liteide
```

### macOS

安装 Xcode 或其命令行工具、ARM64 Qt 6 SDK 和 Go。使用单独安装的 Qt SDK 时，将 `QTDIR` 设为套件目录。

```sh
./scripts/build.sh
open build/package/liteide/LiteIDE.app
```

### Windows

使用 x64 MSVC 开发者命令提示符和 Qt 6 MSVC 套件。将 `QTDIR` 设为套件目录，确保能从 `PATH` 找到 `cmake`、`ninja` 和 `go`。

```bat
scripts\build.cmd
build\package\liteide\bin\liteide.exe
```

### BSD

安装系统的 Qt 6 开发库后运行 `./scripts/build.sh`。使用单独安装的 Qt SDK 时，可通过 `QTDIR` 指定。FreeBSD 的安装树在 `build/package/liteide`，OpenBSD 和 NetBSD 的安装树在 `build/package/liteide/local`。

### 仅编译 IDE

在仓库根目录执行以下命令。完整构建脚本会在 `build/package/liteide` 下补齐资源和 Go 工具，生成可运行的安装目录。

```sh
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake
```

## 按需安装的工具

使用 [Delve](https://github.com/go-delve/delve) 调试 Go，使用 [goimports](https://pkg.go.dev/golang.org/x/tools/cmd/goimports) 格式化并整理导入，或使用 [gomodifytags](https://github.com/fatih/gomodifytags) 编辑结构体标签。把所需工具加入 `PATH`。AI 助手需要单独安装 Codex CLI。
