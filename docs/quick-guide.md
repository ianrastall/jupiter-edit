# Jupiter 1.0.0

Open **Jupiter** from Start. Try the following with a spare tab before working on a real file.

## Number each match

You can number placeholders anywhere, including several on one line. Try this in a spare tab.

~~~text
Introduction [XXX] and notes [XXX]
Background [XXX]
~~~

1. Press **Ctrl+H** for the current tab or **Ctrl+Shift+H** for all open tabs. Choose **Literal** and enter `XXX` in **Find**.
2. Clear **Replace with**. Type `section-` and click **Insert counter**. Leave **Start at** and **Increment** at 1. Set **Minimum width** to 3 and choose **Zeros**.
3. Choose **Insert**. The replacement field now contains `section-${counter}`. Check the three preview rows, then click **Replace all** and confirm.

~~~text
Introduction [section-001] and notes [section-002]
Background [section-003]
~~~

Choose **Undo batch** to reverse all affected tabs together. Files stay unchanged on disk until you save. **Counter settings** changes the sequence and refreshes the preview. Use **Find all** after changing the scope or search options.

- Use a negative increment to count down. A start of 10, increment of 5 and repeat count of 2 give 10, 10, 15, 15, 20. Choose decimal, hexadecimal, octal or binary. Pad short numbers with zeros or spaces.
- Matches count from the top of each document, in tab order. Check **Restart in each tab** for independent sequences. Reordering tabs invalidates a continuous sequence. Run **Find all** again to see the new order.
- You can type `${counter}` directly. Use it more than once in the same replacement to repeat the same number. Type `$${counter}` for the literal placeholder. The counter works in all three search modes. Use **Replace all** for counters so the applied numbers match the preview.
- In **Regular expression** mode, find `(Chapter )\d+` and replace with `$1${counter}` to renumber chapter headings while keeping the word Chapter. Use a numbered reference for any capture named `counter`.

## Edit several places together

Select text and press **Ctrl+J** to add the next exact occurrence. With just a caret, the first press selects the word. **Ctrl+Alt+J** selects all exact occurrences in the active tab. To select by pattern, run **Find all** and choose **Matches → Select matches in active tab**. These commands allow up to 5,000 selections.

Type to edit all selected places together, or use **Alt+C** to replace them with text or numbers in document order. **Edit → Add caret above** and **Add caret below** place an extra caret on the adjacent line. **Remove main selection** drops one selection and **Keep only main selection** returns to a single caret or range. Assign keys under **Macro → Keyboard shortcuts**.

## Record a macro and give it a shortcut

Try adding a semicolon to the end of each line in a list.

1. Put the caret on the first line. Press **Ctrl+Shift+R** or choose **Macro → Start recording**. A **Recording — Stop** button appears in the status bar.
2. Press **End**, type a semicolon, press **Down**, then **Home**. This edits the first line and leaves you on the second.
3. Press **Ctrl+Shift+R** again to stop. Press **Ctrl+Alt+R** to try the recording once on the next line. **Ctrl+Z** undoes that playback.
4. Choose **Macro → Save recording**. Enter a name such as *End lines with a semicolon*. Click the shortcut field and press an unused combination, or leave it blank. Choose **Save**. The macro appears at the bottom of the Macro menu and stays available after restarting Jupiter.
5. To finish the list, choose **Macro → Run multiple times**, select the saved macro or last recording, and choose a count or **Run to the end of the document**. One **Ctrl+Z** reverses the entire batch. Run to the end stops when the macro no longer makes progress toward the last line. Include a step such as **Down** in a line-by-line macro.

**Macro → Manage macros** lets you rename a macro, change or clear its shortcut, or delete it. **Macro → Keyboard shortcuts** lets you search menu commands, including transformations and Text Utilities. Select a command, press a combination in the shortcut field and choose **Assign**. You can also clear the binding or restore its default. Jupiter keeps standard shortcuts such as **Ctrl+S** reserved and flags conflicts.

