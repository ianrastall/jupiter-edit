# Jupiter

Jupiter is a Windows text editor built with Titania. Open several documents in tabs, use regular expressions to find and replace text, choose file encodings and line endings, and reload files changed by other programs.

**1.0.0** adds sequential replacement. Press **Ctrl+H**, find XXX, click **Insert counter** and set the starting number, increment, width and format. Preview and replace in a selection, one tab or all open tabs. **Ctrl+J** adds the next occurrence to the selection and **Ctrl+Alt+J** selects them all. Macros can now include current-tab searches and replacements.

To record a keyboard macro, press **Ctrl+Shift+R** to start and stop, then **Ctrl+Alt+R** to replay. Use **Macro → Save recording** to name a macro and give it a shortcut. Repeat a macro across lines and undo the whole run with **Ctrl+Z**. **Macro → Keyboard shortcuts** customizes menu commands. **Alt+C** inserts text or a number sequence down a column.

For side-by-side editing, use **View → Side by side**. Open two tabs and press **Ctrl+\**. Pick a document above either pane, resize the split and switch sides with **F6**. **Ctrl+Alt+O** opens a folder, **Ctrl+Shift+J** searches the document outline, and **Alt+Left** and **Alt+Right** revisit previous locations.

[Download the latest Windows installer](https://github.com/ianrastall/jupiter-edit/releases/latest/download/JupiterSetup.exe) or read the [quick guide](docs/quick-guide.md).

Jupiter has a docked search preview for all open tabs, the current tab or one selection. Use **Ctrl+Shift+H** to preview and apply replacements and **Undo batch** to reverse the last batch. The Matches menu highlights or extracts matches and bookmarks matching lines.

Jupiter supports persistent draft names, pins and colors, a searchable Documents sidebar, group closes, named sessions and Save a copy. Double-click an unsaved tab to give it a name. Use **File → Close all unchanged** to clear clean tabs and keep pinned tabs and unsaved edits.

Jupiter restores your open tabs and unsaved text automatically. Close the whole window to keep a session. Closing an individual tab still asks about unsaved edits.

Jupiter includes automatic syntax highlighting and folding, bookmarks, folder search, 24 native transformations and the full December Text Utilities catalogue. **Ctrl+Shift+T** opens the Transform preview. **Ctrl+Shift+P** searches the 34 bundled tools and recipe workspace. See the [quick guide](docs/quick-guide.md).

The specialist Markdown, HTML/CSS and PGN workspaces remain planned. Homebase supports direct PGN editing through **Window → PGN Source** (Ctrl+7).

## Install

Run `JupiterSetup.exe` on 64-bit Windows 10 (1809 or later) or Windows 11. Setup installs for the current user without administrator rights and adds **Jupiter** to Start. To keep it on the taskbar, right-click the running icon and choose **Pin to taskbar**.

Setup keeps the existing `JupiterEdit` folder and installer identity for upgrades. Jupiter imports the earlier settings on first launch if its own settings are empty. The older Jupiter framework has separate applications in `Programs\Jupiter`.

The tool pages require the Microsoft Edge WebView2 Runtime. Network-backed tools describe their external services. The CLI is installed beside `Jupiter.exe`. Check its version with

```powershell
& "$env:LOCALAPPDATA\Programs\JupiterEdit\jupiter-cli.exe" --version
```

## Build

Start with Node 24, the [Text Utilities checkout](https://github.com/ianrastall/text-utils/tree/5e50d96f012055d632beb04c9c5f7a4661035def) at `D:/jupiter/text-utils` with npm dependencies installed, and the Microsoft.Web.WebView2 SDK 1.0.4314.35 in the local NuGet cache. To use different locations, pass `-DTEXT_UTILS_SITE=...` and `-DWEBVIEW2_ROOT=...` to CMake. The site build runs in a private staging copy. To refresh the bundle after changing the website source, run `node text-utils/pack.mjs D:/jupiter/text-utils build/text-utils` and relink the app. See [the web content exception](docs/titania-exceptions.md).

The document core and editor come from [jupiter-shared](https://github.com/ianrastall/jupiter-shared), fetched at the tag pinned in `CMakeLists.txt`. To build against a working copy, add `-DFETCHCONTENT_SOURCE_DIR_JUPITER_SHARED=D:/titania/jupiter-shared` to the configure command.

```powershell
. D:\titania\toolchain\Enter-Toolchain.ps1
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
.\installer\build.ps1
.\installer\test.ps1
```

`build\windows-msvc-release\bin` holds the app, the CLI, the C ABI DLL and the tests. Setup is written to `JupiterSetup.exe` in the repository root. See [architecture](docs/architecture.md), [handoff](HANDOFF.md) and [third-party dependencies](THIRD_PARTY.md). Jupiter is licensed under the [MIT License](LICENSE).
