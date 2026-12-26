# Text Utilities content host

The desktop window, menus, commands, document sessions, file handling and result controls remain native Qt. The Text Utilities dialog makes an exception to stack §1 for displaying the local interactive tool pages inside WebView2. The native editor never depends on the browser for ordinary editing.

The December site has 34 specialist tools, plus a recipe editor, and its built output contains 271 files totaling 24,760,544 bytes. The pages depend on web APIs for voice selection, canvas export, font previews and document rendering, and use the site's existing conversion libraries and workers. Hosting the same local pages keeps the behavior and data sets in sync. The host is created only on demand. The build uses the WebView2 SDK and the system Evergreen runtime.

Only packaged content runs at the virtual origin. The control exposes no native objects or web message handlers. Native controls explicitly push text and request results. Only the user can change a Jupiter document, and stale source revisions are rejected. External services remain subject to the individual tool's notices. The build strips site analytics.

## Editor panes and tool panels

The two editing panes share the same tab strip and use QSplitter in the central widget. The existing Documents and Search panels and the new Folders and Outline panels use QMainWindow docking. This is an exception to the Qt Advanced Docking System guidance in the Titania style specification. It keeps existing users’ saved panel positions and avoids a second dock manager in the same window.