Record with one caret or one ordinary selection. Jupiter captures keyboard edits, movement, selection and clipboard commands. Paste uses the clipboard at playback time. You can also record **Next**, **Previous**, **Replace next** and confirmed **Replace all** operations in the current tab, including regex and counter settings. A recorded **Replace all** scoped to a selection needs a selection on playback. Mouse positioning, all-tabs operations, file commands and tool windows are outside a recording. Clicking in the editor or changing tabs stops recording. A macro runs in the active document. With two panes open, focus the intended pane first.

Only explicitly saved macros survive a restart. They include typed text and recorded search and replacement expressions, so avoid recording sensitive information. Jupiter protects the library with your Windows account and stores it separately from tab recovery.

## Edit a column

Hold **Alt** and drag to select a rectangle, including space beyond short lines. Type to edit the rows together or press **Alt+C** for **Edit → Column editor**. Choose **Text** for a repeated value or **Numbers** to set a first number, increment and minimum digits. For example, 7, 2 and 3 produce 007, 009, 011.

A rectangle is replaced. With an ordinary selection, Jupiter inserts at its starting column on the selected lines. With just a caret, it inserts from that line through the end of the document. Short rows are padded with spaces. **Ctrl+Z** undoes the column operation in one step.

## Work on two documents side by side

1. Open two tabs and choose **View → Side by side**, or press **Ctrl+\**. With one tab open, Jupiter adds a blank one for you.
2. Choose a document from the list above each pane. Click in either editor to type there or press **F6** to switch panes. The selected tab and window title identify the active document. **Ctrl+S**, **Ctrl+F** and **Ctrl+Z** apply to that document.
3. Drag the divider to resize the panes. Under **View**, use **Swap panes**, **Stack panes vertically** or **Scroll panes together**. Linked scrolling follows the displayed line number. It does not compare file contents.
4. Click **Single view** above the document you want to keep in view, or press **Ctrl+\** again. Both tabs stay open. If you exit while split, tab recovery brings the pair back.

Each pane displays a different document. Picking the other pane’s document swaps sides. **Ctrl+Shift+H** still searches every open tab, including tabs outside the split.

## Open folders and navigate

- **Ctrl+Alt+O** opens a folder. Double-click a file in the tree or select it and click **Open beside current tab**. Filter by part of a filename or patterns such as `*.md; *.txt`. The folder picker remembers locations. **Forget** removes a location from that list and leaves the files alone.
- **Ctrl+Shift+J** opens the searchable document outline. Click a heading, declaration or paragraph to jump there. The outline recognizes common single-line patterns and shows up to 5,000 entries. It uses paragraph starts and occasional line numbers when it finds no headings.
- **Alt+Left** and **Alt+Right** go back and forward through tab switches and jumps within documents. The **View** menu reopens the Folders, Documents and Document outline panels.

## Search and replace across open tabs

1. Press **Ctrl+Shift+H** to replace or **Ctrl+Alt+F** to find. **Ctrl+F** and **Ctrl+H** open the same panel scoped to the current tab. Use **F3** and **Shift+F3** to move between matches. **Replace next** changes one ordinary match in the current tab.
2. Enter the text to find and its replacement. **All open tabs** includes pinned tabs, unsaved drafts and unsaved edits in files. Choose **Current tab** or **Selection** to narrow the search. Select one continuous range before searching a selection.
3. Click **Find all**. Enter moves to the next match in the current tab and previews other scopes. Check the proposed changes in the results panel. Brackets surround each match. Double-click a row to jump there. An empty replacement deletes matches.
4. Click **Replace all…** and confirm. Jupiter changes the open tabs and leaves files on disk alone. If you edit, open or close a tab after the preview, run **Find all** again.
5. Use **Undo batch** to reverse the latest batch together, before editing or closing any affected tab. You can also undo the replacement once per tab with **Ctrl+Z**. Save files when you’re happy with the result.

The panel keeps recent searches and replacements for this run. **Literal** treats punctuation as ordinary text. **Extended** understands `\r\n`, `\n`, `\t`, `\0` and `\\`. **Regular expression** supports lookarounds, capture groups, `$1`, `${name}` and `\1` in replacements. Use `$$` for a literal dollar sign. To change a line break of any kind into a tab, find `\R` and replace with `\t` in Regular expression mode. All three scopes use the same regex syntax.

