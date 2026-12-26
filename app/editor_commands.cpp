#include "main_window.hpp"
#include <QApplication>
#include <QKeyEvent>
#include "utilities.hpp"
#include <jupiter/source_editor.hpp>
#include <jupiter/document_tabs.hpp>
#include <titania/theme.hpp>
#include <ILexer.h>
#include <Lexilla.h>
#include <QActionGroup>
#include <QFileInfo>
#include <QMenuBar>
#include <QSettings>
#include <QTimer>
#include <array>

namespace
{
using jupiter::SourceEditor;
struct Language
{
    const char *title;
    const char *lexer;
    const char *extensions;
    const char *keywords;
};
constexpr Language languages[] = {
    {"Plain text", "", "txt log", ""},
    {"Bash", "bash", "sh bash zsh", "if then fi do done for in while case esac function else elif export return"},
    {"C and C++", "cpp", "c cc cpp cxx h hpp hxx",
     "alignas auto bool break case catch char class const constexpr continue default delete do double else enum "
     "explicit extern false float for friend if inline int long namespace new nullptr operator private protected "
     "public return short signed sizeof static struct switch template this throw true try typedef typename union "
     "unsigned using virtual void volatile while"},
    {"C#", "cpp", "cs csx",
     "abstract as async await base bool break case catch class const continue delegate do double else enum false "
     "float for foreach get if in int interface internal is lock long namespace new null object out override "
     "private protected public readonly ref return set static string struct switch this throw true try using var "
     "virtual void while"},
    {"CSS", "css", "css scss less",
     "background border color cursor display flex font height margin padding position width"},
    {"HTML", "hypertext", "html htm xhtml astro",
     "a article body button div footer form h1 h2 h3 head header html img input link main meta nav option p pre "
     "script section span style table td title tr ul li"},
    {"Java", "cpp", "java",
     "abstract boolean break case catch class continue default do double else extends false final float for if "
     "implements import int interface new null package private protected public return static switch this throw "
     "throws true try void while"},
    {"JavaScript and TypeScript", "cpp", "js ts mjs cjs jsx tsx",
     "async await break case catch class const continue default delete do else export extends false for from "
     "function if import in instanceof interface let new null of return static super switch this throw true try "
     "type typeof undefined var void while yield"},
    {"JSON", "json", "json jsonc jsonl", "false true null"},
    {"Markdown", "markdown", "md markdown mdown mkd", ""},
    {"PowerShell", "powershell", "ps1 psd1 psm1",
     "begin break catch class continue do else elseif end finally for foreach function if in param process return "
     "switch throw trap try until while"},
    {"Python", "python", "py pyw pyi",
     "False None True and as assert async await break case class continue def del elif else except finally for "
     "from global if import in is lambda match nonlocal not or pass raise return try while with yield"},
    {"Rust", "rust", "rs",
     "as async await break const continue crate dyn else enum extern false fn for if impl in let loop match mod "
     "move mut pub ref return self static struct super trait true type unsafe use where while"},
    {"SQL", "sql", "sql",
     "alter and as asc begin by case create database delete desc distinct drop else end from group having in index "
     "insert into is join left like limit not null on or order primary right select set table union update values "
     "where"},
    {"XML", "xml", "xml svg xsl xsd csproj xaml", ""},
    {"YAML", "yaml", "yaml yml", "true false yes no null"},
    {"Configuration", "props", "ini cfg conf properties toml", ""}};
sptr_t color(const QColor &c)
{
    return c.red() | (c.green() << 8) | (c.blue() << 16);
}
void highlight(SourceEditor *e)
{
    const auto manual = e->property("languageOverride").toString();
    const auto suffix = QFileInfo(e->document()->path()).suffix().toLower();
    const Language *language = languages;
    for (const auto &l : languages)
    {
        if ((!manual.isEmpty() && manual == l.title) || (manual.isEmpty() && e->document()->length() < 16000000 &&
                                                         QString(l.extensions).split(' ').contains(suffix)))
        {
            language = &l;
            break;
        }
    }
    if (e->property("activeLanguage").toString() == language->title)
        return;
    e->setProperty("activeLanguage", language->title);
    auto *lexer = *language->lexer ? CreateLexer(language->lexer) : nullptr;
    e->send(SCI_FOLDALL, SC_FOLDACTION_EXPAND);
    e->send(SCI_SETILEXER, 0, reinterpret_cast<sptr_t>(lexer));
    e->send(SCI_CLEARDOCUMENTSTYLE);
    e->send(SCI_SETMARGINWIDTHN, 2, lexer ? 14 : 0);
    if (!lexer)
        return;
    e->sends(SCI_SETKEYWORDS, 0, language->keywords);
    e->send(SCI_SETPROPERTY, reinterpret_cast<uptr_t>("fold"), reinterpret_cast<sptr_t>("1"));
    const auto p = e->palette();
    const auto accent = p.color(QPalette::Highlight).lighter(225);
    const auto green = QColor::fromRgba(titania::colors::success);
    const auto gold = QColor::fromRgba(titania::colors::warning);
    const auto coral = QColor::fromRgba(titania::colors::error);
    for (int i = 0; i < 32; i++)
    {
        const auto fg = i == 0                          ? p.color(QPalette::Text)
                        : i <= 2                        ? p.color(QPalette::PlaceholderText)
                        : (i == 4 || i == 8)            ? gold
                        : (i == 6 || i == 7 || i == 13) ? green
                        : (i == 10 || i == 12)          ? coral
                                                        : accent;
        e->send(SCI_STYLESETFORE, i, color(fg));
        e->send(SCI_STYLESETBOLD, i, (i == 5 || i == 11));
    }
    e->send(SCI_COLOURISE, 0, -1);
}

void toggleBookmark(SourceEditor *e, sptr_t line)
{
    e->send((e->send(SCI_MARKERGET, line) & 1) ? SCI_MARKERDELETE : SCI_MARKERADD, line, 0);
}
} // namespace

