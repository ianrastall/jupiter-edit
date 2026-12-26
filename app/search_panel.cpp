#include "main_window.hpp"
#include "editor_session.hpp"
#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/tab_search.hpp>
#include <jupiter/document_tabs.hpp>
#include <jupiter/find_bar.hpp>
#include <jupiter/source_editor.hpp>
#include <titania/theme.hpp>
#include <QAbstractTableModel>
#include <QApplication>
#include <QClipboard>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>

namespace jupiteredit::ui
{
namespace
{
using namespace jupiteredit::search;
using jupiter::SourceEditor;
QString units(qsizetype n, QString singular, QString plural)
{
    return QString::number(n) + " " + (n == 1 ? singular : plural);
}
QString matches(qsizetype n)
{
    return units(n, "match", "matches");
}
QString tabCount(qsizetype n)
{
    return units(n, "tab", "tabs");
}
constexpr int markBase = INDICATOR_CONTAINER + 1;
QString singleLine(QString text)
{
    return text.replace("\r", "\\r").replace("\n", "\\n").replace("\t", "\\t");
}

class Results final : public QAbstractTableModel
{
  public:
    Batch batch;
    Result result;
    int rowCount(const QModelIndex &p = {}) const override
    {
        return p.isValid() ? 0 : static_cast<int>(result.hits.size());
    }
    int columnCount(const QModelIndex &p = {}) const override
    {
        return p.isValid() ? 0 : 4;
    }
    QVariant headerData(int i, Qt::Orientation o, int role) const override
    {
        if (o != Qt::Horizontal || role != Qt::DisplayRole)
            return {};
        const QStringList labels = {"Tab", "Line", "Text [match]", "Replace with"};
        return labels.value(i);
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= rowCount())
            return {};
        const auto &hit = result.hits.at(index.row());
        const auto &target = batch.targets.at(hit.tab);
        if (role == Qt::ToolTipRole && index.column() == 0)
            return target.path.isEmpty() ? target.name : target.path;
        if (role == Qt::ToolTipRole && index.column() >= 2)
            return QString("<pre>%1</pre>")
                .arg((index.column() == 2 ? hit.context : hit.replacement).toHtmlEscaped());
        if (role != Qt::DisplayRole)
            return {};
        switch (index.column())
        {
        case 0:
            return target.name;
        case 1:
            return hit.line;
        case 2:
            return singleLine(hit.context);
        default:
            return hit.replacement.isEmpty() ? QStringLiteral("(delete)") : singleLine(hit.replacement);
        }
    }
    void reset(Batch b = {}, Result r = {})
    {
        beginResetModel();
        batch = std::move(b);
        result = std::move(r);
        endResetModel();
    }
};

void record(QComboBox *box)
{
    const auto value = box->currentText();
    if (value.isEmpty())
        return;
    const QSignalBlocker block(box);
    auto old = box->findText(value);
    if (old >= 0)
        box->removeItem(old);
    box->insertItem(0, value);
    box->setCurrentIndex(0);
    if (box->count() > 25)
        box->removeItem(25);
}
} // namespace

class SearchPanel final : public QDockWidget
{
    friend class MainWindow;
    MainWindow *window;
    Workspace &ws;
    Results model;
    Batch undo;
    QComboBox *find = new QComboBox, *replace = new QComboBox, *mode = new QComboBox, *scope = new QComboBox;
    QCheckBox *matchCase = new QCheckBox("Match case"), *whole = new QCheckBox("Whole word");
    QPushButton *run = new QPushButton("Find all"), *apply = new QPushButton("Replace all…"),
                *reverse = new QPushButton("Undo batch");
    QToolButton *actions = new QToolButton;
    QTableView *table = new QTableView;
    QLabel *info = new QLabel;
    std::shared_ptr<std::atomic_bool> running;

