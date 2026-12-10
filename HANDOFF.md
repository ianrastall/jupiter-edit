# Handoff

## 10 December 2026 · 0.2.0

JupiterEdit edits one text file through jupiter-shared v0.1.0 (the suite plan's phase 1): the Rust document session owns the text and undo, and the Scintilla editor reports every action to it. File: New, Open…, Save, Save as…, Settings, Exit. Edit: Undo, Redo, Cut, Copy, Paste, Delete, Select all, also on the editor's context menu. The status bar shows the caret, the encoding and the line endings. Unsaved changes are asked about before New, Open and closing ("Save changes to notes.txt?": Save, Don't save, Cancel); a save in progress finishes before the window closes. A file given on the command line opens.

Encodings and line endings are kept as read (UTF-8 with or without BOM, UTF-16 LE/BE, Windows-1252); Save as keeps the encoding. There is no encoding choice in Save as yet.

**jupiter-shared is not on GitHub yet.** The pinned `GIT_TAG v0.1.0` exists only in `D:\titania\jupiter-shared`, so configure with `-DFETCHCONTENT_SOURCE_DIR_JUPITER_SHARED=D:/titania/jupiter-shared` until it is pushed.

Next (plan phase 2): tabs, recent files, find and replace, encoding choice on Save as, external-change notice and reload, find in files, the Transform pane. Before anyone relies on a screen reader: an accessibility interface for the editor (see jupiter-shared's `HANDOFF.md`). The icon is still the template's monogram.

## 9 December 2026 · 0.1.0

Created from the Titania template (titania-ui v0.7.0). The layers, tests and installer build; the app shows an empty main window with Settings and About.

One of the Jupiter editors; the suite plan is `D:\titania\jupiter-shared\docs\plan.md`. Nothing app-specific is built until jupiter-shared's phase 1 (document core and editor widget) is tagged. The icon is the template's monogram and needs replacing. The installer has not been built or tested.

## Performance

Record Release timings here for every heavy path: the command, the corpus, the thread count, and before and after numbers.

Opening, editing and saving are jupiter-shared's; its `HANDOFF.md` has the numbers (10 December 2026, Release): a 100 MB file of 1.3 million lines opens and loads in 0.40 s, a keystroke costs 0.29 ms and saving takes 0.29 s; a 5 MB single line opens in 69 ms with 48 ms keystrokes.