namespace jupiteredit::ui
{
void MainWindow::configureEditor(jupiter::SourceEditor *e)
{
    if (!e->property("configured").toBool())
    {
        e->setProperty("configured", true);
        e->send(SCI_CLEARCMDKEY, 'D' | (SCMOD_CTRL << 16));
        e->send(SCI_CLEARCMDKEY, 'L' | (SCMOD_CTRL << 16));
        e->send(SCI_CLEARCMDKEY, 'L' | ((SCMOD_CTRL | SCMOD_SHIFT) << 16));
        e->send(SCI_SETMARGINWIDTHN, 1, 14);
        e->send(SCI_SETMARGINMASKN, 1, 1);
        e->send(SCI_SETMARGINSENSITIVEN, 1, 1);
        e->send(SCI_MARKERDEFINE, 0, SC_MARK_BOOKMARK);
        e->send(SCI_MARKERSETBACK, 0, color(QColor::fromRgba(titania::colors::success)));
        e->send(SCI_SETMARGINTYPEN, 2, SC_MARGIN_SYMBOL);
        e->send(SCI_SETMARGINMASKN, 2, SC_MASK_FOLDERS);
        e->send(SCI_SETMARGINSENSITIVEN, 2, 1);
        e->send(SCI_SETAUTOMATICFOLD, SC_AUTOMATICFOLD_CLICK | SC_AUTOMATICFOLD_CHANGE | SC_AUTOMATICFOLD_SHOW);
        for (int marker = SC_MARKNUM_FOLDEREND; marker <= SC_MARKNUM_FOLDEROPEN; ++marker)
        {
            const int symbol =
                marker == SC_MARKNUM_FOLDER || marker == SC_MARKNUM_FOLDEREND
                    ? SC_MARK_ARROW
                    : (marker == SC_MARKNUM_FOLDEROPEN || marker == SC_MARKNUM_FOLDEROPENMID ? SC_MARK_ARROWDOWN
                                                                                             : SC_MARK_EMPTY);
            e->send(SCI_MARKERDEFINE, marker, symbol);
            e->send(SCI_MARKERSETBACK, marker, color(e->palette().color(QPalette::PlaceholderText)));
        }
        e->send(SCI_SETFOLDMARGINCOLOUR, 1, color(e->palette().color(QPalette::Window)));
        e->send(SCI_SETFOLDMARGINHICOLOUR, 1, color(e->palette().color(QPalette::Window)));
        connect(e, &ScintillaEditBase::marginClicked, e, [e](auto pos, auto, int margin) {
            if (margin == 1)
                toggleBookmark(e, e->send(SCI_LINEFROMPOSITION, pos));
        });
        connect(e->document(), &jupiter::DocumentViewModel::pathChanged, e, [e] { highlight(e); });
        connect(e->document(), &jupiter::DocumentViewModel::opened, e, [e] { highlight(e); });
    }
    QSettings settings;
    e->send(SCI_SETVIEWWS, settings.value("view/whitespace", false).toBool() ? SCWS_VISIBLEALWAYS : SCWS_INVISIBLE);
    e->send(SCI_SETVIEWEOL, settings.value("view/eol", false).toBool());
    e->send(SCI_SETVIRTUALSPACEOPTIONS, SCVS_RECTANGULARSELECTION);
    e->send(SCI_SETUSETABS, !settings.value("view/spaces", false).toBool());
    e->send(SCI_SETTABWIDTH, settings.value("view/tabWidth", 4).toInt());
    highlight(e);
}

void MainWindow::editorMenus(QMenu *edit, QMenu *view)
{
    auto *language = menuBar()->addMenu("&Language");
    auto *group = new QActionGroup(language);
    auto addLanguage = [this, language, group](QString name) {
        auto *a = language->addAction(name.isEmpty() ? "Automatic by extension" : name);
        a->setCheckable(true);
        group->addAction(a);
        connect(language, &QMenu::aboutToShow, a,
                [this, a, name] { a->setChecked(editor()->property("languageOverride").toString() == name); });
        connect(a, &QAction::triggered, this, [this, name] {
            auto *e = editor();
            e->setProperty("languageOverride", name);
            highlight(e);
        });
    };
    addLanguage({});
    language->addSeparator();
    for (const auto &l : languages)
        addLanguage(l.title);
    view->addSeparator();
    auto setting = [this](QMenu *menu, QString title, QString key) {
        auto *a = menu->addAction(title);
        a->setCheckable(true);
        a->setChecked(QSettings().value(key, false).toBool());
        connect(a, &QAction::toggled, this, [this, key](bool checked) {
            QSettings().setValue(key, checked);
            for (int i = 0; i < tabs_->count(); ++i)
                if (tabs_->editor(i)->isVisible())
                    configureEditor(tabs_->editor(i));
        });
    };
    setting(view, "Show spaces and tabs", "view/whitespace");
    setting(view, "Show line endings", "view/eol");
    view->addAction("Fold all", QKeySequence("Alt+0"), this,
                    [this] { editor()->send(SCI_FOLDALL, SC_FOLDACTION_CONTRACT); });
    view->addAction("Expand all", QKeySequence("Alt+Shift+0"), this,
                    [this] { editor()->send(SCI_FOLDALL, SC_FOLDACTION_EXPAND); });
    auto *indent = edit->addMenu("Indentation");
    setting(indent, "Insert spaces for Tab", "view/spaces");
    indent->addSeparator();
    auto *widths = new QActionGroup(indent);
    for (int width : {2, 4, 8})
    {
        auto *a = indent->addAction(QString("Tab width %1").arg(width));
        a->setCheckable(true);
        widths->addAction(a);
        a->setChecked(QSettings().value("view/tabWidth", 4).toInt() == width);
        connect(a, &QAction::triggered, this, [this, width] {
            QSettings().setValue("view/tabWidth", width);
            for (int i = 0; i < tabs_->count(); ++i)
                if (tabs_->editor(i)->isVisible())
                    configureEditor(tabs_->editor(i));
        });
    }
    edit->addSeparator();
    // Qt owns the customizable bindings. Enable the native key only during
    // dispatch, so SourceEditor flushes the edits before the action returns.
    auto editKey = [this, edit](QString name, Qt::Key key, Qt::KeyboardModifiers mods, unsigned id) {
        edit->addAction(name, QKeySequence(QKeyCombination(mods, key)), this, [this, key, mods, id] {
            auto *e = editor();
            if (!e)
                return;
            const auto flags = SCMOD_CTRL | (mods.testFlag(Qt::ShiftModifier) ? SCMOD_SHIFT : 0);
            const auto nativeKey = static_cast<int>(key) | (flags << 16);
            e->send(SCI_ASSIGNCMDKEY, nativeKey, id);
            QKeyEvent press(QEvent::KeyPress, key, mods);
            QApplication::sendEvent(e, &press);
            e->send(SCI_CLEARCMDKEY, nativeKey);
        });
    };
    editKey("Duplicate selection or line", Qt::Key_D, Qt::ControlModifier, SCI_SELECTIONDUPLICATE);
    editKey("Delete line", Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier, SCI_LINEDELETE);
    editKey("Cut line", Qt::Key_L, Qt::ControlModifier, SCI_LINECUT);
    auto *bookmarks = edit->addMenu("Bookmarks");
    bookmarks->addAction("Toggle bookmark", QKeySequence("Ctrl+F2"), this, [this] {
        auto *e = editor();
        toggleBookmark(e, e->caretLine() - 1);
    });
    for (bool next : {true, false})
    {
        bookmarks->addAction(next ? "Next bookmark" : "Previous bookmark", QKeySequence(next ? "F2" : "Shift+F2"),
                             this, [this, next] {
                                 auto *e = editor();
                                 const auto message = next ? SCI_MARKERNEXT : SCI_MARKERPREVIOUS;
                                 const auto at = e->caretLine() - 1;
                                 auto line = at == 0 && !next ? -1 : e->send(message, next ? at + 1 : at - 1, 1);
                                 if (line < 0)
                                     line = e->send(message, next ? 0 : e->lineCount() - 1, 1);
                                 if (line >= 0)
                                     e->goToLine(static_cast<int>(line) + 1);
                             });
    }
    bookmarks->addSeparator();
    int command = 0;
    for (const auto &label : {"Copy bookmarked lines", "Cut bookmarked lines", "Remove bookmarked lines",
                              "Keep only bookmarked lines", "Invert bookmarks"})
    {
        bookmarks->addAction(label, this, [this, command] { bookmarkCommand(command); });
        ++command;
    }
    bookmarks->addAction("Clear bookmarks", this, [this] { editor()->send(SCI_MARKERDELETEALL, 0); });
}
} // namespace jupiteredit::ui