  public:
    explicit SearchPanel(MainWindow *w)
        : QDockWidget("Find and replace", w), window(w), ws(w->viewModel_.workspace())
    {
        setObjectName("workspaceSearch");
        setAllowedAreas(Qt::BottomDockWidgetArea | Qt::TopDockWidgetArea);
        auto *body = new QWidget;
        auto *layout = new QVBoxLayout(body);
        auto *first = new QHBoxLayout;
        auto *options = new QHBoxLayout;
        for (auto *field : {find, replace})
        {
            field->setEditable(true);
            field->setInsertPolicy(QComboBox::NoInsert);
            field->setCompleter(nullptr);
            field->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            field->setMinimumContentsLength(8);
            field->lineEdit()->setClearButtonEnabled(true);
            const QString label = field == find ? "Find" : "Replace with";
            field->setAccessibleName(label);
            field->lineEdit()->setPlaceholderText(label);
            first->addWidget(new QLabel(label));
            first->addWidget(field, 1);
            connect(field->lineEdit(), &QLineEdit::returnPressed, this, [this] {
                if (!running)
                    preview();
            });
            connect(field, &QComboBox::currentTextChanged, this, [this] { invalidate(); });
        }
        scope->addItems({"All open tabs", "Current tab", "Selection"});
        scope->setAccessibleName("Search in");
        mode->addItems({"Literal", "Extended", "Regular expression"});
        mode->setAccessibleName("Search mode");
        mode->setToolTip("Extended understands \\n, \\r, \\t, \\0 and \\\\. Regex also supports $1 and ${name} in "
                         "replacements.");
        first->addWidget(run);
        first->addWidget(apply);
        options->addWidget(scope);
        options->addWidget(mode);
        options->addWidget(matchCase);
        options->addWidget(whole);
        options->addStretch();
        options->addWidget(reverse);
        reverse->setEnabled(false);
        actions->setText("Matches");
        actions->setPopupMode(QToolButton::InstantPopup);
        auto *marks = new QMenu(actions);
        auto *bookmark = marks->addAction("Bookmark matching lines", this, [this] { mark(-1); });
        auto *copy = marks->addAction("Copy matches", this, [this] { extract(false); });
        auto *extractTab = marks->addAction("Extract matches to new tab", this, [this] { extract(true); });
        marks->addSeparator();
        int n = 0;
        for (auto name : {"Highlight green", "Highlight yellow", "Highlight pink"})
        {
            auto *color = marks->addAction(name, this, [this, n] { mark(n); });
            connect(marks, &QMenu::aboutToShow, this, [this, color] { color->setEnabled(usable()); });
            ++n;
        }
        marks->addAction("Clear highlights in all tabs", this, [this] { clearMarks(); });
        connect(marks, &QMenu::aboutToShow, this, [this, bookmark, copy, extractTab] {
            for (auto *a : {bookmark, copy, extractTab})
                a->setEnabled(usable());
        });
        actions->setMenu(marks);
        options->addWidget(actions);
        table->setModel(&model);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->verticalHeader()->hide();
        table->setWordWrap(false);
        table->setShowGrid(false);
        table->setColumnWidth(0, 175);
        table->setColumnWidth(1, 65);
        table->setColumnWidth(3, 190);
        table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        table->setMinimumHeight(86);
        info->setTextFormat(Qt::PlainText);
        info->setWordWrap(true);
        layout->addLayout(first);
        layout->addLayout(options);
        layout->addWidget(info);
        layout->addWidget(table, 1);
        setWidget(body);
        w->addDockWidget(Qt::BottomDockWidgetArea, this);
        hide();
        connect(run, &QPushButton::clicked, this, [this] {
            if (running)
                invalidate();
            else
                preview();
        });
        connect(apply, &QPushButton::clicked, this, [this] { confirm(); });
        connect(reverse, &QPushButton::clicked, this, [this] { undoBatch(); });
        connect(table, &QTableView::activated, this, [this](const QModelIndex &i) { jump(i.row()); });
        for (auto *box : {mode, scope})
            connect(box, &QComboBox::currentIndexChanged, this, [this] { invalidate(); });
        for (auto *check : {matchCase, whole})
            connect(check, &QCheckBox::toggled, this, [this] { invalidate(); });
        invalidate();
    }
    ~SearchPanel() override
    {
        if (running)
            running->store(true);
    }
    void openAll(bool replacing)
    {
        auto *bar = window->findBar_;
        if (bar->isVisible())
        {
            const auto q = bar->query();
            find->setEditText(QString::fromStdString(q.pattern));
            matchCase->setChecked(q.matchCase);
            whole->setChecked(q.wholeWord);
            mode->setCurrentIndex(q.regex ? 2 : 0);
            for (auto *edit : bar->findChildren<QLineEdit *>())
                if (edit->isVisible() && edit->placeholderText() == "Replace with")
                    replace->setEditText(edit->text());
            bar->close();
        }
        else if (auto *e = window->editor(); e && e->hasSelection())
        {
            auto selection = e->selection();
            if (selection.end - selection.start <= 4096)
            {
                auto text = QString::fromUtf8(
                    e->document()->text().sliced(selection.start, selection.end - selection.start));
                bool multi = text.contains('\n') || text.contains('\r');
                mode->setCurrentIndex(multi ? 1 : 0);
                find->setEditText(multi ? singleLine(text.replace("\\", "\\\\")) : text);
            }
        }
        scope->setCurrentIndex(0);
        show();
        raise();
        auto *field = replacing && !find->currentText().isEmpty() ? replace : find;
        field->setFocus();
        field->lineEdit()->selectAll();
    }