**Matches** can copy matches, extract them to a new tab, highlight them in three colors or bookmark matching lines. Under **Edit → Bookmarks** you can copy, cut, remove, keep or invert bookmarked lines in the current tab. Highlights last for this run. Bookmarks are saved with the session.

The results panel shows up to 100,000 matches. Jupiter blocks batch actions on an incomplete preview. Narrow the scope or pattern to proceed. **Ctrl+Shift+F** still searches saved files in a folder separately.

## Name and organize your tabs

**Double-click an unsaved tab** or press **Alt+F2**. Enter a name such as *Chapter notes*. Jupiter keeps the name when you exit with tab recovery enabled. No file is created. Clear the name to restore the default label. When you save, Jupiter suggests the name and then shows the actual filename.

**File → Close all unchanged** closes clean files and empty untouched tabs. It leaves unsaved edits, pinned tabs, files with unresolved changes on disk and busy tabs alone. If every tab qualifies, one fresh blank tab remains. Pin a named blank tab to keep it.

Right-click a tab or open **Tabs** for more commands.

- **Pin tab** protects it from group closes in the Tabs menu. **File → Close all** and individual closes still include pinned tabs. **Tab color** changes the label to green, yellow or pink. Pins and colors survive a restart.
- **Find tab** (**Ctrl+Shift+O**) opens the Documents sidebar. Type part of a name or folder path, then press Enter. You can also open or hide the list with **View → Documents**.
- **Reopen closed tab** (**Ctrl+Alt+Shift+T**) reopens a file from disk. **Recently closed** keeps up to 40 entries for the current run, including named blank tabs. Discarded text cannot be recovered this way. **Ctrl+Shift+T** still opens Transform.
- **File location** opens a saved file’s folder or copies its name, full path or directory path. **File → Save a copy** writes the current text elsewhere without changing the tab’s save target or dirty state.

## Named sessions

Choose **File → Named sessions → Save session as** to keep a set of tabs, including unsaved drafts. Use **Open alongside current tabs** to bring those tabs back. An already open file keeps its current text. If the saved session also has a draft of that file, Jupiter opens the draft separately. Clean files always load from disk.

Named sessions stay as you saved them until you replace or delete them. They are independent of automatic recovery. Their contents are protected by your Windows account. Their names are visible in Jupiter’s settings. **Delete saved session** leaves open tabs and original files alone.

## Pick up where you left off

Leave your tabs open and **close the Jupiter window** with the window’s **×**, **Alt+F4**, or **File → Exit**. When you open Jupiter again, you’ll get your untitled notes and unsaved edits back in the same order. Jupiter remembers the active tab, selection, bookmarks and language overrides. An asterisk still means the text needs saving. Use **Ctrl+S** to write a document to a file.

- **Ctrl+W**, a tab’s **×**, and **File → Close all** remove tabs from the session. Jupiter asks about unsaved changes. Choosing **Don’t save** discards those changes.
- Files with no unsaved edits reopen from disk. When the original file changes or disappears, Jupiter restores unsaved edits in a separate **Recovered** tab. Use **Save As** to choose where to keep them.
- **File → Remember tabs and unsaved changes** is on by default. Turning it off clears the session backup, leaves your tabs open and brings back save prompts on exit. **Open last saved file list** opens only the saved paths from a previous exit.

While you work, Jupiter checks for changes every three seconds and keeps local recovery copies under `%LOCALAPPDATA%\Titania\Jupiter\session`, protected by your Windows account. Closing the window waits for a final backup. A crash can lose edits since the last completed backup. Save important files separately. Previous undo history and work still inside a Text Utilities dialog do not carry over.

## A quick test

Paste the following into a blank document.

```text
chapter 10
chapter 2
chapter 2
chapter 1
```

