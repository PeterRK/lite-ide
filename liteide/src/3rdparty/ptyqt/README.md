# Pty-Qt in LiteIDE

LiteIDE uses Pty-Qt for its integrated terminal. The root CMake project builds
the `ptyqt` static library with ConPTY on Windows and Unix pseudo-terminals on
Linux, macOS and BSD.

Build the library from the LiteIDE repository root.

    cmake -S . -B build/cmake -G Ninja
    cmake --build build/cmake --target ptyqt

See [LICENSE](LICENSE) and the [upstream Pty-Qt project](https://github.com/kafeg/ptyqt).