  private:
    bool usable() const
    {
        return !model.result.hits.isEmpty() && !model.result.truncated && !running;
    }
    void invalidate()
    {
        if (running)
            running->store(true);
        running.reset();
        model.reset();
        apply->setEnabled(false);
        run->setText("Find all");
        info->setText(mode->currentIndex() == 2
                          ? "Regex supports lookaround. Use $1 or ${name} for a group and $$ for a dollar sign."
                      : mode->currentIndex() == 1
                          ? "Use \\r\\n for Windows line breaks, \\n for LF, \\t for tabs and \\\\ for a backslash."
                          : "Find all previews replacements. An empty replacement deletes matches.");
    }
    void preview()
    {
        invalidate();
        Query query{find->currentText(), replace->currentText(), static_cast<Mode>(mode->currentIndex()),
                    matchCase->isChecked(), whole->isChecked()};
        if (query.find.isEmpty())
        {
            info->setText("Enter text to find.");
            return;
        }
        Batch batch;
        batch.all = scope->currentIndex() == 0;
        QList<Input> input;
        for (int i = 0; i < ws.count(); ++i)
        {
            if (!batch.all && i != ws.currentIndex())
                continue;
            auto *doc = ws.document(i);
            const auto name = window->session_ ? window->session_->name(doc) : doc->displayName();
            if (doc->isBusy())
            {
                info->setText(name + " is busy. Run Find all again when it finishes.");
                return;
            }
            Input source{doc->text()};
            if (scope->currentIndex() == 2)
            {
                auto *e = window->tabs_->editor(i);
                auto range = e->selection();
                if (range.start == range.end || e->send(SCI_GETSELECTIONS) != 1 ||
                    e->send(SCI_SELECTIONISRECTANGLE))
                {
                    info->setText("Select a single continuous range to search.");
                    return;
                }
                source.start = range.start;
                source.end = range.end;
            }
            batch.targets.append({doc, doc->revision(), name, doc->path()});
            input.append(std::move(source));
        }
        record(find);
        record(replace);
        info->setText("Searching…");
        run->setText("Stop");
        auto token = running = std::make_shared<std::atomic_bool>(false);
        auto *work = new QFutureWatcher<Result>(this);
        connect(work, &QFutureWatcher<Result>::finished, this, [this, work, batch, token] {
            work->deleteLater();
            if (running != token)
                return;
            running.reset();
            run->setText("Find all");
            auto result = work->future().takeResult();
            if (!result.error.isEmpty())
            {
                info->setText(result.error);
                return;
            }
            if (!batch.current(ws))
            {
                stale();
                return;
            }
            const QString where =
                batch.all ? units(batch.targets.size(), "open tab", "open tabs") : batch.targets.front().name;
            const QString summary = result.hits.isEmpty()
                                        ? QString("No matches in %1.").arg(where)
                                        : matches(result.hits.size()) + " in " + tabCount(result.matchedTabs) +
                                              "  ·  " + units(result.changes, "change", "changes") +
                                              "  ·  Searched " + where;
            info->setText(result.truncated
                              ? "Showing the first 100,000 matches. Narrow the search before replacing or marking."
                              : summary);
            apply->setEnabled(result.changes > 0 && !result.truncated);
            model.reset(batch, std::move(result));
        });
        work->setFuture(
            QtConcurrent::run([input = std::move(input), query, token] { return scan(input, query, *token); }));
    }
    void stale()
    {
        invalidate();
        info->setText("Tabs changed or are busy. Run Find all again. No replacements were made.");
    }
    void jump(int row)
    {
        if (row < 0 || row >= model.rowCount())
            return;
        if (!model.batch.current(ws))
        {
            stale();
            return;
        }
        auto hit = model.result.hits.at(row);
        auto index = ws.indexOf(model.batch.targets[hit.tab].doc);
        ws.setCurrentIndex(index);
        auto *e = window->tabs_->editor(index);
        e->send(SCI_ENSUREVISIBLE, hit.line - 1);
        e->send(SCI_SETSEL, hit.start, hit.start + hit.length);
        e->send(SCI_SCROLLCARET);
        e->setFocus();
    }
    void confirm()
    {
        if (!usable() || !model.result.changes || !model.batch.current(ws))
        {
            stale();
            return;
        }
        const auto &r = model.result;
        const auto where = model.batch.all ? tabCount(r.changedTabs) : model.batch.targets.front().name;
        const auto summary =
            (replace->currentText().isEmpty() ? "Delete " : "Replace ") + matches(r.changes) + " in " + where + "?";
        QMessageBox box(QMessageBox::Question, "Replace all", summary, QMessageBox::Cancel, this);
        box.setTextFormat(Qt::PlainText);
        box.setInformativeText("Changes stay in the open tabs until you save. Undo batch reverses them together.");
        auto *proceed = box.addButton(replace->currentText().isEmpty() ? "Delete matches" : "Replace all",
                                      QMessageBox::AcceptRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != proceed || !usable())
            return;
        const auto done = "Changed " + matches(r.changes) + " in " + tabCount(r.changedTabs) +
                          ". Save the tabs to write the changes to disk.";
        const auto error = model.batch.commit(ws, r, undo);
        invalidate();
        info->setText(error.isEmpty() ? done : error);
        reverse->setEnabled(!undo.targets.isEmpty());
        if (window->session_)
            window->session_->checkpoint();
    }
    void undoBatch()
    {
        if (!undo.reverse(ws))
        {
            info->setText("A changed tab is busy, closed or edited. Use Undo in each tab instead.");
            return;
        }
        invalidate();
        reverse->setEnabled(false);
        info->setText("Undid the last batch of replacements.");
        if (window->session_)
            window->session_->checkpoint();
    }
    void mark(int color)
    {
        if (!usable() || !model.batch.current(ws))
        {
            stale();
            return;
        }
        int last = -1;
        SourceEditor *e = nullptr;
        using namespace titania::colors;
        const QRgb colors[] = {success, warning, error};
        for (const auto &hit : model.result.hits)
        {
            if (last != hit.tab)
            {
                last = hit.tab;
                e = window->tabs_->editor(ws.indexOf(model.batch.targets[last].doc));
                if (color >= 0)
                {
                    const auto index = markBase + color;
                    auto c = QColor::fromRgba(colors[color]);
                    e->send(SCI_INDICSETSTYLE, index, INDIC_ROUNDBOX);
                    e->send(SCI_INDICSETFORE, index, c.red() | (c.green() << 8) | (c.blue() << 16));
                    e->send(SCI_INDICSETUNDER, index, 1);
                    e->send(SCI_INDICSETALPHA, index, 85);
                    e->send(SCI_SETINDICATORCURRENT, index);
                }
            }
            if (color >= 0)
                e->send(SCI_INDICATORFILLRANGE, hit.start, hit.length);
            else
            {
                auto end = e->send(SCI_LINEFROMPOSITION, hit.start + std::max<qsizetype>(0, hit.length - 1));
                for (auto i = hit.line - 1; i <= end; ++i)
                    if (!(e->send(SCI_MARKERGET, i) & 1))
                        e->send(SCI_MARKERADD, i, 0);
            }
        }
        info->setText(color >= 0 ? "Highlighted the matches." : "Bookmarked the matching lines.");
        if (color < 0 && window->session_)
            window->session_->checkpoint();
    }
    void clearMarks()
    {
        for (int i = 0; i < ws.count(); ++i)
        {
            auto *e = window->tabs_->editor(i);
            for (int color = 0; color < 3; ++color)
            {
                e->send(SCI_SETINDICATORCURRENT, markBase + color);
                e->send(SCI_INDICATORCLEARRANGE, 0, e->send(SCI_GETLENGTH));
            }
        }
        info->setText("Cleared highlights in all tabs.");
    }
    void extract(bool newTab)
    {
        if (!usable() || !model.batch.current(ws))
        {
            stale();
            return;
        }
        QByteArray output, source;
        int last = -1;
        bool first = true;
        for (const auto &hit : model.result.hits)
        {
            if (last != hit.tab)
            {
                last = hit.tab;
                source = model.batch.targets[last].doc->text();
            }
            if (!first)
                output += "\r\n";
            output.append(source.constData() + hit.start, hit.length);
            first = false;
        }
        if (newTab)
        {
            const jupiter::core::Edit edit{0, 0, output.toStdString()};
            auto *dest = ws.newDocument();
            if (!dest->applyExternalEdits({&edit, 1}))
            {
                info->setText("Could not create the extracted text.");
                return;
            }
            invalidate();
            info->setText("Extracted matches into a new tab.");
        }
        else
        {
            QApplication::clipboard()->setText(QString::fromUtf8(output));
            info->setText("Copied matching text to the clipboard.");
        }
    }
};

