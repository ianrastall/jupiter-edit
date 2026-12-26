#include "main_window.hpp"
#include "editor_session.hpp"
#include "macro_engine.hpp"
#include <jupiter/document_tabs.hpp>
#include <jupiter/source_editor.hpp>
#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/session_store.hpp>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QStatusBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QtConcurrentRun>

namespace jupiteredit::ui
{
using Editor = jupiter::SourceEditor;
namespace
{
struct SavedMacro
{
    QString name;
    QKeySequence key;
    Recording steps;
};
struct Library
{
    QList<SavedMacro> saved;
    QMap<QString, QKeySequence> overrides;
};

QString storeLibrary(const QString &path, const Library &library)
{
    QJsonArray list;
    for (const auto &m : library.saved)
    {
        QJsonArray sequence;
        for (const auto &s : m.steps)
            sequence.append(QJsonArray{int(s.command), QString::fromUtf8(s.text)});
        list.append(QJsonObject{{"name", m.name}, {"key", m.key.toString()}, {"steps", sequence}});
    }
    QJsonObject keys;
    for (auto it = library.overrides.begin(); it != library.overrides.end(); ++it)
        keys.insert(it.key(), it.value().toString());
    const auto data =
        QJsonDocument(QJsonObject{{"version", 1}, {"macros", list}, {"keys", keys}}).toJson(QJsonDocument::Compact);
    return session::saveBlob(path, data);
}
std::optional<Library> readLibrary(const QString &path)
{
    Library result;
    if (!QFileInfo::exists(path))
        return result;
    QByteArray bytes;
    if (!session::loadBlob(path, bytes))
        return {};
    const auto obj = QJsonDocument::fromJson(bytes).object();
    if (obj["version"].toInt() != 1 || !obj["macros"].isArray() || !obj["keys"].isObject())
        return {};
    const auto keys = obj["keys"].toObject();
    for (auto it = keys.begin(); it != keys.end(); ++it)
        result.overrides[it.key()] = QKeySequence(it.value().toString());
    for (auto item : obj["macros"].toArray())
    {
        auto o = item.toObject();
        SavedMacro m{o["name"].toString(), QKeySequence(o["key"].toString()), {}};
        for (auto value : o["steps"].toArray())
        {
            const auto pair = value.toArray();
            const auto id = unsigned(pair.at(0).toInt());
            if (!recordable(id) || !pair.at(1).isString())
                return {};
            m.steps.append(MacroStep{id, pair.at(1).toString().toUtf8()});
        }
        if (m.name.isEmpty() || m.steps.empty())
            return {};
        result.saved.append(m);
    }
    return result;
}

bool reserved(const QKeySequence &key)
{
    static const QList<QKeySequence> fixed = {
        QKeySequence("Ctrl+N"), QKeySequence("Ctrl+O"), QKeySequence("Ctrl+S"), QKeySequence("Ctrl+Shift+S"),
        QKeySequence("Ctrl+W"), QKeySequence("Ctrl+Z"), QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z"),
        QKeySequence("Ctrl+X"), QKeySequence("Ctrl+C"), QKeySequence("Ctrl+V"), QKeySequence("Ctrl+A"),
        QKeySequence("Ctrl+F"), QKeySequence("Ctrl+H"), QKeySequence("F5"),     QKeySequence("Ctrl+,"),
        QKeySequence("F1"),     QKeySequence("F11"),    QKeySequence("Alt+F4"), QKeySequence("Alt+Tab")};
    return fixed.contains(key);
}
void prepareForm(QFormLayout &form)
{
    form.setContentsMargins(24, 24, 24, 24);
    form.setSpacing(8);
}
void prepareKey(QKeySequenceEdit &input)
{
    input.setMaximumSequenceLength(1);
    input.setClearButtonEnabled(true);
}
} // namespace

class Macros final : public QObject
{
    friend class MainWindow;
    struct Command
    {
        QPointer<QAction> action;
        QKeySequence original;
    };
    MainWindow *w;
    QMap<QString, Command> commands;
    Library library;
    QString path;
    bool ready = false, writing = false, running = false;
    QMenu *menu;
    QAction *record, *play, *save, *repeat, *manage, *keys, *column;
    QToolButton *indicator;
    QList<QAction *> savedActions;
    Recording last, buffer;
    QPointer<Editor> source;
    QMetaObject::Connection capture, closed;
    qsizetype recordedBytes = 0;
    void status(QString text)
    {
        w->viewModel_.setStatus(text);
    }
    void refresh()
    {
        const bool active = record->isChecked();
        record->setText(active ? "Stop recording" : "Start recording");
        indicator->setVisible(active);
        play->setEnabled(!active && !last.empty());
        save->setEnabled(play->isEnabled() && ready && !writing);
        repeat->setEnabled(!active && (!last.empty() || !library.saved.empty()));
        manage->setEnabled(!active && ready && !writing && !library.saved.empty());
        keys->setEnabled(!active && ready && !writing);
        column->setEnabled(!active);
        for (auto *action : savedActions)
            action->setEnabled(!active);
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (source && (object == source || object == source->viewport()))
        {
            if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::Drop)
                stop();
            else if (event->type() == QEvent::KeyPress)
            {
                auto *key = static_cast<QKeyEvent *>(event);
                if (key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo) ||
                    key->key() == Qt::Key_Insert ||
                    (key->modifiers().testFlag(Qt::AltModifier) && key->modifiers().testFlag(Qt::ShiftModifier) &&
                     key->key() >= Qt::Key_Home && key->key() <= Qt::Key_PageDown))
                    stop();
            }
        }
        return QObject::eventFilter(object, event);
    }
    void stop(bool discard = false)
    {
        if (source)
        {
            source->removeEventFilter(this);
            source->viewport()->removeEventFilter(this);
            source->send(SCI_STOPRECORD);
        }
        disconnect(capture);
        disconnect(closed);
        source = nullptr;
        record->setChecked(false);
        if (!discard && !buffer.empty())
        {
            last = std::move(buffer);
            status("Recording stopped. Play it or save it from the Macro menu.");
        }
        else
            status(discard ? "Recording discarded. Use a single caret and keyboard editing commands."
                           : "No steps recorded.");
        buffer.clear();
        refresh();
    }
    void start()
    {
        source = w->editor();
        if (!source || source->send(SCI_GETREADONLY) || source->send(SCI_GETSELECTIONS) != 1 ||
            source->send(SCI_SELECTIONISRECTANGLE))
        {
            stop(true);
            return;
        }
        source->setFocus();
        buffer.clear();
        recordedBytes = 0;
        closed = connect(source, &QObject::destroyed, this, [this] {
            source = nullptr;
            stop();
        });
        capture = connect(
            source, &ScintillaEditBase::macroRecord, this,
            [this](Scintilla::Message msg, Scintilla::uptr_t, Scintilla::sptr_t param) {
                auto id = unsigned(msg);
                if (!recordable(id))
                    return;
                QByteArray bytes;
                if (id == SCI_REPLACESEL)
                {
                    bytes = QByteArray(reinterpret_cast<const char *>(param));
                    recordedBytes += bytes.size();
                }
                if (buffer.size() >= 10000 || recordedBytes > 1024 * 1024)
                {
                    stop(true);
                    status("Recording exceeded 10,000 steps or 1 MB and was discarded.");
                    return;
                }
                // CRLF may arrive in two notifications. Replay Enter in the
                // target's line ending mode, even across documents.
                if (bytes == "\n" && !buffer.empty() && buffer.last().text == "\r")
                {
                    buffer.last().text = "\r\n";
                    return;
                }
                if (bytes == "\r" || bytes == "\n" || bytes == "\r\n")
                    id = SCI_NEWLINE;
                if (id == SCI_REPLACESEL && !buffer.empty() && buffer.last().command == id)
                    buffer.last().text += bytes;
                else
                    buffer.append(MacroStep{id, bytes});
            },
            Qt::DirectConnection);
        source->installEventFilter(this);
        source->viewport()->installEventFilter(this);
        source->send(SCI_STARTRECORD);
        refresh();
        status("Recording keyboard edits. Stop before switching tabs.");
    }

    void run(Recording steps, int count = 1, bool end = false)
    {
        if (running || record->isChecked())
            return;
        QScopedValueRollback<bool> guard(running, true);
        int runs = 0;
        auto error = replay(w->editor(), steps, count, end, runs);
        status(error.isEmpty() ? (runs == 1 ? QString("Ran macro once.") : QString("Ran macro %1 times.").arg(runs))
                               : error);
    }
    QSet<QAction *> collected;
    void collect(QMenu *parent, QString prefix)
    {
        for (auto *a : parent->actions())
        {
            if (a->isSeparator() || a->text().isEmpty() || collected.contains(a))
                continue;
            collected.insert(a);
            auto id = prefix + " → " + a->text().remove('&');
            if (a->menu())
                collect(a->menu(), id);
            else if (!commands.contains(id))
                commands.insert(id, {a, a->shortcut()});
        }
    }
    QString conflict(QKeySequence key, const QString &except = {}, int index = -1) const
    {
        if (key.isEmpty())
            return {};
        for (auto it = commands.cbegin(); it != commands.cend(); ++it)
        {
            auto *a = it->action.data();
            if (a && it.key() != except && a->shortcuts().contains(key))
                return "Already assigned to " + it.key() + ".";
        }
        for (int i = 0; i < library.saved.size(); ++i)
            if (index != i && key == library.saved[i].key)
                return "Already assigned to " + library.saved[i].name + ".";
        for (auto *item : w->menuBar()->actions())
            if (QKeySequence::mnemonic(item->text()) == key)
                return "This shortcut opens a menu.";
        if (reserved(key))
            return "This shortcut is reserved.";
        auto k = key[0].key();
        const auto mods = key[0].keyboardModifiers();
        if ((k >= Qt::Key_Home && k <= Qt::Key_PageDown) || k == Qt::Key_Backspace || k == Qt::Key_Insert ||
            k == Qt::Key_Delete)
            return "This key is used for navigation or editing.";
        const bool function = k >= Qt::Key_F1 && k <= Qt::Key_F24;
        if (key.count() != 1 || k == Qt::Key_unknown || k == Qt::Key_Escape || mods.testFlag(Qt::MetaModifier) ||
            (!function && !(mods & (Qt::ControlModifier | Qt::AltModifier))))
            return "Use Ctrl or Alt with a key, or a function key.";
        return {};
    }

    void install(Library value)
    {
        library = std::move(value);
        for (auto *a : savedActions)
        {
            menu->removeAction(a);
            delete a;
        }
        savedActions.clear();
        for (auto it = commands.begin(); it != commands.end(); ++it)
            if (it->action)
                it->action->setShortcut(library.overrides.value(it.key(), it->original));
        for (const auto &m : library.saved)
        {
            auto *a = menu->addAction(QString(m.name).replace("&", "&&"), m.key, this,
                                      [this, steps = m.steps] { run(steps); });
            a->setAutoRepeat(false);
            savedActions.append(a);
        }
        refresh();
    }
    void load(QString file)
    {
        path = file;
        auto *watcher = new QFutureWatcher<std::optional<Library>>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
            watcher->deleteLater();
            if (auto data = watcher->result())
            {
                ready = true;
                install(std::move(*data));
            }
            else
                w->showFailure("Macros", "Could not read the macro library. The file has been left unchanged.");
        });
        watcher->setFuture(QtConcurrent::run(readLibrary, file));
    }
    void commit(Library next)
    {
        if (!ready || writing)
            return;
        writing = true;
        refresh();
        auto *watcher = new QFutureWatcher<QString>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, next] {
            watcher->deleteLater();
            writing = false;
            const auto error = watcher->result();
            if (error.isEmpty())
            {
                install(next);
                status("Macros and shortcuts saved.");
            }
            else
            {
                refresh();
                w->showFailure("Could not save macros", error);
            }
        });
        watcher->setFuture(QtConcurrent::run(storeLibrary, path, next));
    }

    void editMacro(bool create)
    {
        QDialog dialog(w);
        dialog.setWindowTitle(create ? "Save recording" : "Manage macros");
        dialog.setMinimumWidth(430);
        QFormLayout form(&dialog);
        prepareForm(form);
        QComboBox picker;
        QLineEdit name;
        name.setMaxLength(80);
        QKeySequenceEdit shortcut;
        prepareKey(shortcut);
        QLabel message;
        message.setWordWrap(true);
        message.setTextFormat(Qt::PlainText);
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        auto *apply = buttons.addButton("Save", QDialogButtonBox::AcceptRole);
        if (!create)
        {
            for (const auto &m : library.saved)
                picker.addItem(m.name);
            form.addRow("Saved macro", &picker);
            auto select = [&] {
                const auto &m = library.saved[picker.currentIndex()];
                name.setText(m.name);
                shortcut.setKeySequence(m.key);
            };
            connect(&picker, &QComboBox::currentIndexChanged, &dialog, select);
            select();
            auto *remove = buttons.addButton("Delete…", QDialogButtonBox::DestructiveRole);
            connect(remove, &QPushButton::clicked, &dialog, [&] {
                QMessageBox prompt(QMessageBox::Question, "Delete macro",
                                   "Delete the saved macro “" + picker.currentText() + "”?", QMessageBox::Cancel,
                                   &dialog);
                prompt.setTextFormat(Qt::PlainText);
                prompt.setDefaultButton(QMessageBox::Cancel);
                auto *yes = prompt.addButton("Delete", QMessageBox::DestructiveRole);
                prompt.exec();
                if (prompt.clickedButton() == yes)
                {
                    auto next = library;
                    next.saved.removeAt(picker.currentIndex());
                    commit(next);
                    dialog.reject();
                }
            });
        }
        form.addRow("Name", &name);
        form.addRow("Shortcut (optional)", &shortcut);
        form.addRow(&message);
        form.addRow(&buttons);
        auto validate = [&] {
            QString error = conflict(shortcut.keySequence(), {}, picker.currentIndex());
            for (int i = 0; i < library.saved.size(); ++i)
                if (i != picker.currentIndex() &&
                    !library.saved[i].name.compare(name.text().trimmed(), Qt::CaseInsensitive))
                    error = "That macro name is taken.";
            message.setText(error.isEmpty() ? "Click the shortcut field and press the keys to assign." : error);
            apply->setEnabled(error.isEmpty() && !name.text().trimmed().isEmpty());
        };
        connect(&name, &QLineEdit::textChanged, &dialog, validate);
        connect(&shortcut, &QKeySequenceEdit::keySequenceChanged, &dialog, validate);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        validate();
        if (dialog.exec() != QDialog::Accepted)
            return;
        auto next = library;
        if (create)
            next.saved.append(SavedMacro{name.text().trimmed(), shortcut.keySequence(), last});
        else
        {
            auto &m = next.saved[picker.currentIndex()];
            m.name = name.text().trimmed();
            m.key = shortcut.keySequence();
        }
        commit(next);
    }

    void multiple()
    {
        QDialog dialog(w);
        dialog.setWindowTitle("Run macro multiple times");
        QFormLayout form(&dialog);
        prepareForm(form);
        QComboBox picker;
        if (!last.empty())
            picker.addItem("Last recording", -1);
        for (int i = 0; i < library.saved.size(); ++i)
            picker.addItem(library.saved[i].name, i);
        QSpinBox count;
        count.setRange(1, 10000);
        count.setValue(2);
        QCheckBox end("Run to the end of the document");
        connect(&end, &QCheckBox::toggled, &count, &QWidget::setDisabled);
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        buttons.addButton("Run", QDialogButtonBox::AcceptRole);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        form.addRow("Macro", &picker);
        form.addRow("Repetitions", &count);
        form.addRow(&end);
        form.addRow(new QLabel("Run to the end stops if the macro makes no progress to the next line."));
        form.addRow(&buttons);
        if (dialog.exec() != QDialog::Accepted)
            return;
        const int index = picker.currentData().toInt();
        run(index < 0 ? last : library.saved[index].steps, count.value(), end.isChecked());
    }

    void shortcuts()
    {
        QDialog dialog(w);
        dialog.setWindowTitle("Keyboard shortcuts");
        dialog.resize(660, 520);
        QFormLayout form(&dialog);
        prepareForm(form);
        QLineEdit filter;
        filter.setPlaceholderText("Filter commands or shortcuts");
        QTreeWidget tree;
        tree.setRootIsDecorated(false);
        tree.setHeaderLabels({"Command", "Shortcut"});
        tree.header()->setStretchLastSection(false);
        tree.header()->setSectionResizeMode(0, QHeaderView::Stretch);
        tree.header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        tree.setMinimumHeight(240);
        QKeySequenceEdit shortcut;
        prepareKey(shortcut);
        QLabel message;
        message.setWordWrap(true);
        message.setTextFormat(Qt::PlainText);
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        auto *apply = buttons.addButton("Assign", QDialogButtonBox::AcceptRole);
        auto *clear = buttons.addButton("Clear", QDialogButtonBox::ActionRole);
        auto *reset = buttons.addButton("Restore default", QDialogButtonBox::ActionRole);
        form.addRow(&filter);
        form.addRow(&tree);
        form.addRow("Shortcut", &shortcut);
        form.addRow(&message);
        form.addRow(&buttons);
        for (auto it = commands.cbegin(); it != commands.cend(); ++it)
            if (it->action)
                new QTreeWidgetItem(
                    &tree, QStringList{it.key(), it->action->shortcut().toString(QKeySequence::NativeText)});
        auto id = [&]() -> QString { return tree.currentItem() ? tree.currentItem()->text(0) : QString{}; };
        auto validate = [&] {
            auto cmd = commands.value(id());
            bool fixed = !cmd.action || reserved(cmd.original);
            const auto error =
                fixed ? QString("Standard shortcuts are reserved.") : conflict(shortcut.keySequence(), id());
            shortcut.setEnabled(!fixed);
            clear->setEnabled(!fixed);
            reset->setEnabled(!fixed);
            message.setText(error.isEmpty() ? "For saved macros, use Manage macros." : error);
            apply->setEnabled(error.isEmpty() && cmd.action && cmd.action->shortcut() != shortcut.keySequence());
        };
        connect(&tree, &QTreeWidget::currentItemChanged, &dialog, [&] {
            auto cmd = commands.value(id());
            shortcut.setKeySequence(cmd.action ? cmd.action->shortcut() : QKeySequence{});
            validate();
        });
        connect(&filter, &QLineEdit::textChanged, &dialog, [&](QString text) {
            QTreeWidgetItem *first = nullptr;
            for (int i = 0; i < tree.topLevelItemCount(); ++i)
            {
                auto *item = tree.topLevelItem(i);
                item->setHidden(!(item->text(0) + " " + item->text(1)).contains(text, Qt::CaseInsensitive));
                if (!first && !item->isHidden())
                    first = item;
            }
            tree.setCurrentItem(first);
        });
        connect(&shortcut, &QKeySequenceEdit::keySequenceChanged, &dialog, validate);
        connect(clear, &QPushButton::clicked, &shortcut, &QKeySequenceEdit::clear);
        connect(reset, &QPushButton::clicked, &dialog,
                [&] { shortcut.setKeySequence(commands.value(id()).original); });
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        tree.setCurrentItem(tree.topLevelItem(0));
        if (dialog.exec() != QDialog::Accepted || !apply->isEnabled())
            return;
        auto next = library;
        if (shortcut.keySequence() == commands.value(id()).original)
            next.overrides.remove(id());
        else
            next.overrides[id()] = shortcut.keySequence();
        commit(next);
    }

  public:
    Macros(MainWindow *window, QMenu *edit) : QObject(window), w(window)
    {
        edit->addSeparator();
        column =
            edit->addAction("Column editor…", QKeySequence("Alt+C"), this, [this] { columnDialog(w->editor()); });
        menu = w->menuBar()->addMenu("&Macro");
        record = menu->addAction("Start recording", QKeySequence("Ctrl+Shift+R"), this, [this](bool on) {
            if (on)
                start();
            else
                stop();
        });
        record->setObjectName("recordMacro");
        record->setCheckable(true);
        record->setAutoRepeat(false);
        play = menu->addAction("Play last recording", QKeySequence("Ctrl+Alt+R"), this, [this] { run(last); });
        play->setObjectName("playMacro");
        play->setAutoRepeat(false);
        save = menu->addAction("Save recording…", this, [this] { editMacro(true); });
        repeat = menu->addAction("Run multiple times…", this, [this] { multiple(); });
        menu->addSeparator();
        manage = menu->addAction("Manage macros…", this, [this] { editMacro(false); });
        keys = menu->addAction("Keyboard shortcuts…", this, [this] { shortcuts(); });
        menu->addSeparator();
        indicator = new QToolButton(w);
        indicator->setText("Recording — Stop");
        indicator->setToolButtonStyle(Qt::ToolButtonTextOnly);
        w->statusBar()->addPermanentWidget(indicator);
        connect(indicator, &QToolButton::clicked, record, &QAction::trigger);
        connect(w->tabs_, &jupiter::DocumentTabs::currentEditorChanged, this, [this](Editor *next) {
            if (record->isChecked() && next != source)
                stop();
        });
        connect(w->undo_, &QAction::triggered, this, [this] {
            if (source)
                stop();
        });
        connect(w->redo_, &QAction::triggered, this, [this] {
            if (source)
                stop();
        });
        for (auto *a : w->menuBar()->actions())
            if (a->menu())
                collect(a->menu(), a->text().remove('&'));
        refresh();
    }
};
void MainWindow::recordSearch(SearchOperation operation, const search::Query &query, bool selection)
{
    auto *m = macros_;
    if (!m || !m->source || m->source != editor())
        return;
    const auto step = searchStep(operation, query, selection);
    m->recordedBytes += step.text.size();
    if (m->buffer.size() >= 10000 || m->recordedBytes > 1024 * 1024)
    {
        m->stop(true);
        m->status("Recording exceeded 10,000 steps or 1 MB and was discarded.");
        return;
    }
    m->buffer.append(step);
}
void MainWindow::buildMacros(QMenu *edit)
{
    macros_ = new Macros(this, edit);
}
void MainWindow::loadMacros(const QString &folder)
{
    macros_->load(folder + "-macros.dat");
}
bool MainWindow::macrosBusy() const
{
    return macros_->writing || macros_->running;
}
} // namespace jupiteredit::ui

