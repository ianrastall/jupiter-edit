#include "main_window.hpp"
#include "editor_session.hpp"
#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/tab_search.hpp>
#include <jupiter/document_tabs.hpp>
#include "macro_engine.hpp"
#include <titania/icons.hpp>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QSpinBox>
#include <QTimer>
#include <QHideEvent>
#include <QKeyEvent>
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
            return hit.replacement.isEmpty()
                       ? QStringLiteral("(delete)")
                       : singleLine(hit.replacement.left(180)) + (hit.replacement.size() > 180 ? "…" : "");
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
    Counter counter;
    QPushButton *insertCounter = new QPushButton("Insert counter…");
    QPushButton *one = new QPushButton("Replace next");
    QTimer live;
    QPointer<SourceEditor> highlighted;
    int lastRow = -1;
    enum class Intent
    {
        Preview,
        Next,
        Previous,
        ReplaceNext
    };
    Intent pending = Intent::Preview;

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
                if (scope->currentIndex() == 1)
                    navigate(Intent::Next);
                else if (!running)
                    preview();
            });
            connect(field, &QComboBox::currentTextChanged, this, [this] {
                invalidate();
                if (isVisible() && scope->currentIndex() == 1 && !find->currentText().isEmpty())
                    live.start();
            });
        }
        scope->addItems({"All open tabs", "Current tab", "Selection"});
        scope->setAccessibleName("Search in");
        mode->addItems({"Literal", "Extended", "Regular expression"});
        mode->setAccessibleName("Search mode");
        mode->setToolTip("Extended understands \\n, \\r, \\t, \\0 and \\\\. Regex also supports $1 and ${name} in "
                         "replacements.");
        live.setInterval(210);
        live.setSingleShot(true);
        connect(&live, &QTimer::timeout, this, [this] {
            if (isVisible())
                preview(Intent::Preview, true);
        });
        first->addWidget(insertCounter);
        connect(insertCounter, &QPushButton::clicked, this, [this] { configureCounter(); });
        auto *buttons = new QHBoxLayout;
        auto *previous = new QPushButton("Previous");
        auto *next = new QPushButton("Next");
        previous->setToolTip("Previous match (Shift+F3)");
        next->setToolTip("Next match (F3)");
        connect(next, &QPushButton::clicked, this, [this] { navigate(Intent::Next); });
        connect(previous, &QPushButton::clicked, this, [this] { navigate(Intent::Previous); });
        connect(one, &QPushButton::clicked, this, [this] { navigate(Intent::ReplaceNext); });
        for (auto *b : {previous, next, run, one, apply})
            buttons->addWidget(b);
        buttons->addStretch();
        options->addWidget(scope);
        options->addWidget(mode);
        options->addWidget(matchCase);
        options->addWidget(whole);
        options->addStretch();
        buttons->addWidget(reverse);
        reverse->setEnabled(false);
        actions->setText("Matches");
        actions->setPopupMode(QToolButton::InstantPopup);
        auto *marks = new QMenu(actions);
        auto *select = marks->addAction("Select matches in active tab", this, [this] { selectHits(); });
        connect(marks, &QMenu::aboutToShow, this, [this, select] { select->setEnabled(usable()); });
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
        buttons->addWidget(actions);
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
        layout->addLayout(buttons);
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
        connect(w->tabs_, &jupiter::DocumentTabs::currentEditorChanged, this, [this](SourceEditor *) {
            if (scope->currentIndex() != 0)
                invalidate();
        });
        invalidate();
    }
    ~SearchPanel() override
    {
        if (running)
            running->store(true);
    }
    void open(bool replacing, bool all = false)
    {
        if (auto *e = window->editor(); e && e->hasSelection() && !isVisible())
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
        scope->setCurrentIndex(all ? 0 : 1);
        show();
        raise();
        auto *field = replacing && !find->currentText().isEmpty() ? replace : find;
        field->setFocus();
        field->lineEdit()->selectAll();
        if (!all && !find->currentText().isEmpty())
            live.start();
    }

  private:
    Query query() const
    {
        return {find->currentText(),    replace->currentText(), static_cast<Mode>(mode->currentIndex()),
                matchCase->isChecked(), whole->isChecked(),     counter};
    }

    void configureCounter()
    {
        const bool exists = query().numbered();
        QDialog dialog(this);
        dialog.setWindowTitle(exists ? "Counter settings" : "Insert counter");
        QFormLayout form(&dialog);
        form.setContentsMargins(24, 24, 24, 24);
        form.setSpacing(8);
        QSpinBox start, step, repeat, width;
        for (auto *field : {&start, &step})
            field->setRange(-2147483647, 2147483647);
        repeat.setRange(1, 100000);
        width.setRange(0, 64);
        width.setSpecialValueText("No padding");
        width.setObjectName("counterWidth");
        start.setValue(counter.start);
        step.setValue(counter.step);
        repeat.setValue(counter.repeat);
        width.setValue(counter.width);
        QComboBox base, pad;
        base.addItem("Decimal", 10);
        base.addItem("Hexadecimal", 16);
        base.addItem("Octal", 8);
        base.addItem("Binary", 2);
        base.setCurrentIndex(base.findData(counter.base));
        pad.addItems({"Zeros", "Spaces"});
        pad.setCurrentIndex(counter.spaces ? 1 : 0);
        QCheckBox reset("Restart in each tab");
        reset.setChecked(counter.restart);
        QLabel sample;
        sample.setTextFormat(Qt::PlainText);
        sample.setTextInteractionFlags(Qt::TextSelectableByMouse);
        sample.setWordWrap(true);
        sample.setMaximumWidth(410);
        form.addRow("Start at", &start);
        form.addRow("Increment", &step);
        form.addRow("Repeat each value", &repeat);
        form.addRow("Format", &base);
        form.addRow("Minimum width", &width);
        form.addRow("Pad with", &pad);
        form.addRow(&reset);
        form.addRow("Preview", &sample);
        auto value = [&] {
            return Counter{start.value(),
                           step.value(),
                           repeat.value(),
                           width.value(),
                           base.currentData().toInt(),
                           pad.currentIndex() == 1,
                           reset.isChecked()};
        };
        auto update = [&] {
            const auto format = value();
            QStringList examples;
            for (int i = 0; i < 5; ++i)
                examples << format.format(i);
            sample.setText(examples.join("  ·  "));
            pad.setEnabled(width.value() > 0);
        };
        for (auto *field : {&start, &step, &repeat, &width})
            connect(field, &QSpinBox::valueChanged, &dialog, update);
        for (auto *field : {&base, &pad})
            connect(field, &QComboBox::currentIndexChanged, &dialog, update);
        update();
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        buttons.addButton(exists ? "Apply" : "Insert", QDialogButtonBox::AcceptRole);
        form.addRow(&buttons);
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() != QDialog::Accepted)
            return;
        counter = value();
        if (!exists)
            replace->lineEdit()->insert("${counter}");
        invalidate();
        replace->setFocus();
        if (!find->currentText().isEmpty())
            preview();
    }

    void clearLive()
    {
        if (highlighted)
        {
            highlighted->send(SCI_SETINDICATORCURRENT, INDICATOR_CONTAINER);
            highlighted->send(SCI_INDICATORCLEARRANGE, 0, highlighted->send(SCI_GETLENGTH));
            highlighted = nullptr;
        }
    }
    void hideEvent(QHideEvent *event) override
    {
        live.stop();
        clearLive();
        QDockWidget::hideEvent(event);
    }
    void navigate(Intent intent)
    {
        if (find->currentText().isEmpty())
        {
            open(false);
            return;
        }
        if (running)
        {
            pending = intent;
            return;
        }
        if (model.rowCount() == 0 || !model.batch.current(ws))
        {
            preview(intent);
            return;
        }
        moveToMatch(intent);
    }
    void moveToMatch(Intent intent)
    {
        if (!model.rowCount())
            return;
        auto *editor = window->editor();
        const auto range = editor->selection();
        const bool previous = intent == Intent::Previous;
        const bool single = intent == Intent::ReplaceNext;
        const auto &hits = model.result.hits;
        if (single && (model.result.truncated || scope->currentIndex() != 1 || query().numbered()))
            return;
        int chosen = previous ? model.rowCount() - 1 : 0;
        const auto current = ws.currentIndex();
        for (int i = 0; i < model.rowCount(); ++i)
        {
            const int row = previous ? model.rowCount() - 1 - i : i;
            const auto &hit = hits.at(row);
            const int index = model.batch.all ? hit.tab : current;
            if (index == current && lastRow == row && !hit.length && size_t(hit.start) == range.start &&
                range.start == range.end && !single)
                continue;
            if (previous
                    ? (index < current || (index == current && size_t(hit.start + hit.length) <= range.start))
                    : (index > current || (index == current && (size_t(hit.start) >= range.end ||
                                                                (single && size_t(hit.start) == range.start &&
                                                                 size_t(hit.start + hit.length) == range.end)))))
            {
                chosen = row;
                break;
            }
        }
        if (single)
        {
            const auto h = hits.at(chosen);
            jupiter::core::Edit edit{size_t(h.start), size_t(h.length), h.replacement.toStdString()};
            editor->document()->breakTyping();
            if (!editor->document()->applyExternalEdits({&edit, 1}))
            {
                stale();
                return;
            }
            window->recordSearch(SearchOperation::ReplaceNext, query(), false);
            invalidate();
            info->setText("Replaced one match.");
            return;
        }
        jump(chosen);
        if (scope->currentIndex() == 1)
            window->recordSearch(previous ? SearchOperation::Previous : SearchOperation::Next, query(), false);
    }

    void selectHits()
    {
        if (!usable() || !model.batch.current(ws))
        {
            stale();
            return;
        }
        auto *e = window->editor();
        QList<Hit> active;
        for (const auto &hit : model.result.hits)
        {
            if (model.batch.targets[hit.tab].doc != ws.current())
                continue;
            if (active.size() >= 5000)
            {
                info->setText("Narrow the search to 5,000 selections or fewer.");
                return;
            }
            active.append(hit);
        }
        if (active.isEmpty())
        {
            info->setText("No matches in the active tab.");
            return;
        }
        e->send(SCI_SETSELECTION, active.front().start + active.front().length, active.front().start);
        for (int i = 1; i < active.size(); ++i)
            e->send(SCI_ADDSELECTION, active[i].start + active[i].length, active[i].start);
        e->send(SCI_SETMAINSELECTION, 0);
        e->send(SCI_SCROLLCARET);
        e->setFocus();
        info->setText(QString("Selected %1 matches. Type to edit them together.").arg(active.size()));
    }
    bool usable() const
    {
        return !model.result.hits.isEmpty() && !model.result.truncated && !running;
    }
    void invalidate()
    {
        live.stop();
        pending = Intent::Preview;
        lastRow = -1;
        clearLive();
        const bool numbered = query().numbered();
        one->setEnabled(!numbered && scope->currentIndex() == 1);
        one->setToolTip(numbered ? "Use Replace all to apply the previewed sequence."
                                 : "Replace one match in the current tab.");
        insertCounter->setToolTip("Use ${counter} to number matches. Use $${counter} for the literal text.");
        insertCounter->setText(numbered ? "Counter settings…" : "Insert counter…");
        if (running)
            running->store(true);
        running.reset();
        model.reset();
        apply->setEnabled(false);
        run->setText("Find all");
        info->setText(numbered
                          ? "Find all previews the sequence in tab order. Use Replace all to apply the preview."
                      : mode->currentIndex() == 2
                          ? "Regex supports lookaround. Use $1 or ${name} for a group and $$ for a dollar sign."
                      : mode->currentIndex() == 1
                          ? "Use \\r\\n for Windows line breaks, \\n for LF, \\t for tabs and \\\\ for a backslash."
                          : "Find all previews replacements. An empty replacement deletes matches.");
    }
    void preview(Intent intent = Intent::Preview, bool automatic = false)
    {
        invalidate();
        pending = intent;
        const Query query = this->query();
        if (query.find.isEmpty())
        {
            info->setText("Enter text to find.");
            return;
        }
        Batch batch;
        batch.all = scope->currentIndex() == 0;
        batch.ordered = query.numbered() && !query.counter.restart;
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
        // Updating the history resets the cursor in an editable combo box.
        // Leave the user's insertion point alone during live previews.
        if (!automatic)
        {
            record(find);
            record(replace);
        }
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
            if (isVisible() && scope->currentIndex() == 1 && model.rowCount() <= 5000 && window->editor())
            {
                highlighted = window->editor();
                highlighted->send(SCI_SETINDICATORCURRENT, INDICATOR_CONTAINER);
                for (const auto &hit : model.result.hits)
                    highlighted->send(SCI_INDICATORFILLRANGE, hit.start, hit.length);
            }
            if (pending != Intent::Preview)
                moveToMatch(std::exchange(pending, Intent::Preview));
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
        lastRow = row;
        table->selectRow(row);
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
        if (error.isEmpty() && !model.batch.all)
            window->recordSearch(SearchOperation::ReplaceAll, query(), scope->currentIndex() == 2);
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
    auto *find = edit->addAction(titania::fluentIcon(titania::glyph::search), tr("&Find…"), QKeySequence::Find,
                                 this, [this] { search_->open(false); });
    find->setObjectName("findCurrent");
    edit->addAction(tr("R&eplace…"), QKeySequence::Replace, this, [this] { search_->open(true); });
    edit->addAction("Find in all open tabs…", QKeySequence("Ctrl+Alt+F"), this,
                    [this] { search_->open(false, true); });
    auto *replace = edit->addAction("Replace in all open tabs…", QKeySequence("Ctrl+Shift+H"), this,
                                    [this] { search_->open(true, true); });
    replace->setObjectName("replaceInTabs");
    edit->addAction(tr("Find &next"), QKeySequence::FindNext, this,
                    [this] { search_->navigate(SearchPanel::Intent::Next); });
    edit->addAction(tr("Find pre&vious"), QKeySequence::FindPrevious, this,
                    [this] { search_->navigate(SearchPanel::Intent::Previous); });
    edit->addAction("Select next occurrence", QKeySequence("Ctrl+J"), this, [this] { selectOccurrences(false); });
    edit->addAction("Select all occurrences", QKeySequence("Ctrl+Alt+J"), this,
                    [this] { selectOccurrences(true); });
    auto addCaret = [this](int direction) {
        auto *e = editor();
        if (!e || e->send(SCI_SELECTIONISRECTANGLE) || e->send(SCI_GETSELECTIONS) >= 5000)
            return;
        const auto caret = e->send(SCI_GETCURRENTPOS);
        const auto line = e->send(SCI_LINEFROMPOSITION, caret) + direction;
        if (line < 0 || line >= e->send(SCI_GETLINECOUNT))
            return;
        const auto pos = e->send(SCI_FINDCOLUMN, line, e->send(SCI_GETCOLUMN, caret));
        for (int i = 0; i < e->send(SCI_GETSELECTIONS); ++i)
        {
            if (e->send(SCI_GETSELECTIONNSTART, i) <= pos && e->send(SCI_GETSELECTIONNEND, i) >= pos)
                return;
        }
        e->send(SCI_ADDSELECTION, pos, pos);
        e->send(SCI_ENSUREVISIBLE, line);
        e->send(SCI_SCROLLCARET);
        e->setFocus();
    };
    edit->addAction("Add caret above", this, [addCaret] { addCaret(-1); });
    edit->addAction("Add caret below", this, [addCaret] { addCaret(1); })->setObjectName("addCaretBelow");
    edit->addAction("Remove main selection", this, [this] {
        auto *e = editor();
        if (e && e->send(SCI_GETSELECTIONS) > 1)
            e->send(SCI_DROPSELECTIONN, e->send(SCI_GETMAINSELECTION));
    });
    edit->addAction("Keep only main selection", this, [this] {
        if (auto *e = editor())
            e->send(SCI_SETSEL, e->send(SCI_GETANCHOR), e->send(SCI_GETCURRENTPOS));
    });
}

