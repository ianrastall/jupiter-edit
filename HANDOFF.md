# Handoff

## Jupiter 1.0.0 · December 2026

Installed over 0.9.0. Ctrl+H opens the shared panel on the current tab. Ctrl+Shift+H opens it on all tabs. Use Insert counter to preview and replace placeholders in match order. Changing the tab order invalidates a continuous sequence. The [quick guide](docs/quick-guide.md) covers formatting, regex groups, multiple carets and recording searches. Ctrl+J adds an occurrence and Ctrl+Alt+J selects them all.

Replace next works on ordinary current-tab queries. Counters require Replace all. Each match receives one value even when the replacement repeats the placeholder. Multi-selection commands cap the number of selections at 5,000. Search previews stop at 100,000 matches and incomplete batches cannot apply. Search macros run in one document. Selections can scope a recorded Replace all. All-tabs actions remain outside the recording.

All ten CTest checks passed in Debug and Release. Tests cover the counter dialog, reordering tabs, continuous and independent sequences, zero-width regex matches, a long Unicode line, mixed endings, a byte-checked UTF-16LE save, typing at multiple selections, recorded searches after restart, and grouped undo. The interrupted-session test discards a window without the final save and verifies the restored checkpoint. It simulates interruption without killing an editor process.

For 24,000 matches in 12 tabs the final Release run took 58 ms for numbered preview on one worker, 10 ms to apply on the GUI thread and 4 ms for batch undo. The same run measured ordinary replacement at 39, 8 and 4 ms respectively. A six-step macro repeated over 1,000 rows took 35 ms with 2 ms for undo. Splitting two 2,000-line documents took 6 ms.

The in-place upgrade verified the executable against the tested build, Start identity and target, registered uninstaller version, all 34 tool pages and CLI version 1.0.0. Start shortcut checks passed in 430 ms for smoke, 1,324 ms for tools, 9,056 ms for sessions, 1,842 ms for search, 2,568 ms for panes and 1,085 ms for macros. The temporary clean-install test skips an existing installation.

## Jupiter 0.9.0 · December 2026

Installed over 0.8.0. Use Ctrl+Shift+R to start and stop recording, Ctrl+Alt+R to replay, and Macro → Save recording to name a macro and bind a shortcut. The Macro menu also manages saved macros and command shortcuts. Alt+C opens the column editor. The [quick guide](docs/quick-guide.md) includes a worked example.

Keyboard macros operate in one document with one ordinary selection. Paste reads the current clipboard. The last recording is temporary unless saved. The protected library sits beside the session directory and is independent of session recovery. The editor stops recording on tab changes and mouse clicks in the editor. File actions, mouse paths and dialogs are outside the recorded command set. See [architecture](docs/architecture.md) for limits.

All ten CTest checks passed in both Debug and Release. The isolated macro check covers keyboard shortcut dispatch, editing and navigation, Unicode, newline handling, saving through the dialog, conflict checks, reassignment, restart, repeat counts, a short last line, non-progress, one-step undo, tab changes, line deletion, rectangular editing and numbered columns crossing a tab. The Release run replayed a six-step macro over 1,000 rows on the GUI thread in 33 ms and undid the run in 2 ms. In the same run, previewing 24,000 matches in 12 tabs took 38 ms on a worker, applying took 8 ms and undo took 3 ms. Splitting two 2,000-line documents took 6 ms.

The temporary clean-install test avoids an existing installation. The in-place upgrade verified the installed binary against Release, the uninstaller version, the Start shortcut and its AppUserModelID. The installed Start entry passed smoke in 438 ms, tools in 1,238 ms, session in 8,871 ms, search in 1,047 ms, panes in 2,645 ms and macros in 975 ms. All 34 tool pages were present. The CLI reported 0.9.0.

## Jupiter 0.8.0 · December 2026

Installed over 0.7.0. The public upgrade path retains the JupiterEdit installer GUID, installation directory and Start identity. Use View → Side by side or Ctrl+\. Each side shows a different tab. F6 changes focus, Single view keeps all tabs, and the divider and orientation are remembered. A folder file can open next to the current document. See the [quick guide](docs/quick-guide.md).