void MainWindow::buildSearch(QMenu *edit)
{
    search_ = new SearchPanel(this);
    edit->addAction("Find in all open tabs…", QKeySequence("Ctrl+Alt+F"), this,
                    [this] { search_->openAll(false); });
    auto *replace = edit->addAction("Replace in all open tabs…", QKeySequence("Ctrl+Shift+H"), this,
                                    [this] { search_->openAll(true); });
    replace->setObjectName("replaceInTabs");
    auto *all = new QPushButton("All tabs…", findBar_);
    all->setToolTip("Find and replace in all open tabs (Ctrl+Shift+H)");
    if (auto *grid = qobject_cast<QGridLayout *>(findBar_->layout()))
        grid->addWidget(all, 0, grid->columnCount());
    connect(all, &QPushButton::clicked, this, [this] { search_->openAll(false); });
}

void MainWindow::bookmarkCommand(int command)
{
    auto *e = editor();
    auto &doc = current();
    if (!e || doc.isBusy())
        return;
    const auto lines = e->lineCount();
    if (command == 4)
    {
        for (int line = 0; line < lines; ++line)
            e->send((e->send(SCI_MARKERGET, line) & 1) ? SCI_MARKERDELETE : SCI_MARKERADD, line, 0);
        return;
    }
    if (e->send(SCI_MARKERNEXT, 0, 1) < 0)
    {
        viewModel_.setStatus("No bookmarks in this tab.");
        return;
    }
    const auto source = doc.text();
    QByteArray copied;
    Edits edits;
    qsizetype from = -1;
    for (int line = 0; line < lines; ++line)
    {
        const bool marked = (e->send(SCI_MARKERGET, line) & 1) != 0;
        const qsizetype start = e->send(SCI_POSITIONFROMLINE, line);
        const qsizetype end = line + 1 < lines ? e->send(SCI_POSITIONFROMLINE, line + 1) : source.size();
        if (command < 2 && marked)
            copied.append(source.constData() + start, end - start);
        const bool remove = command != 0 && (command == 3 ? !marked : marked);
        if (remove && from < 0)
            from = start;
        if (from >= 0 && (!remove || line == lines - 1))
        {
            auto to = remove ? end : start;
            if (to > from)
                edits.push_back({size_t(from), size_t(to - from), {}});
            from = -1;
        }
    }
    if (command < 2)
        QApplication::clipboard()->setText(QString::fromUtf8(copied));
    if (edits.empty())
        return;
    std::reverse(edits.begin(), edits.end());
    doc.breakTyping();
    if (!doc.applyExternalEdits(edits))
    {
        showFailure("Bookmarks", "The document refused the edit.");
        return;
    }
    if (command != 3)
        e->send(SCI_MARKERDELETEALL, 0);
}
} // namespace jupiteredit::ui