#include <QtTest/qtestkeyboard.h>
#include <QElapsedTimer>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <cstdio>
#define CHECK_MACRO(expr)                                                                                          \
    do                                                                                                             \
    {                                                                                                              \
        if (!(expr))                                                                                               \
        {                                                                                                          \
            std::fprintf(stderr, "Macro check failed at %d: %s\n", __LINE__, #expr);                               \
            return __LINE__;                                                                                       \
        }                                                                                                          \
    } while (false)

int jupiteredit::ui::MainWindow::checkMacros()
{
    QTemporaryDir temp;
    CHECK_MACRO(temp.isValid());
    QApplication::setQuitOnLastWindowClosed(false);
    QCoreApplication::setApplicationName("JupiterMacroTests");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
    auto wait = [](auto ready) {
        QElapsedTimer timer;
        timer.start();
        while (!ready() && timer.elapsed() < 8000)
        {
            QApplication::processEvents(QEventLoop::AllEvents, 35);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QThread::msleep(3);
        }
        return ready();
    };
    auto start = [&](MainWindow &w) {
        w.setAttribute(Qt::WA_DontShowOnScreen, QGuiApplication::platformName() != "offscreen");
        w.show();
        w.startSession(temp.filePath("session"), {});
        return wait([&] { return !w.session_->restoring() && w.macros_->ready; });
    };
    auto key = [](Editor *e, Qt::Key k, QString text = {}, Qt::KeyboardModifiers mods = {}) {
        QKeyEvent press(QEvent::KeyPress, k, mods, text);
        QApplication::sendEvent(e, &press);
    };
    auto seed = [](Editor *e, QByteArray text) {
        jupiter::core::Edit edit{0, size_t(e->send(SCI_GETLENGTH)), text.toStdString()};
        bool ok = e->document()->applyExternalEdits({&edit, 1});
        e->send(SCI_SETSEL, 0, 0);
        return ok;
    };
    const QKeySequence binding("Ctrl+Shift+9");
    const QByteArray flag = QString::fromUtf8("λ").toUtf8();
    {
        MainViewModel vm;
        MainWindow w(vm);
        CHECK_MACRO(start(w));
        auto *m = w.macros_;
        auto *e = w.editor();
        CHECK_MACRO(!m->play->isEnabled() && m->record->shortcut() == QKeySequence("Ctrl+Shift+R"));
        CHECK_MACRO(!m->conflict(QKeySequence("Ctrl+S")).isEmpty());
        CHECK_MACRO(!m->conflict(QKeySequence("T")).isEmpty() && m->conflict(binding).isEmpty());
        CHECK_MACRO(!m->conflict(QKeySequence("Ctrl+Shift+R")).isEmpty());
        CHECK_MACRO(!recordable(SCI_SETTEXT) && !recordable(SCI_GOTOPOS));
        CHECK_MACRO(seed(e, "one\r\ntwo\r\nthree"));
        auto shortcut = [&](QAction *a) {
            if (QGuiApplication::platformName() != "offscreen")
            {
                a->trigger();
                return true;
            }
            w.activateWindow();
            e->setFocus();
            QApplication::processEvents();
            auto combo = a->shortcut()[0];
            return qt_sendShortcutOverrideEvent(e, 0, combo.key(), combo.keyboardModifiers());
        };
        CHECK_MACRO(shortcut(m->record));
        CHECK_MACRO(m->indicator->isVisible() && !m->play->isEnabled());
        key(e, Qt::Key_End);
        key(e, Qt::Key_X, "x");
        key(e, Qt::Key_Backspace);
        key(e, Qt::Key_unknown, QString::fromUtf8(flag));
        key(e, Qt::Key_Down);
        key(e, Qt::Key_Home);
        CHECK_MACRO(shortcut(m->record));
        CHECK_MACRO(!m->indicator->isVisible() && m->save->isEnabled());
        CHECK_MACRO(e->editorText() == "one" + flag + "\r\ntwo\r\nthree");
        CHECK_MACRO(m->last.size() == 6);
        CHECK_MACRO(shortcut(m->play));
        CHECK_MACRO(e->editorText() == "one" + flag + "\r\ntwo" + flag + "\r\nthree");
        e->undo();
        CHECK_MACRO(e->editorText() == "one" + flag + "\r\ntwo\r\nthree");
        bool assigned = false;
        QTimer::singleShot(0, &w, [&] {
            auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            d->findChild<QLineEdit *>()->setText("Mark lines");
            auto *input = d->findChild<QKeySequenceEdit *>();
            input->setKeySequence(binding);
            auto *buttons = d->findChild<QDialogButtonBox *>();
            for (auto *b : buttons->buttons())
                if (buttons->buttonRole(b) == QDialogButtonBox::AcceptRole && b->isEnabled())
                {
                    assigned = true;
                    b->click();
                    return;
                }
            d->reject();
        });
        m->save->trigger();
        CHECK_MACRO(assigned && wait([&] { return !m->writing; }) && m->library.saved.size() == 1);
        CHECK_MACRO(!m->conflict(binding).isEmpty());
        CHECK_MACRO(m->conflict(binding, {}, 0).isEmpty());
        QFile file(m->path);
        CHECK_MACRO(file.open(QIODevice::ReadOnly) && !file.readAll().contains("Mark lines"));
        file.close();
        CHECK_MACRO(seed(e, "abc\ndef"));
        m->record->trigger();
        auto remove = m->commands.value("Edit → Delete line").action;
        CHECK_MACRO(remove);
        remove->trigger();
        m->record->trigger();
        CHECK_MACRO(e->document()->text() == "def" && m->last.size() == 1 && m->last[0].command == SCI_LINEDELETE);
        e->undo();
        CHECK_MACRO(e->editorText() == "abc\ndef");
        CHECK_MACRO(seed(e, "abc"));
        m->record->trigger();
        key(e, Qt::Key_Right, {}, Qt::ShiftModifier);
        key(e, Qt::Key_A, "a");
        key(e, Qt::Key_Return, "\r");
        m->record->trigger();
        CHECK_MACRO(seed(e, "xyz"));
        m->play->trigger();
        CHECK_MACRO(e->editorText() == "a\r\nyz");
        m->record->trigger();
        key(e, Qt::Key_P, "p");
        vm.workspace().newDocument();
        CHECK_MACRO(!m->record->isChecked());
        bool remapped = false;
        QTimer::singleShot(0, &w, [&] {
            auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            d->findChild<QLineEdit *>()->setText("Column editor");
            d->findChild<QKeySequenceEdit *>()->setKeySequence(QKeySequence("Ctrl+Shift+8"));
            auto *buttons = d->findChild<QDialogButtonBox *>();
            for (auto *b : buttons->buttons())
                if (buttons->buttonRole(b) == QDialogButtonBox::AcceptRole && b->isEnabled())
                {
                    remapped = true;
                    b->click();
                    return;
                }
            d->reject();
        });
        m->keys->trigger();
        CHECK_MACRO(remapped && wait([&] { return !m->writing; }) &&
                    m->column->shortcut() == QKeySequence("Ctrl+Shift+8"));
        auto next = m->library;
        search::Query renumber{"(ID)=X", "$1=${counter}", search::Mode::Regex, true, false, {8, 2, 1, 2}};
        next.saved.append(SavedMacro{"Renumber", {}, {searchStep(SearchOperation::ReplaceAll, renumber, false)}});
        m->commit(next);
        CHECK_MACRO(wait([&] { return !m->writing; }));
        w.close();
        CHECK_MACRO(wait([&] { return !w.isVisible(); }));
    }
    {
        MainViewModel vm;
        MainWindow w(vm);
        CHECK_MACRO(start(w));
        auto *m = w.macros_;
        CHECK_MACRO(m->savedActions.size() == 2 && m->savedActions[0]->shortcut() == binding);
        CHECK_MACRO(m->column->shortcut() == QKeySequence("Ctrl+Shift+8"));
        auto *e = w.editor();
        CHECK_MACRO(seed(e, "ID=X ID=X"));
        m->savedActions[1]->trigger();
        CHECK_MACRO(e->editorText() == "ID=08 ID=10");
        e->undo();
        CHECK_MACRO(e->editorText() == "ID=X ID=X");
        e->send(SCI_SETSEL, 0, 0);
        m->run({searchStep(SearchOperation::Next, {"X"}, false),
                {SCI_REPLACESEL, "q"},
                searchStep(SearchOperation::ReplaceNext, {"X", "2"}, false)});
        CHECK_MACRO(e->editorText() == "ID=q ID=2");
        e->undo();
        CHECK_MACRO(e->editorText() == "ID=X ID=X");
        m->run({{SCI_REPLACESEL, "!"}, searchStep(SearchOperation::Next, {"absent"}, false)});
        CHECK_MACRO(e->editorText() == "ID=X ID=X");
        CHECK_MACRO(seed(e, "one\ntwo\nthree"));
        e->setFocus();
        if (QGuiApplication::platformName() == "offscreen")
        {
            w.activateWindow();
            QApplication::processEvents();
            CHECK_MACRO(qt_sendShortcutOverrideEvent(e, 0, Qt::Key_9, Qt::ControlModifier | Qt::ShiftModifier));
        }
        else
        {
            // The hidden Start shortcut check has no active window.
            QShortcutEvent invoke(binding, 0, false);
            QApplication::sendEvent(m->savedActions[0], &invoke);
        }
        CHECK_MACRO(e->editorText() == "one" + flag + "\ntwo\nthree");
        e->undo();
        e->send(SCI_SETSEL, 0, 0);
        auto steps = m->library.saved[0].steps;
        m->run(steps, 2);
        CHECK_MACRO(e->editorText() == "one" + flag + "\ntwo" + flag + "\nthree");
        e->undo();
        CHECK_MACRO(e->editorText() == "one\ntwo\nthree");
        e->send(SCI_SETSEL, 0, 0);
        m->run(steps, 1, true);
        CHECK_MACRO(e->editorText() == "one" + flag + "\ntwo" + flag + "\nthree" + flag);
        int runs = 0;
        CHECK_MACRO(replay(e, {{SCI_REPLACESEL, "."}}, 1, true, runs).isEmpty() && runs == 1);
        // Down can land at EOF on a short, non-empty final line.
        CHECK_MACRO(seed(e, "long line\nx"));
        CHECK_MACRO(
            replay(e, {{SCI_LINEEND, {}}, {SCI_REPLACESEL, "!"}, {SCI_LINEDOWN, {}}}, 1, true, runs).isEmpty());
        CHECK_MACRO(runs == 2 && e->editorText() == "long line!\nx!");
        CHECK_MACRO(seed(e, "aa\r\nb\r\n\tz"));
        e->send(SCI_SETSEL, 2, 2);
        CHECK_MACRO(insertColumn(e, {"", true, 7, 2, 2}).isEmpty());
        CHECK_MACRO(e->editorText() == "aa07\r\nb 09\r\n  11  z");
        e->undo();
        CHECK_MACRO(e->editorText() == "aa\r\nb\r\n\tz");
        CHECK_MACRO(seed(e, "123\n456\n789"));
        e->send(SCI_SETRECTANGULARSELECTIONANCHOR, 1);
        e->send(SCI_SETRECTANGULARSELECTIONCARET, 10);
        CHECK_MACRO(insertColumn(e, {"!"}).isEmpty() && e->editorText() == "1!3\n4!6\n7!9");
        CHECK_MACRO(seed(e, QByteArray("line\n").repeated(1000)));
        QElapsedTimer clock;
        clock.start();
        CHECK_MACRO(replay(e, steps, 1000, false, runs).isEmpty() && runs == 1000);
        auto ms = clock.elapsed();
        CHECK_MACRO(e->editorText() == QByteArray("line" + flag + "\n").repeated(1000));
        clock.restart();
        e->undo();
        CHECK_MACRO(e->editorText() == QByteArray("line\n").repeated(1000));
        std::fprintf(stderr, "Macro 1000 rows %lld ms, undo %lld ms\n", ms, clock.elapsed());
        QTimer::singleShot(0, &w, [] {
            auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            d->findChild<QLineEdit *>()->setText("Renamed");
            d->findChild<QKeySequenceEdit *>()->clear();
            d->accept();
        });
        m->manage->trigger();
        CHECK_MACRO(wait([&] { return !m->writing; }) && m->savedActions[0]->text() == "Renamed" &&
                    m->savedActions[0]->shortcut().isEmpty());
        CHECK_MACRO(m->conflict(binding).isEmpty());
        m->record->trigger();
        key(e, Qt::Key_X, "x");
        w.close();
        CHECK_MACRO(wait([&] { return !w.isVisible(); }));
    }
    return 0;
}