All nine CTest checks passed in Debug and Release. The pane check exercises mouse focus, typing, undo, picker changes, linked and independent scrolling, swapping, stacking, reordering, closing and reopening, saving from a pane, folder navigation, outline and back/forward. The search check verifies both visible buffers during replacement and undo. Session manifests from 0.5 through 0.7 are accepted. The folder tree is read-only and the outline is a single-line heuristic capped at 5,000 entries.

On a standalone Release run splitting two approximately 2,000-line tabs on the GUI thread took 5 ms, including event processing. For 24,000 matches in 12 documents, preview on a single worker took 33 ms, applying the batch took 8 ms and undo took 3 ms. Under concurrent Debug build load these times were 14, 55, 18 and 7 ms respectively. The 18-tab session closed in 154 ms and reopened in 429 ms.

The temporary install/uninstall check skips existing installations. The in-place upgrade verified the installed binary, uninstaller version, shortcut target and AppUserModelID. The installed Start shortcut passed smoke in 440 ms, tools in 823 ms, session recovery in 7,832 ms, open-tab search in 1,206 ms and panes in 2,340 ms. The CLI reported 0.8.0. All 34 tools were present.

## Jupiter 0.7.0 · December 2026

Installed over 0.6.0. Use Ctrl+Shift+H, Ctrl+Alt+F or All tabs in the quick bar. Preview the replacement with Find all. Confirming edits the open buffers only. Undo batch is guarded by the recorded revisions. The dock supports a selection or the current tab, recent searches for this run, extended escapes, Qt regular expressions, colored marks, bookmarks and extracting matches. The quick bar still uses Rust regex. Folder search remains separate and read-only. See the [quick guide](docs/quick-guide.md).

All eight CTest checks passed in both Debug and Release. The view-model tests passed 123 assertions across 12 cases. Search tests covered literal, Unicode, mixed line endings, capture expansion, lookbehind, zero-width results, selection scope, invalid inputs, cancellation, stale documents, rearranged and closed tabs, dense matches and the 100,000-result cutoff. The GUI test included the Ctrl+Shift+H action, quick bar handoff, pinned drafts, a saved file, cancellation, no automatic disk writes, preview invalidation, batch undo, jumping to results, highlights, bookmark operations and extraction.

Release timings for 12 matching tabs of 2,000 repeated 16-byte CRLF lines each, plus five other tabs, were 33 ms for 24,000 matches, 8 ms to confirm and replace and 4 ms to undo. These times include UI event processing and exclude process startup. Dense replacements compact the edit span above 1,000 changes per tab. The installed Start shortcut passed smoke in 853 ms, the Text Utilities round trip in 807 ms, session checks in 10,227 ms and search checks in 925 ms. All 34 tools were present and the CLI reported 0.7.0.

## Jupiter 0.6.0 · December 2026

Installed over 0.5.0 in the existing per-user directory. Double-click an unsaved tab or use Alt+F2 to rename it. File and Tabs both offer Close all unchanged. It skips dirty, busy, pinned and externally conflicted tabs. The [quick guide](docs/quick-guide.md) covers the Documents sidebar, group closes, recent history, Save a copy, location commands and named sessions. Names of saved sessions live in QSettings. Their protected contents live separately from automatic recovery. A session opens alongside current tabs. Discarded text stays out of closed-tab history.

All seven CTest checks passed in Debug and Release. The view-model tests passed 81 assertions including migration of two drafts from a protected 0.5 fixture. The GUI check exercised the rename dialog, a Unicode title containing an ampersand, a named blank tab surviving a file open, restored colors and pins, filtering, close groups, clean and changed disk files, reopening, Save As, a separate copy and merging a named snapshot with active drafts.

On a standalone Release run the mixed 18-tab session closed in 174 ms and reopened in 319 ms. A close overlapping a backup took 168 ms. The three-tab test with a named draft, a pinned file and an edited file took 178 ms to close and 148 ms to reopen. Under concurrent Debug build load one 18-tab close took 1,529 ms. The installed Start shortcut passed smoke in 914 ms, tools in 802 ms and the complete session test in 8,348 ms, including the backup timer. All 34 tools were present. The CLI reported 0.6.0.

