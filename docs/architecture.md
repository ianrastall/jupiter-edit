# Jupiter architecture

| Target | Links | Responsibility |
| --- | --- | --- |
| `core` | Standard library | Domain model, formats and long-running work |
| `core_c` | `core` | Versioned C ABI (`jupiteredit_c.dll`) for consumers outside this repository |
| `cli` | `core` | `jupiter-cli` for headless operations and benchmarks. Planned to become a Rust binary running the Text Utilities operations on files and folders (suite plan §4.7). |
| `viewmodels` | `core`, `jupiter::viewmodels`, Qt Core and Gui | `MainViewModel`: the open documents (`jupiter::WorkspaceViewModel`), recent files, window title and status |
| `app` | `viewmodels`, `jupiter::editor`, `titania::ui`, Qt Widgets | The `Jupiter.exe` desktop app: the main window around `jupiter::DocumentTabs` and one search dock, its menus and status bar |

The document core (Rust, through `jupiter/core.h`), the document view model and the Scintilla editor are jupiter-shared's, fetched at a pinned tag (`CMakeLists.txt`). This repository holds only Jupiter’s own interface and, later, its own operations. The Rust session owns the text and the undo history; the editor reports every user action to it and applies the edits it returns.

Add `services` (Qt Core, child processes and downloads) when the app first needs one. The app's AppUserModelID is `Titania.JupiterEdit`. Settings live under `HKCU\Software\Titania\Jupiter`. On first launch the Titania settings importer copies the previous `JupiterEdit` values into an empty scope and preserves the original values.

## Tests

| Test | Covers |
| --- | --- |
| `core.version` | The Qt-free core |
| `c_abi.version` | The C ABI from a C caller |
| `cli.version` | The CLI reports the project version |
| `viewmodels.main` | The main view model, its window title and status, following the current tab, under `QCoreApplication` |
| `app.search` | Exercises the search panel, document edits, disk isolation, stale previews, marks, extraction and batch undo |
| `app.panes` | Checks split geometry, focus and editing, scrolling, restart, pane closure, folder opening, outline navigation and saving |
| `app.session` | Opens and closes real editor windows with a disposable profile, tests periodic and final recovery, changed and missing files, failed writes and clearing backups |
| `app.smoke` | The app starts offscreen, opens Settings and exits |
| `style.check` | `app` and `viewmodels` follow the Titania style rules |

## Panes and navigation

`app/panes.cpp` keeps the shared workspace as the source of document identity and tab order. Each pane borrows the editor and message strip from its tab page, returning them when the pane changes. A single active tab routes the menu, keyboard commands, status, search and Text Utilities. Closing one pane keeps its document open. Session format 0.8 adds the side of each visible tab and accepts the 0.5 and 0.6–0.7 layouts.

`app/navigation.cpp` exposes a read-only folder tree with filters. The outline worker scans text snapshots for common headings and declarations. The result is discarded if the source revision or current tab changes. Navigation history holds weak references to documents and skips closed tabs.

## Window sessions

`app/main.cpp` takes a profile lock. Subsequent launches pass requested files to that window over a local Qt socket. `app/editor_session.cpp` tracks the tab order, selection, view position, bookmarks and revision of each open document. It captures changed text on the GUI thread and sends snapshots to a worker. Closing waits for in-flight operations and a final commit. Failed final writes return the user to the editor.

`viewmodels/src/session_store.cpp` protects the versioned manifest and separate large drafts with Windows DPAPI. Notes up to 128 KiB share one atomic write up to 4 MiB total. A worker writes larger revisions before atomically replacing the manifest with QSaveFile, then removes obsolete revisions. If a read fails, Jupiter preserves the damaged folder and restores the readable tabs. If the folder cannot be moved, automatic writes stop.

Named tabs open through the shared document model. A matching saved text fingerprint and encoding allow applying a draft as one external edit. A changed or missing base yields an untitled recovery tab. The manifest contains no prior undo history.

## Organizing tabs

`app/tab_commands.cpp` owns the Tabs menu, the tab context menu and the Documents dock. The window keeps presentation metadata on each document. This lets titles, colors and pins follow a document when the tab order changes. Opening a file reserves a new tab when the active empty one has custom metadata. Save As hands the label back to the actual filename. Closed entries retain paths and view metadata only. A bulk close snapshots document identities and rechecks eligibility before closing.

The 0.6 manifest reader recognizes the 0.5 layout. Named sessions use the same protected storage under a sibling folder, with names indexed in QSettings. Open merges the saved tabs into the active window. Dirty collisions with already-open paths become detached drafts. Explicitly saving a copy uses an independent core document on a worker, preserving the original editor state.

## Search across open tabs

`app/search_panel.cpp` captures text on the GUI thread. The worker in `viewmodels/src/tab_search.cpp` receives only text, ranges, query options and a cancellation flag. The dock uses Qt regular expressions and converts UTF-16 positions to UTF-8 byte offsets incrementally. Ctrl+F and Ctrl+H use this dock for the current tab, including live previews, F3 navigation and single replacements. The same scanner powers search steps in macros. The table reads rows on demand. Partial previews cannot commit.

The replacement parser expands `${counter}` once per match in source order, before compacting edits. Repeated tokens use the same value. An unchanged match consumes an ordinal. When counting continuously, a reordered workspace invalidates the preview. A per-tab counter starts again at ordinal zero.

A batch binds each document through a QPointer, path and revision. It checks all targets before applying edits from the end of each document. Dense edits are compacted into one span. Each tab gets a single undo step through the shared core. Undo batch verifies all affected tabs before reversing any. Editing an unrelated tab after replacement does not prevent undo. The panel keeps history in memory only.

## Recorded edits and keyboard shortcuts

The Macro menu listens to Scintilla notifications on one source editor only during explicit recording. The recorder copies transient text immediately. The allowlist includes relative commands, owned text and four structured search operations. Recorded searches store the query, scope and formatting options. Replay scans the private buffer on a worker before changing it. Clipboard commands read or write the clipboard when run. The library uses the same atomic Windows user protection as recovery, in a separate versioned file beside the session folder. A worker reads and writes it. The interface installs a changed library only after the write succeeds.

Playback uses a private Scintilla buffer initialized with the source text, selection, indentation and line endings. The editor collects byte edits in execution order and checks the original revision before applying them as one document transaction. Long runs yield to a modal progress dialog and stop on cancellation. Run to end checks remaining lines after each pass. A recording is limited to 10,000 steps and 1 MiB of input. Playback is bounded by 250,000 commands, 100,000 edits and 32 MiB of changed bytes. Column editing uses visual columns and constructs bottom-up edits in a single transaction.

## Tool integration

The native menus and Scintilla commands live in `app/editor_commands.cpp`. The syntax selector uses Lexilla, briefly disables automatic highlighting for large inputs by selecting plain text, and allows manual overrides. Folder search runs on a worker and returns file paths, line numbers and excerpts. The UI owns cancellation.

`viewmodels/src/text_target.cpp` captures byte ranges and document revisions, computes native transformations, and applies external edits through the document session. The common preview uses a worker and discards older requests. `app/utilities.cpp` routes both native and packaged results through this path. `app/tool_page.cpp` hosts the local web resources. The site’s field adapters supply named inputs and outputs. The WebView2 controller is scoped to one tool dialog. See [the exception](titania-exceptions.md).
