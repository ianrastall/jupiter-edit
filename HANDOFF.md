# Handoff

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