## Jupiter 0.5.0 · December 2026

Installed per user over 0.4.0. The Start shortcut still targets `Programs\JupiterEdit\Jupiter.exe`. Automatic tab recovery is on by default. Closing the window waits for the session to commit. Explicitly closing tabs retains the save prompts. A second launch forwards its files to the existing window. See the [quick guide](docs/quick-guide.md) and [architecture](docs/architecture.md).

All seven CTest checks passed in both Debug and Release. `app.session` used a temporary settings directory and five editor windows. The test corpus included 14 unsaved Unicode notes with mixed line endings, a blank tab, two changed files and a clean file. It exercised a keypress after the timer backup, a concurrent backup at close, moving tabs, selection, bookmarks, language override, missing and changed originals, retry after a failed write, explicit tab removal and disabling recovery. The store test covered large drafts, a damaged revision, preservation of readable drafts, failed publication and cleanup.

In the final Release test the 18 tabs closed in 245 ms and reopened in 401 ms. Closing with another backup in flight took 206 ms. The first design wrote each short note separately and once took 8,655 ms in the overlapping case. Packing short drafts into the protected manifest reduced disk traffic. These timings include event processing and exclude process startup. Installed Start checks took 899 ms for `--smoke-test`, 960 ms for `--check-tools` and 6,587 ms for `--check-session` including the wait for the three-second timer. The CLI reported 0.5.0 and all 34 tools were present.

Prior undo history does not persist. Crash recovery reaches the last completed snapshot. The local drafts are tied to the Windows profile. Window session recovery covers editor tabs only.

## Jupiter 0.4.0 · December 2026

Installed per user over 0.3.1 via `JupiterSetup.exe`. [Quick guide](docs/quick-guide.md) lists the keyboard commands, limits and all 34 tools. Text Utilities source snapshot 5e50d96. The site itself is unchanged.

The application uses the same Rust undo history for native and embedded operations. The TextTarget snapshot is scoped to a document and revision. WebView2 hosts packaged local pages on demand, with no native object access. The extra `--check-tools` check opens Case Converter, transfers Unicode text, sends its result to a second tab, and validates both tabs. Use the normal Windows Qt platform for it.

Checks on this machine passed all six CTest checks in Debug and Release, including folder masks, Unicode replacement, stale revisions and undo. All 42 website tests passed. The browser check loaded 34 pages plus the recipe editor with outside requests blocked. It exercised representative adapters, leaving external services unverified. The installed shortcut took 404 ms for `--smoke-test` and 810 ms for the Unicode round trip in `--check-tools` on a warm system. All 264 local content files matched their build copies.

Outstanding work includes unsaved-session recovery, very large file mode, full native and CLI coverage for the transformations, and more language-specific styling. The tool host requires an installed Evergreen runtime. Text Utilities 0.4.0 accepts up to 10 MB per transfer. A result that changes the line count uses the dominant newline. Search reads saved UTF-8 or BOM-marked files up to 32 MiB and shows up to 5,000 matching lines.

## Jupiter 0.3.1 · December 2026

Jupiter is the new name of the editor. The setup package is `JupiterSetup.exe`, the desktop executable is `Jupiter.exe` and the command line is `jupiter-cli.exe`. The installer keeps the original AppId, AppUserModelID and installation directory. The repository path and C ABI remain unchanged.

This release changes the product name. The current editing features are those of 0.3.0. See `D:\titania\jupiter-shared\docs\plan.md` for the planned workspaces and the boundary with Homebase. The next text milestone is the Transform pane.

Verification on this machine passed all six CTest checks in both Debug and Release. The temporary installation and uninstall passed. An in-place upgrade from 0.3.0 kept the previous window geometry and state byte for byte. The Jupiter Start shortcut launched the installed smoke test successfully, the CLI reported 0.3.1 and the uninstall entry uses Jupiter.

## 10 December 2026 · 0.3.0

The everyday-editor features of phase 2, built on jupiter-shared v0.2.0 (its `HANDOFF.md` describes the shared parts).