void MainWindow::selectOccurrences(bool all)
{
    auto *e = editor();
    if (!e || e->send(SCI_SELECTIONISRECTANGLE))
        return;
    if (!e->hasSelection())
    {
        const auto caret = e->send(SCI_GETCURRENTPOS);
        e->send(SCI_SETSEL, e->send(SCI_WORDSTARTPOSITION, caret, 1), e->send(SCI_WORDENDPOSITION, caret, 1));
        if (!all || !e->hasSelection())
            return;
    }
    const auto range = e->selection();
    const auto text = e->document()->text();
    const auto length = qsizetype(range.end - range.start);
    if (!length || range.end > size_t(text.size()))
        return;
    const auto token = text.sliced(range.start, length);
    constexpr int limit = 5000;
    if (all)
    {
        QList<qsizetype> positions;
        for (qsizetype pos = 0; (pos = text.indexOf(token, pos)) >= 0; pos += length)
        {
            if (positions.size() == limit)
            {
                viewModel_.setStatus("More than 5,000 occurrences. Use Replace all instead.");
                return;
            }
            positions.append(pos);
        }
        if (positions.empty())
            return;
        e->send(SCI_SETSELECTION, positions.front() + length, positions.front());
        int main = 0;
        for (int i = 1; i < positions.size(); ++i)
        {
            e->send(SCI_ADDSELECTION, positions[i] + length, positions[i]);
            if (size_t(positions[i]) == range.start)
                main = i;
        }
        e->send(SCI_SETMAINSELECTION, main);
    }
    else
    {
        if (e->send(SCI_GETSELECTIONS) >= limit)
        {
            viewModel_.setStatus("Use Replace all for more than 5,000 selections.");
            return;
        }
        QList<QPair<qsizetype, qsizetype>> used;
        for (int i = 0; i < e->send(SCI_GETSELECTIONS); ++i)
            used.append({e->send(SCI_GETSELECTIONNSTART, i), e->send(SCI_GETSELECTIONNEND, i)});
        auto next = [&](qsizetype start, qsizetype end) {
            while (start < end)
            {
                const auto found = text.indexOf(token, start);
                if (found < 0 || found + length > end)
                    break;
                auto overlap = std::ranges::find_if(
                    used, [&](auto r) { return found < r.second && found + length > r.first; });
                if (overlap == used.end())
                {
                    e->send(SCI_ADDSELECTION, found + length, found);
                    return true;
                }
                start = overlap->second;
            }
            return false;
        };
        if (!next(range.end, text.size()) && !next(0, range.start))
        {
            viewModel_.setStatus("No more occurrences.");
            return;
        }
    }
    e->send(SCI_SCROLLCARET);
    e->setFocus();
    viewModel_.setStatus(QString("%1 selections").arg(e->send(SCI_GETSELECTIONS)));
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
        {                                                                                                          \
            std::fprintf(stderr, "Search check failed at %d: %s\n", __LINE__, #test);                              \
            return __LINE__;                                                                                       \
        }                                                                                                          \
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
    // Both menu entries use the same query and engine.
    p->open(false);
    p->find->setEditText("shared query");
    p->open(false, true);
    CHECK_SEARCH(p->find->currentText() == "shared query" && p->scope->currentIndex() == 0);
    auto *numbers = ws.newDocument();
    const QByteArray initial = "XXX and XXX\r\nline XXX";
    CHECK_SEARCH(append(numbers, initial));
    auto *secondNumbers = ws.newDocument();
    CHECK_SEARCH(append(secondNumbers, "XXX"));
    p->find->setEditText("XXX");
    p->replace->setEditText("section-");
    p->replace->lineEdit()->setCursorPosition(8);
    QTimer::singleShot(0, &w, [] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        dialog->findChild<QSpinBox *>("counterWidth")->setValue(3);
        dialog->accept();
    });
    p->insertCounter->click();
    CHECK_SEARCH(wait([&] { return !p->running; }));
    CHECK_SEARCH(p->replace->currentText() == "section-${counter}" && !p->one->isEnabled());
    CHECK_SEARCH(p->model.rowCount() == 4 && p->model.result.hits.back().replacement == "section-004");
    confirm(true);
    CHECK_SEARCH(numbers->text() == "section-001 and section-002\r\nline section-003" &&
                 secondNumbers->text() == "section-004");
    p->reverse->click();
    CHECK_SEARCH(numbers->text() == initial && secondNumbers->text() == "XXX");
    ws.setCurrentIndex(ws.indexOf(numbers));
    p->scope->setCurrentIndex(1);
    auto *recording = w.findChild<QAction *>("recordMacro");
    auto *play = w.findChild<QAction *>("playMacro");
    CHECK_SEARCH(recording && play);
    recording->trigger();
    CHECK_SEARCH(find());
    confirm(true);
    recording->trigger();
    CHECK_SEARCH(play->isEnabled());
    const auto expected = numbers->text();
    numbers->undo();
    CHECK_SEARCH(numbers->text() == initial);
    play->trigger();
    CHECK_SEARCH(numbers->text() == expected && expected.startsWith("section-001"));
    numbers->undo();
    auto *e = w.editor();
    e->send(SCI_SETSEL, 1, 1);
    w.findChild<QAction *>("addCaretBelow")->trigger();
    CHECK_SEARCH(e->send(SCI_GETSELECTIONS) == 2);
    e->send(SCI_SETSEL, 1, 1);
    w.selectOccurrences(false);
    CHECK_SEARCH(e->selectedLine() == "XXX");
    w.selectOccurrences(false);
    CHECK_SEARCH(e->send(SCI_GETSELECTIONS) == 2);
    w.selectOccurrences(true);
    CHECK_SEARCH(e->send(SCI_GETSELECTIONS) == 3);
    CHECK_SEARCH(insertColumn(e, {"", true, 9, -2, 2}).isEmpty());
    CHECK_SEARCH(numbers->text() == "09 and 07\r\nline 05");
    numbers->undo();
    CHECK_SEARCH(numbers->text() == initial);
    p->find->setEditText("(?<= )XXX");
    p->mode->setCurrentIndex(2);
    p->replace->setEditText("y");
    e->send(SCI_SETSEL, 0, 0);
    p->navigate(SearchPanel::Intent::Next);
    CHECK_SEARCH(wait([&] { return !p->running; }) && e->send(SCI_GETSELECTIONSTART) == 8);
    p->one->click();
    CHECK_SEARCH(numbers->text() == "XXX and y\r\nline XXX");
    numbers->undo();
    CHECK_SEARCH(find() && p->model.rowCount() == 2);
    p->selectHits();
    CHECK_SEARCH(e->send(SCI_GETSELECTIONS) == 2);
    QKeyEvent typed(QEvent::KeyPress, Qt::Key_Q, Qt::NoModifier, "q");
    QApplication::sendEvent(e, &typed);
    CHECK_SEARCH(numbers->text() == "XXX and q\r\nline q");
    numbers->undo();
    CHECK_SEARCH(numbers->text() == initial);
    p->scope->setCurrentIndex(0);
    p->mode->setCurrentIndex(0);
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
    p->replace->setEditText("${counter}");
    timer.restart();
    CHECK_SEARCH(find() && p->model.rowCount() == 24000);
    CHECK_SEARCH(p->model.result.hits.last().replacement == "24000");
    auto numberedMs = timer.restart();
    confirm(true);
    CHECK_SEARCH(ws.current()->text().startsWith("22001\tvalue"));
    auto appliedMs = timer.restart();
    p->reverse->click();
    CHECK_SEARCH(ws.current()->text() == dense);
    std::fprintf(stderr, "24,000 counters: preview %lld ms, replace %lld ms, undo %lld ms\n", numberedMs, appliedMs,
                 timer.elapsed());
    CHECK_SEARCH(wait([&] { return !w.session_->writing(); }));
    return 0;
}
#undef CHECK_SEARCH
