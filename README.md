# JupiterEdit

Part of Titania. A text editor with the Text Utilities operations built in, for files of any size. One of the Jupiter editors (JupiterEdit, JupiterMD, JupiterHTML).

In early development: documents in tabs, find and replace with regular expressions, a choice of encoding and line endings, and reload when a file changes on disk. See [the suite plan](https://github.com/ianrastall/jupiter-shared/blob/main/docs/plan.md).

## Install

Run `JupiterEditSetup.exe` on 64-bit Windows 10 (1809 or later) or Windows 11. Setup installs for the current user without administrator rights and adds **JupiterEdit** to Start. To keep it on the taskbar, right-click the running icon and choose **Pin to taskbar**.

The CLI is installed beside the app:

```powershell
& "$env:LOCALAPPDATA\Programs\JupiterEdit\jupiteredit-cli.exe" --version
```

## Build

The document core and editor come from [jupiter-shared](https://github.com/ianrastall/jupiter-shared), fetched at the tag pinned in `CMakeLists.txt`. To build against a working copy, add `-DFETCHCONTENT_SOURCE_DIR_JUPITER_SHARED=D:/titania/jupiter-shared` to the configure command.

```powershell
. D:\titania\toolchain\Enter-Toolchain.ps1
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
.\installer\build.ps1
.\installer\test.ps1
```

`build\windows-msvc-release\bin` holds the app, the CLI, the C ABI DLL and the tests. Setup is written to `JupiterEditSetup.exe` in the repository root. See [architecture](docs/architecture.md), [handoff](HANDOFF.md) and [third-party dependencies](THIRD_PARTY.md). JupiterEdit is licensed under the [MIT License](LICENSE).
