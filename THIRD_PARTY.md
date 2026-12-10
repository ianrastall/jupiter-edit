# Third-party dependencies

| Dependency | Use | License and upstream |
| --- | --- | --- |
| Qt 6.12.x | Core, Gui, Widgets | LGPL-3.0. [Qt open-source licensing](https://www.qt.io/licensing/open-source-lgpl-obligations) |
| jupiter-shared v0.2.0 | Document core, view models, source editor, tabs and find bar | MIT. https://github.com/ianrastall/jupiter-shared |
| Scintilla 5.6.7, Lexilla 5.4.6 | Source editor, through jupiter-shared | Historical Permission Notice and Disclaimer. [scintilla.org](https://www.scintilla.org/) |
| ropey, encoding_rs, regex and the Rust standard library | The document core, through jupiter-shared (pinned by its `Cargo.lock`) | MIT, MIT OR Apache-2.0; encoding_rs also BSD-3-Clause |
| titania-ui v0.7.0 | Shared theme, settings, icons, build and installer tooling | The Unlicense |
| Catch2 v3 | Tests, through the vcpkg manifest | BSL-1.0. [Source](https://github.com/catchorg/Catch2) |
| vcpkg | Build-time dependency resolution | MIT. [Source](https://github.com/microsoft/vcpkg) |

Setup packages the Qt libraries as separate DLLs with the LGPL-3.0 and GPL-3.0 texts in `licenses`. The versioned Qt sources are available from the [Qt release archive](https://download.qt.io/archive/qt/6.12/). Setup also includes the x64 Microsoft Visual C++ runtime from the toolset's redistributable folder.