#include <cstdio>
#include <QTemporaryDir>
#include <QSettings>
#include <QThread>
#include <QElapsedTimer>
#include <QFile>
#include <QTimer>

#define CHECK_SEARCH(test)                                                                                         \
    do                                                                                                             \
    {                                                                                                              \
        if (!(test))                                                                                               \
            return __LINE__;                                                                                       \
    } while (false)
int jupiteredit::ui::MainWindow::checkSearch()
{
    QTemporaryDir temp;
    CHECK_SEARCH(temp.isValid());
    QCoreApplication::setApplicationName("JupiterSearchTests");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
    auto wait = [](auto ready) {
        QElapsedTimer clock;
        clock.start();
        while (!ready() && clock.elapsed() < 12000)
        {
            QApplication::processEvents(QEventLoop::AllEvents, 30);
            QThread::msleep(3);
        }
        return ready();
    };
    MainViewModel vm;
    MainWindow w(vm);
    w.setAttribute(Qt::WA_DontShowOnScreen);
    w.show();
    w.startSession(temp.filePath("session"), {});
    CHECK_SEARCH(wait([&] { return !w.session_->restoring(); }));
    auto &ws = vm.workspace();
    auto append = [](search::Doc *d, const QByteArray &s) {
        const jupiter::core::Edit e{size_t(d->length()), 0, s.toStdString()};
        return d->applyExternalEdits({&e, 1});
    };
    auto *notes = ws.current();
    notes->setProperty("tabTitle", "Notes ♞");
    notes->setProperty("pinned", true);
    w.session_->label(notes);
    CHECK_SEARCH(append(notes, "Ω Hello\r\nhello\nno"));
    const auto file = temp.filePath("source.txt");
    QFile disk(file);
    CHECK_SEARCH(disk.open(QIODevice::WriteOnly));
    CHECK_SEARCH(disk.write("hello") == 5);
    disk.close();
    auto *saved = w.openFile(file);
    CHECK_SEARCH(wait([&] { return !saved->isBusy(); }) && saved->path() == file);
    auto *draft = ws.newDocument();
    CHECK_SEARCH(append(draft, "say HELLO"));
    ws.newDocument();
    ws.setCurrentIndex(ws.indexOf(saved));
    auto *split = w.findChild<QAction *>("sideBySide");
    CHECK_SEARCH(split);
    split->trigger();
    CHECK_SEARCH(w.tabs_->editor(0)->isVisible() && w.tabs_->editor(1)->isVisible());
    auto *p = w.search_;
    auto *action = w.findChild<QAction *>("replaceInTabs");
    CHECK_SEARCH(action && action->shortcut() == QKeySequence("Ctrl+Shift+H"));
    action->trigger();
    CHECK_SEARCH(p->isVisible() && p->scope->currentIndex() == 0);
    p->find->setEditText("hello");
    p->replace->setEditText("bye");
    auto find = [&] {
        p->run->click();
        return wait([&] { return !p->running; });
    };
    auto confirm = [&](bool accept) {
        QTimer::singleShot(0, &w, [accept] {
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *box = qobject_cast<QMessageBox *>(widget))
                {
                    for (auto *button : box->buttons())
                        if (box->buttonRole(button) == (accept ? QMessageBox::AcceptRole : QMessageBox::RejectRole))
                        {
                            button->click();
                            return;
                        }
                    box->reject();
                }
        });
        p->apply->click();
    };
    CHECK_SEARCH(find() && p->model.rowCount() == 4 && p->model.result.changedTabs == 3);
    CHECK_SEARCH(p->model.batch.targets.front().name == "Notes ♞");
    p->jump(1);
    CHECK_SEARCH(ws.current() == notes && w.editor()->selectedLine() == "hello");
    p->mark(-1);
    CHECK_SEARCH((w.editor()->send(SCI_MARKERGET, 0) & 1) && (w.editor()->send(SCI_MARKERGET, 1) & 1));
    p->mark(0);
    CHECK_SEARCH(w.editor()->send(SCI_INDICATORVALUEAT, markBase, 3) != 0);
    p->clearMarks();
    CHECK_SEARCH(w.editor()->send(SCI_INDICATORVALUEAT, markBase, 3) == 0);
    confirm(false);
    CHECK_SEARCH(!saved->isDirty() && p->apply->isEnabled());
    confirm(true);
    CHECK_SEARCH(notes->text() == "Ω bye\r\nbye\nno" && w.editor()->editorText() == notes->text());
    CHECK_SEARCH(saved->isDirty() && saved->text() == "bye" && draft->text() == "say bye");
    CHECK_SEARCH(w.tabs_->editor(1)->editorText() == "bye" && w.tabs_->editor(1)->isVisible());
    CHECK_SEARCH(disk.open(QIODevice::ReadOnly) && disk.readAll() == "hello");
    disk.close();
    p->reverse->click();
    CHECK_SEARCH(!saved->isDirty() && saved->text() == "hello" && draft->text() == "say HELLO");
    CHECK_SEARCH(notes->text() == "Ω Hello\r\nhello\nno");
    CHECK_SEARCH(w.tabs_->editor(1)->editorText() == "hello");
    split->trigger();
    CHECK_SEARCH(find());
    CHECK_SEARCH(append(draft, " later"));
    p->apply->click();
    CHECK_SEARCH(!saved->isDirty() && saved->text() == "hello" && draft->text() == "say HELLO later");
    p->scope->setCurrentIndex(2);
    w.editor()->send(SCI_SETSEL, 3, 8);
    CHECK_SEARCH(find() && p->model.rowCount() == 1);
    confirm(true);
    CHECK_SEARCH(notes->text() == "Ω bye\r\nhello\nno" && !saved->isDirty());
    notes->undo();
    p->scope->setCurrentIndex(1);
    CHECK_SEARCH(find() && p->model.rowCount() == 2);
    w.editor()->send(SCI_MARKERDELETEALL, 0);
    p->mark(-1);
    w.bookmarkCommand(2);
    CHECK_SEARCH(notes->text() == "no");
    notes->undo();
    CHECK_SEARCH(notes->text() == "Ω Hello\r\nhello\nno");
    p->scope->setCurrentIndex(0);
    CHECK_SEARCH(find());
    p->extract(true);
    CHECK_SEARCH(ws.current()->text() == "Hello\r\nhello\r\nhello\r\nHELLO");
    p->find->setEditText("never matches test");
    CHECK_SEARCH(find() && !p->apply->isEnabled() && p->model.rowCount() == 0);
    // Check that the existing quick find bar hands off its query.
    w.findBar_->showFind();
    auto *quick = w.findBar_->findChild<QLineEdit *>();
    CHECK_SEARCH(quick);
    quick->setText("shared query");
    p->openAll(false);
    CHECK_SEARCH(p->find->currentText() == "shared query" && !w.findBar_->isVisible());
    const QByteArray dense = QByteArray("bulkTest\tvalue\r\n").repeated(2000);
    for (int i = 0; i < 12; ++i)
        CHECK_SEARCH(append(ws.newDocument(), dense));
    p->find->setEditText("bulkTest");
    p->replace->setEditText("replaced");
    QElapsedTimer timer;
    timer.start();
    CHECK_SEARCH(find() && p->model.rowCount() == 24000 && p->model.result.changedTabs == 12);
    const auto previewMs = timer.restart();
    confirm(true);
    CHECK_SEARCH(ws.current()->text().startsWith("replaced"));
    const auto replaceMs = timer.restart();
    p->reverse->click();
    CHECK_SEARCH(ws.current()->text() == dense);
    std::fprintf(stderr, "24,000 matches across 12 tabs: preview %lld ms, replace %lld ms, undo %lld ms\n",
                 previewMs, replaceMs, timer.elapsed());
    CHECK_SEARCH(wait([&] { return !w.session_->writing(); }));
    return 0;
}
#undef CHECK_SEARCH
