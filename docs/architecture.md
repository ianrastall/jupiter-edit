# JupiterEdit architecture

| Target | Links | Responsibility |
| --- | --- | --- |
| `core` | Standard library | Domain model, formats and long-running work |
| `core_c` | `core` | Versioned C ABI (`jupiteredit_c.dll`) for consumers outside this repository |
| `cli` | `core` | `jupiteredit-cli` for headless operations and benchmarks. Planned to become a Rust binary running the Text Utilities operations on files and folders (suite plan §4.7). |
| `viewmodels` | `core`, `jupiter::viewmodels`, Qt Core and Gui | `MainViewModel`: the open documents (`jupiter::WorkspaceViewModel`), recent files, window title and status |
| `app` | `viewmodels`, `jupiter::editor`, `titania::ui`, Qt Widgets | The `JupiterEdit.exe` desktop app: the main window around `jupiter::DocumentTabs` and `jupiter::FindBar`, its menus and status bar |

The document core (Rust, through `jupiter/core.h`), the document view model and the Scintilla editor are jupiter-shared's, fetched at a pinned tag (`CMakeLists.txt`). This repository holds only JupiterEdit's own interface and, later, its own operations. The Rust session owns the text and the undo history; the editor reports every user action to it and applies the edits it returns.

Add `services` (Qt Core, child processes and downloads) when the app first needs one. The app's AppUserModelID is `Titania.JupiterEdit`. Settings live under `HKCU\Software\Titania\JupiterEdit`.

## Tests

| Test | Covers |
| --- | --- |
| `core.version` | The Qt-free core |
| `c_abi.version` | The C ABI from a C caller |
| `cli.version` | The CLI reports the project version |
| `viewmodels.main` | The main view model, its window title and status, following the current tab, under `QCoreApplication` |
| `app.smoke` | The app starts offscreen, opens Settings and exits |
| `style.check` | `app` and `viewmodels` follow the Titania style rules |
