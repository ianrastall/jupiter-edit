#include "main_window.hpp"
#include "editor_session.hpp"
#include <jupiteredit/main_view_model.hpp>
#include <jupiter/document_tabs.hpp>
#include <jupiter/source_editor.hpp>
#include <QComboBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace jupiteredit::ui
{
namespace
{
struct Entry
{
    int line;
    QString name;
};
using Outline = QList<Entry>;
// Keep these single-line heuristics inexpensive on long source lines. A
// document without headings gets a list of its paragraphs instead.
Outline outlineOf(const QByteArray &data)
{
    const QRegularExpression heading(
        R"(^\s*(?:#{1,6}\s+.+|(?:class|struct|enum|interface|namespace|def|fn|function|func|sub|trait|module|impl|procedure|section|chapter|part)\s+.+|(?:export\s+)?(?:async\s+)?(?:def|function|class)\s+.+|(?:pub\s+)?(?:async\s+)?fn\s+.+|(?:create\s+(?:or\s+replace\s+)?(?:table|view|function|procedure))\s+.+|\[[^]]+\]\s*$|<h[1-6]\b[^>]*>.+|(?:[\w:*&<>]+\s+){1,5}[\w:]+\s*\([^;{}]*\)\s*(?:const\s*)?\{?\s*$))",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    Outline headings, paragraphs;
    int line = 1;
    bool newParagraph = true, fenced = false;
    for (qsizetype start = 0; start < data.size(); ++line)
    {
        auto end = start;
        while (end < data.size() && data[end] != '\n' && data[end] != '\r')
            ++end;
        const auto text = QString::fromUtf8(data.constData() + start, qMin<qsizetype>(end - start, 640)).trimmed();
        if (text.startsWith("```") || text.startsWith("~~~"))
            fenced = !fenced;
        if (!fenced && !text.isEmpty() && heading.match(text).hasMatch())
        {
            headings.append({line, text.left(180)});
            if (headings.size() >= 5000)
                break;
        }
        if (!text.isEmpty() && (newParagraph || (line - 1) % 100 == 0) && paragraphs.size() < 5000)
            paragraphs.append({line, text.left(130)});
        newParagraph = text.isEmpty();
        if (end < data.size() && data[end] == '\r' && end + 1 < data.size() && data[end + 1] == '\n')
            ++end;
        start = end + 1;
    }
    return headings.isEmpty() ? paragraphs : headings;
}
} // namespace

class Navigation final : public QObject
{
    using Doc = jupiter::DocumentViewModel;
    using Editor = jupiter::SourceEditor;
    struct Place
    {
        QPointer<Doc> doc;
        int line = 1;
    };
    MainWindow *window;
    jupiter::WorkspaceViewModel &ws;
    QDockWidget *folders, *outline;
    QComboBox *roots = new QComboBox;
    QFileSystemModel *files = new QFileSystemModel(this);
    QTreeView *tree = new QTreeView;
    QLineEdit *filter = new QLineEdit;
    QListWidget *list = new QListWidget;
    QTimer refresh;
    QPointer<Doc> listed;
    quint64 revision = 0;
    int sequence = 0;
    QList<Place> before, after;
    Place place;
    bool travelling = false;
    QAction *back, *forward;
    QList<QMetaObject::Connection> tracked;

  public:
    Navigation(MainWindow *w, QMenu *file, QMenu *view) : QObject(w), window(w), ws(w->viewModel_.workspace())
    {
        folders = new QDockWidget("Folders", w);
        folders->setObjectName("folderWorkspace");
        folders->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
        auto *pane = new QWidget;
        auto *layout = new QVBoxLayout(pane);
        auto *buttons = new QHBoxLayout;
        auto *add = new QPushButton("Open folder…");
        auto *remove = new QPushButton("Forget");
        remove->setToolTip("Remove this folder from the workspace list. Files stay on disk.");
        buttons->addWidget(add);
        buttons->addWidget(remove);
        layout->addLayout(buttons);
        roots->setAccessibleName("Workspace folder");
        roots->setObjectName("workspaceRoots");
        roots->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        roots->setMinimumContentsLength(12);
        layout->addWidget(roots);
        auto *mask = new QLineEdit;
        mask->setPlaceholderText("Filter files, e.g. *.md; *.txt");
        mask->setClearButtonEnabled(true);
        layout->addWidget(mask);
        files->setReadOnly(true);
        files->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
        files->setNameFilterDisables(false);
        files->setOption(QFileSystemModel::DontUseCustomDirectoryIcons);
        tree->setModel(files);
        tree->setObjectName("workspaceFiles");
        tree->setHeaderHidden(true);
        tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
        tree->setUniformRowHeights(true);
        tree->setSortingEnabled(true);
        tree->sortByColumn(0, Qt::AscendingOrder);
        tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        for (int col = 1; col < files->columnCount(); ++col)
            tree->hideColumn(col);
        tree->header()->setStretchLastSection(false);
        tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        tree->setVisible(false);
        layout->addWidget(tree, 1);
        auto *beside = new QPushButton("Open beside current tab");
        beside->setEnabled(false);
        connect(tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
                [this, beside](QModelIndex i) { beside->setEnabled(i.isValid() && !files->isDir(i)); });
        connect(beside, &QPushButton::clicked, this, [this] {
            const auto i = tree->currentIndex();
            if (i.isValid() && !files->isDir(i))
                window->openBeside(files->filePath(i));
        });
        layout->addWidget(beside);
        folders->setWidget(pane);
        w->addDockWidget(Qt::LeftDockWidgetArea, folders);
        folders->hide();
        const auto paths = QSettings().value("folders/paths").toStringList();
        for (auto &path : paths)
            addRoot(path);
        roots->setCurrentIndex(
            qBound(0, QSettings().value("folders/selected", 0).toInt(), qMax(0, roots->count() - 1)));
        auto pick = [this] {
            auto path = QFileDialog::getExistingDirectory(window, "Open folder", roots->currentData().toString());
            if (!path.isEmpty())
                openFolder(path);
        };
        auto *open = new QAction("Open folder…", file);
        open->setShortcut(QKeySequence("Ctrl+Alt+O"));
        connect(open, &QAction::triggered, this, pick);
        file->insertAction(file->actions().at(2), open);
        connect(add, &QPushButton::clicked, this, pick);
        connect(roots, &QComboBox::currentIndexChanged, this, [this] {
            populate();
            saveRoots();
        });
        connect(remove, &QPushButton::clicked, this, [this] {
            roots->removeItem(roots->currentIndex());
            saveRoots();
            populate();
        });
        connect(folders, &QDockWidget::visibilityChanged, this, [this](bool visible) {
            if (visible)
                populate();
        });
        connect(mask, &QLineEdit::textChanged, this, [this](QString s) {
            QStringList filters;
            for (auto part : s.split(';'))
            {
                part = part.trimmed();
                if (part.isEmpty())
                    continue;
                if (!part.contains('*') && !part.contains('?'))
                    part = "*" + part + "*";
                filters << part;
            }
            files->setNameFilters(filters);
        });
        connect(tree, &QTreeView::activated, this, [this](const QModelIndex &i) {
            if (i.isValid() && !files->isDir(i))
                window->openFile(files->filePath(i));
        });
        outline = new QDockWidget("Document outline", w);
        outline->setObjectName("documentOutline");
        outline->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
        auto *outlinePane = new QWidget;
        auto *column = new QVBoxLayout(outlinePane);
        filter->setPlaceholderText("Filter outline");
        filter->setClearButtonEnabled(true);
        list->setObjectName("outlineEntries");
        column->addWidget(filter);
        column->addWidget(list, 1);
        outline->setWidget(outlinePane);
        w->addDockWidget(Qt::RightDockWidgetArea, outline);
        outline->hide();
        view->addSeparator();
        view->addAction(folders->toggleViewAction());
        view->addAction(outline->toggleViewAction());
        view->addAction("Find in outline…", QKeySequence("Ctrl+Shift+J"), this, [this] {
            outline->show();
            outline->raise();
            filter->setFocus();
            filter->selectAll();
        });
        back = view->addAction("Go back", QKeySequence("Alt+Left"), this, [this] { travel(before, after); });
        forward = view->addAction("Go forward", QKeySequence("Alt+Right"), this, [this] { travel(after, before); });
        back->setObjectName("navigationBack");
        forward->setObjectName("navigationForward");
        refresh.setSingleShot(true);
        refresh.setInterval(350);
        connect(&refresh, &QTimer::timeout, this, [this] { scan(); });
        connect(filter, &QLineEdit::textChanged, this, [this] { filterEntries(); });
        connect(outline, &QDockWidget::visibilityChanged, this, [this](bool on) {
            if (on)
                scan();
            else
            {
                refresh.stop();
                ++sequence;
            }
        });
        auto jump = [this](QListWidgetItem *item) {
            if (!item || !listed || listed != ws.current() || listed->revision() != revision)
            {
                scan();
                return;
            }
            auto *e = window->editor();
            const int line = item->data(Qt::UserRole).toInt();
            remember({ws.current(), line}, true);
            e->send(SCI_ENSUREVISIBLE, line - 1);
            e->goToLine(line);
            e->setFocus();
        };
        connect(list, &QListWidget::itemClicked, this, jump);
        connect(list, &QListWidget::itemActivated, this, jump);
        connect(filter, &QLineEdit::returnPressed, this, [this, jump] { jump(list->currentItem()); });
        connect(w->tabs_, &jupiter::DocumentTabs::currentEditorChanged, this, [this](Editor *e) { follow(e); });
        follow(w->editor());
    }
    void openFolder(const QString &path)
    {
        const auto root = QDir::cleanPath(path);
        int index = roots->findData(root);
        if (index < 0)
        {
            addRoot(root);
            index = roots->count() - 1;
        }
        roots->setCurrentIndex(index);
        folders->show();
        folders->raise();
        populate();
        saveRoots();
    }

  private:
    void addRoot(const QString &path)
    {
        const auto label = QFileInfo(path).fileName();
        roots->addItem(label.isEmpty() ? path : label, path);
        roots->setItemData(roots->count() - 1, QDir::toNativeSeparators(path), Qt::ToolTipRole);
    }
    void populate()
    {
        const auto path = roots->currentData().toString();
        roots->setToolTip(QDir::toNativeSeparators(path));
        if (path.isEmpty())
        {
            tree->hide();
            return;
        }
        const auto index = files->setRootPath(path);
        tree->setRootIndex(index);
        tree->setVisible(index.isValid());
        if (!index.isValid())
            window->viewModel_.setStatus("Folder unavailable. Choose another folder.");
    }
    void saveRoots()
    {
        QStringList paths;
        for (int i = 0; i < roots->count(); ++i)
            paths << roots->itemData(i).toString();
        QSettings settings;
        settings.setValue("folders/paths", paths);
        settings.setValue("folders/selected", roots->currentIndex());
    }
    void enableTravel()
    {
        back->setEnabled(!before.isEmpty());
        forward->setEnabled(!after.isEmpty());
    }
    void remember(Place next, bool jump = false)
    {
        if (travelling || !next.doc)
            return;
        if (window->session_ && window->session_->restoring())
        {
            place = next;
            return;
        }
        if (place.doc && ws.indexOf(place.doc) >= 0 &&
            (place.doc != next.doc || (place.line != next.line && (jump || qAbs(next.line - place.line) >= 10))))
        {
            before.append(place);
            if (before.size() > 150)
                before.removeFirst();
            after.clear();
        }
        place = next;
        enableTravel();
    }
    void travel(QList<Place> &from, QList<Place> &to)
    {
        while (!from.isEmpty())
        {
            const auto target = from.takeLast();
            if (!target.doc || ws.indexOf(target.doc) < 0)
                continue;
            travelling = true;
            if (place.doc)
                to.append(place);
            ws.setCurrentIndex(ws.indexOf(target.doc));
            auto *e = window->editor();
            e->goToLine(target.line);
            e->setFocus();
            place = {target.doc, e->caretLine()};
            travelling = false;
            break;
        }
        enableTravel();
    }
    void follow(Editor *e)
    {
        for (auto connection : tracked)
            disconnect(connection);
        tracked.clear();
        list->clear();
        ++sequence;
        if (!e || !e->document())
            return;
        remember({e->document(), e->caretLine()});
        tracked << connect(e, &Editor::caretMoved, this,
                           [this, e](int line, int) { remember({e->document(), line}); });
        auto schedule = [this] {
            if (outline->isVisible())
                refresh.start();
        };
        for (auto signal : {&Doc::reset, &Doc::pathChanged})
            tracked << connect(e->document(), signal, this, schedule);
        tracked << connect(e->document(), &Doc::editsReady, this, schedule);
        tracked << connect(e, &ScintillaEditBase::modified, this, [schedule](Scintilla::ModificationFlags flags) {
            if (static_cast<int>(flags) & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))
                schedule();
        });
        schedule();
    }
    void scan()
    {
        if (!outline->isVisible() || !ws.current())
            return;
        const QPointer<Doc> doc = ws.current();
        const auto version = doc->revision();
        const int job = ++sequence;
        auto *work = new QFutureWatcher<Outline>(this);
        connect(work, &QFutureWatcher<Outline>::finished, this, [this, work, doc, job, version] {
            work->deleteLater();
            if (sequence != job || !doc || doc != ws.current() || doc->revision() != version)
                return;
            listed = doc;
            revision = version;
            list->clear();
            for (const auto &item : work->result())
            {
                auto *row = new QListWidgetItem(QString::number(item.line) + "    " + item.name, list);
                row->setData(Qt::UserRole, item.line);
                row->setToolTip(item.name);
            }
            filterEntries();
        });
        work->setFuture(QtConcurrent::run(outlineOf, doc->text()));
    }
    void filterEntries()
    {
        int first = -1;
        for (int i = 0; i < list->count(); ++i)
        {
            auto *item = list->item(i);
            const bool match = item->text().contains(filter->text(), Qt::CaseInsensitive);
            item->setHidden(!match);
            if (match && first < 0)
                first = i;
        }
        list->setCurrentRow(first);
    }
};
void MainWindow::buildNavigation(QMenu *file, QMenu *view)
{
    navigation_ = new Navigation(this, file, view);
}
void MainWindow::openWorkspaceFolder(const QString &path)
{
    navigation_->openFolder(path);
}
} // namespace jupiteredit::ui
