LiteIDE
=======

### Introduction

_LiteIDE is a simple, open source, cross-platform Go IDE._

https://github.com/visualfc/liteide

### Install LiteIDE for ArchLinux

	$ makepkg -sri
### Build without compatibility tools

Run `LITEIDE_LEGACY_GO_TOOLS=0 makepkg -sri` to package gopls and `liteide-go`. The package uses gopls on demand when the profile has no saved language-server setting. The standard build also includes gocode, gotools, and gomodifytags.