1. Press **Ctrl+Shift+T**, choose **Remove duplicate lines** and select **Apply**. With no selection, the operation uses the whole document.
2. Choose **Transform → Lines and spaces → Sort lines A–Z**. The preview should put chapter 2 before chapter 10. Apply it.
3. Press **Ctrl+Z** once to undo just the sort. Press it again to restore the duplicate.
4. Select a single line, press **Ctrl+Shift+P**, type **case** and open **Case Converter**. Choose **New tab** to keep the source intact.

## Everyday editing

| Task | Command |
| --- | --- |
| Find, replace, go to line | Ctrl+F, Ctrl+H, Ctrl+G |
| Find or replace across all open tabs | Ctrl+Alt+F or Ctrl+Shift+H |
| Find in files | Ctrl+Shift+F |
| Save all open files | Ctrl+Alt+S |
| Duplicate selection or current line | Ctrl+D |
| Cut or delete line | Ctrl+L or Ctrl+Shift+L |
| Add or remove a bookmark | Ctrl+F2 or click in the bookmark margin |
| Next or previous bookmark | F2 or Shift+F2 |
| Fold or expand all | Alt+0 or Alt+Shift+0 |
| Toggle word wrap | Alt+Z |
| Previous or next tab | Ctrl+Shift+Tab or Ctrl+Tab |
| Preview a transformation | Ctrl+Shift+T |
| Repeat the last applied transformation | Ctrl+Alt+T |
| Search all Text Utilities | Ctrl+Shift+P |

**Language** chooses highlighting by extension. Override it for an individual tab when needed. Automatic highlighting stops at 16 million bytes to keep large documents responsive. The **View** menu shows whitespace and line endings. **Edit → Indentation** controls tabs and spaces.

**Find in files** searches saved text on disk. Use a semicolon between masks, for example `*.md; *.txt`. Choose case sensitivity, regular expressions or subfolders. Double-click a result to jump to the line. The search shows up to 5,000 matching lines. It skips binary files, unsupported encodings and files larger than 32 MiB.

## Transform and Text Utilities

**Transform** previews 24 common operations in a native window. Line commands extend a selection to whole lines. Other operations use the exact selection. With no selection, they use the whole document. **Apply** creates one undo step. **Repeat last transformation** runs the last applied command directly. For mixed line endings, line-count changes use the document’s dominant ending.

**Text Utilities** opens a working copy of your text. For tools with more than one input, choose a field and use **Send text**. For example, in **Text Diff Tool** send the original to the first field, then paste a second version into the other field. Choose a result and use **Copy**, **Insert at caret**, **New tab** or **Replace**. Replacement has a second preview. If the source changes while the tool is open, use **New tab**. Bring work back into Jupiter before closing a tool.

**Transform → Recipes** opens the local Text Utilities workspace. Chain steps, preview and apply the recipe there, then use the Jupiter controls to bring the current result back. Temporary tabs in that workspace are separate from Jupiter’s file tabs.

Tool transfers accept a single continuous selection or document up to 10,000,000 UTF-8 bytes. Choose a smaller range for a larger file. Embedded tools require Microsoft Edge WebView2. Most processing is local. IP lookup, archive searches, online voices, remote fonts and sitemap crawling can contact outside services. Review each tool’s notice before using it with private text.

## All 34 tools

**Write** includes Code Snippets & Templates, Line Operations, Lorem Ipsum Generator, Markdown Formatter, Markdown Previewer, Pretty Printer, Random Number Generator and Sequence Generator.

**Convert** includes Case Converter, Curly Quoter, Hashing & Encoding Tool, HTML Entity Encoder / Decoder, HTML Tag Remover, JSON Tools, Project Gutenberg Cleaner, Regex Extractor, Syntax Highlighter, Text Effects and Text to Speech.

**Inspect** includes Grateful Dead Archive Search, IP Info & System Details, Regex Tester, Text Diff Tool, Text Info and XML Sitemap Generator.

**Design** includes Clock Face Generator, Color Chooser, Color Combinations Tool, CSS Gradient Generator, CSS Unit Converter, Font Awesome Chooser, Font Chooser, Google Icons Chooser and Unicode Chooser.
