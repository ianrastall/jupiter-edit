# Third-party dependencies

| Dependency | Use | License and upstream |
| --- | --- | --- |
| Qt 6.12.x | Core, Gui, Widgets, Concurrent, Network | LGPL-3.0. [Qt open-source licensing](https://www.qt.io/licensing/open-source-lgpl-obligations) |
| jupiter-shared v0.2.0 | Document core, view models, source editor, tabs and find bar | MIT. https://github.com/ianrastall/jupiter-shared |
| Scintilla 5.6.7, Lexilla 5.4.6 | Source editor, through jupiter-shared | Historical Permission Notice and Disclaimer. [scintilla.org](https://www.scintilla.org/) |
| ropey, encoding_rs, regex and the Rust standard library | The document core, through jupiter-shared (pinned by its `Cargo.lock`) | MIT, MIT OR Apache-2.0; encoding_rs also BSD-3-Clause |
| titania-ui v0.7.0 | Shared theme, settings, icons, build and installer tooling | The Unlicense |
| Microsoft.Web.WebView2 1.0.4314.35 | WebView2 loader for the Text Utilities dialog | Microsoft SDK license and notices in `text-utils/WebView2-LICENSE.txt` and `text-utils/WebView2-NOTICE.txt` |
| Text Utilities | Local tool pages, font files and recipes built from the 5e50d96 site checkout | See `text-utils/notices.txt` and `text-utils/editor-third-party-notices.txt` for bundled library notices |
| Catch2 v3 | Tests, through the vcpkg manifest | BSL-1.0. [Source](https://github.com/catchorg/Catch2) |
| vcpkg | Build-time dependency resolution | MIT. [Source](https://github.com/microsoft/vcpkg) |

Setup packages the Qt libraries as separate DLLs with the LGPL-3.0 and GPL-3.0 texts in `licenses`. The versioned Qt sources are available from the [Qt release archive](https://download.qt.io/archive/qt/6.12/). Setup also includes the x64 Microsoft Visual C++ runtime from the toolset's redistributable folder.
