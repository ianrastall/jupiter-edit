# JupiterEdit

Part of Titania. A text editor with the Text Utilities operations built in, for files of any size. One of the Jupiter editors (JupiterEdit, JupiterMD, JupiterHTML).

In early development: it opens, edits, undoes and saves one text file at a time, keeping its encoding and line endings. See [the suite plan](../jupiter-shared/docs/plan.md).

## Install

Run `JupiterEditSetup.exe` on 64-bit Windows 10 (1809 or later) or Windows 11. Setup installs for the current user without administrator rights and adds **JupiterEdit** to Start. To keep it on the taskbar, right-click the running icon and choose **Pin to taskbar**.

The CLI is installed beside the app:

```powershell
& "$env:LOCALAPPDATA\Programs\JupiterEdit\jupiteredit-cli.exe" --version
```

## Build

The document core and editor come from [jupiter-shared](../jupiter-shared). Until it is published, point the build at the working copy once per build folder:

```powershell
. D:\titania\toolchain\Enter-Toolchain.ps1
cmake --preset windows-msvc-release -DFETCHCONTENT_SOURCE_DIR_JUPITER_SHARED=D:/titania/jupiter-shared
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
.\installer\build.ps1
.\installer\test.ps1
```

`build\windows-msvc-release\bin` holds the app, the CLI, the C ABI DLL and the tests. Setup is written to `build\installer\JupiterEditSetup.exe`. See [architecture](docs/architecture.md), [handoff](HANDOFF.md) and [third-party dependencies](THIRD_PARTY.md). JupiterEdit is licensed under the [MIT License](LICENSE).
