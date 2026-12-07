# Build the LiteIDE package for Arch Linux

The [LiteIDE fork](https://github.com/PeterRK/lite-ide) provides a Qt 6 build recipe for x86-64. Download the PKGBUILD attached to the intended [GitHub release](https://github.com/PeterRK/lite-ide/releases), extract it, and run the following in the directory containing it.

```sh
makepkg -si
```

The package build fetches the tagged source and Go module dependencies. Install the Go SDK to use LiteIDE for Go development.