#include <jupiteredit/folder_search.hpp>
#include <jupiteredit/main_view_model.hpp>
#include <QCheckBox>
#include <QFileDialog>
#include <QDir>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QtConcurrent/QtConcurrentRun>

void jupiteredit::ui::MainWindow::findFiles()
{
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Find in files — Jupiter");
    dialog->resize(880, 575);
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    auto *query = new QLineEdit(editor()->selectedLine());
    auto *folder = new QLineEdit(current().path().isEmpty() ? QSettings().value("find/folder").toString()
                                                            : QFileInfo(current().path()).absolutePath());
    auto *browse = new QPushButton("Browse…");
    auto *pathRow = new QHBoxLayout;
    pathRow->addWidget(folder, 1);
    pathRow->addWidget(browse);
    auto *filters = new QLineEdit(QSettings().value("find/masks", "*").toString());
    filters->setPlaceholderText("*.txt; *.md; *.html");
    form->addRow("Find", query);
    form->addRow("Folder", pathRow);
    form->addRow("File masks", filters);
    layout->addLayout(form);
    auto *options = new QHBoxLayout;
    auto *match = new QCheckBox("Match case");
    auto *regex = new QCheckBox("Regular expression");
    auto *deep = new QCheckBox("Include subfolders");
    deep->setChecked(true);
    auto *run = new QPushButton("Find");
    run->setDefault(true);
    auto *stop = new QPushButton("Stop");
    stop->setEnabled(false);
    options->addWidget(match);
    options->addWidget(regex);
    options->addWidget(deep);
    options->addStretch();
    options->addWidget(stop);
    options->addWidget(run);
    layout->addLayout(options);
    auto *table = new QTreeWidget;
    table->setRootIsDecorated(false);
    table->setUniformRowHeights(true);
    table->setHeaderLabels({"File", "Line", "Matching text"});
    table->setColumnWidth(0, 260);
    table->setColumnWidth(1, 65);
    layout->addWidget(table, 1);
    auto *info = new QLabel(
        "Search saved UTF-8 and BOM-marked text files up to 32 MB. Separate file masks with semicolons.");
    info->setTextFormat(Qt::PlainText);
    info->setWordWrap(true);
    layout->addWidget(info);
    connect(browse, &QPushButton::clicked, dialog, [=] {
        const auto path = QFileDialog::getExistingDirectory(dialog, "Search folder", folder->text());
        if (!path.isEmpty())
            folder->setText(path);
    });
    auto cancel = std::make_shared<std::atomic_bool>(false);
    connect(dialog, &QDialog::finished, dialog, [cancel] { cancel->store(true); });
    connect(stop, &QPushButton::clicked, dialog, [cancel] { cancel->store(true); });
    connect(run, &QPushButton::clicked, dialog, [=] {
        const FolderQuery args{folder->text(),     filters->text(),    query->text(),
                               match->isChecked(), regex->isChecked(), deep->isChecked()};
        QSettings().setValue("find/folder", args.path);
        QSettings().setValue("find/masks", args.masks);
        cancel->store(false);
        run->setEnabled(false);
        stop->setEnabled(true);
        info->setText("Searching files…");
        table->clear();
        auto *work = new QFutureWatcher<FolderResults>(dialog);
        connect(work, &QFutureWatcher<FolderResults>::finished, dialog, [=] {
            auto found = work->result();
            work->deleteLater();
            run->setEnabled(true);
            stop->setEnabled(false);
            if (!found.error.isEmpty())
            {
                info->setText(found.error);
                return;
            }
            const QDir base(args.path);
            table->setUpdatesEnabled(false);
            for (const auto &hit : found.hits)
            {
                auto *row = new QTreeWidgetItem(
                    table, {base.relativeFilePath(hit.path), QString::number(hit.line), hit.excerpt});
                row->setData(0, Qt::UserRole, hit.path);
                row->setToolTip(0, hit.path);
            }
            table->setUpdatesEnabled(true);
            info->setText(
                (cancel->load()    ? QString("Stopped. ")
                 : found.truncated ? QString("Showing the first 5,000 results. ")
                                   : QString()) +
                QString("%1 matching lines · %2 files searched · %3 skipped. Double-click to open a line.")
                    .arg(found.hits.size())
                    .arg(found.files)
                    .arg(found.skipped));
        });
        work->setFuture(QtConcurrent::run([args, cancel] { return searchFolder(args, *cancel); }));
    });
    connect(table, &QTreeWidget::itemActivated, dialog, [this](QTreeWidgetItem *row, int) {
        auto *doc = openFile(row->data(0, Qt::UserRole).toString());
        const auto line = row->text(1).toInt();
        auto go = [this, doc, line] {
            int index = viewModel_.workspace().indexOf(doc);
            if (index >= 0 && tabs_->editor(index))
                tabs_->editor(index)->goToLine(line);
        };
        if (doc->isOpening())
            connect(doc, &jupiter::DocumentViewModel::opened, this, go, Qt::SingleShotConnection);
        else
            go();
        raise();
        activateWindow();
    });
    dialog->show();
    query->selectAll();
    query->setFocus();
}