- **Documents in tabs.** New (Ctrl+N), Open… (several files), Open recent (ten, with Clear recent files), Close (Ctrl+W, or middle-click the tab), Close all, Save all. Files given on the command line or dropped on the window open in tabs; an open file is switched to; a file opened into an untouched Untitled replaces it. Next and Previous tab: Ctrl+Tab, Ctrl+Shift+Tab. Unsaved changes are asked about per document before closing it, Close all or exit.
- **Find and replace** in a bar under the editor: Find (Ctrl+F), Replace (Ctrl+H), Find next and previous (F3, Shift+F3, wrapping with a status message), match case, whole word, regular expression (`$1` in the replacement), "3 of 12", Replace, Replace all (one undo step). Matches are marked in the text.
- **Encodings and line endings.** Reopen with encoding and Save with encoding (UTF-8, UTF-8 with BOM, UTF-16 LE and BE, Windows-1252) from the File menu or the encoding button in the status bar; Convert line endings (CRLF, LF, CR) from the Edit menu or the line-endings button. Both are undoable.
- **Changes on disk.** A file changed by another program reloads at once if it has no unsaved edits; otherwise a strip above the editor offers Reload and Keep my version. A deleted file offers Save. Reload (F5) is undoable. Checked when the file watcher fires and when the window is activated.
- **View.** Word wrap (Alt+Z), Zoom in, out and reset (Ctrl+Plus, Ctrl+Minus, Ctrl+0; also Ctrl+wheel), Full screen (F11), Go to line (Ctrl+G). Word wrap and zoom are remembered.

Next: the Text Utilities tools and the CLI, planned in the suite plan's §4.6 and §4.7 (`D:\titania\jupiter-shared\docs\plan.md`) and released in the steps listed under its phase 2. The next step is the Transform pane with the line, case and quote operations, recipes, find in files, and `jupiteredit-cli run`, `recipe` and `find`.

Not done: find in files, the Transform pane, session restore, opening from Explorer into the running window (each launch is its own window), large-file mode, the editor's screen-reader interface. The icon is still the template's monogram.

## 10 December 2026 · 0.2.0

JupiterEdit edits one text file through jupiter-shared v0.1.0 (the suite plan's phase 1): the Rust document session owns the text and undo, and the Scintilla editor reports every action to it. File: New, Open…, Save, Save as…, Settings, Exit. Edit: Undo, Redo, Cut, Copy, Paste, Delete, Select all, also on the editor's context menu. The status bar shows the caret, the encoding and the line endings. Unsaved changes are asked about before New, Open and closing ("Save changes to notes.txt?": Save, Don't save, Cancel); a save in progress finishes before the window closes. A file given on the command line opens.

Encodings and line endings are kept as read (UTF-8 with or without BOM, UTF-16 LE/BE, Windows-1252); Save as keeps the encoding. There is no encoding choice in Save as yet.

Next (plan phase 2): tabs, recent files, find and replace, encoding choice on Save as, external-change notice and reload, find in files, the Transform pane. Before anyone relies on a screen reader: an accessibility interface for the editor (see jupiter-shared's `HANDOFF.md`). The icon is still the template's monogram.

## 9 December 2026 · 0.1.0

Created from the Titania template (titania-ui v0.7.0). The layers, tests and installer build; the app shows an empty main window with Settings and About.

One of the Jupiter editors; the suite plan is `D:\titania\jupiter-shared\docs\plan.md`. Nothing app-specific is built until jupiter-shared's phase 1 (document core and editor widget) is tagged. The icon is the template's monogram and needs replacing. The installer has not been built or tested.

## Performance

Record Release timings here for every heavy path: the command, the corpus, the thread count, and before and after numbers.

Opening, editing and saving are jupiter-shared's; its `HANDOFF.md` has the numbers (10 December 2026, Release): a 100 MB file of 1.3 million lines opens and loads in 0.40 s, a keystroke costs 0.29 ms and saving takes 0.29 s; a 5 MB single line opens in 69 ms with 48 ms keystrokes.

Search, replace and reload are jupiter-shared's too (its `HANDOFF.md`, 10 December 2026, Release, the same 100 MB file): a plain search in 67 ms, a regular expression with 15,582 matches in 120 ms, Replace all of 1.56 million matches in 1.07 s, converting the line endings in 1.0 s, reload after an append in 0.32 s.
