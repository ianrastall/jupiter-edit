#include "editor_session.hpp"
#include "main_window.hpp"
#include <jupiter/document_tabs.hpp>
#include <jupiter/document_view_model.hpp>
#include <jupiter/source_editor.hpp>
#include <jupiter/message_strip.hpp>
#include <QApplication>
#include <QAction>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QInputMethod>
#include <utility>
#include <QSettings>
#include <QTabBar>
#include <titania/theme.hpp>
#include <titania/icons.hpp>
#include <QtConcurrent/QtConcurrentRun>

namespace jupiteredit::ui
{
using namespace jupiter;
namespace
{
template <class T, class Work, class Done> void asyncJob(QObject *owner, Work work, Done done)
{
    auto *watcher = new QFutureWatcher<T>(owner);
    QObject::connect(watcher, &QFutureWatcher<T>::finished, owner, [watcher, done] {
        watcher->deleteLater();
        done(watcher->future().takeResult());
    });
    watcher->setFuture(QtConcurrent::run(std::move(work)));
}
bool replaceText(DocumentViewModel *doc, const QByteArray &text)
{
    if (doc->text() == text)
        return true;
    core::Edit edit{0, static_cast<std::size_t>(doc->length()), text.toStdString()};
    return doc->applyExternalEdits({&edit, 1});
}
} // namespace

EditorSession::EditorSession(MainWindow *window, WorkspaceViewModel &workspace, DocumentTabs *tabs,
                             QString directory, bool remember)
    : QObject(window), window_(window), workspace_(workspace), tabs_(tabs), directory_(std::move(directory)),
      remember_(remember)
{
    timer_.setInterval(3000);
    connect(&timer_, &QTimer::timeout, this, &EditorSession::checkpoint);
    for (int i = 0; i < workspace.count(); ++i)
        watch(workspace.document(i));
    connect(&workspace, &WorkspaceViewModel::documentAdded, this, [this](int i) { watch(workspace_.document(i)); });
    connect(&workspace, &WorkspaceViewModel::documentRemoved, this, [this] {
        for (auto i = tracked_.begin(); i != tracked_.end();)
        {
            if (workspace_.indexOf(i.key()) < 0)
                i = tracked_.erase(i);
            else
                ++i;
        }
        QTimer::singleShot(0, this, &EditorSession::checkpoint);
    });
}

void EditorSession::watch(Doc *doc)
{
    tracked_[doc].number = ++nextNumber_;
    const auto baseline = [this, doc] {
        if (!tracked_.contains(doc))
            return;
        auto &state = tracked_[doc];
        if (!state.recovered.isEmpty() && !doc->path().isEmpty())
        {
            tabs_->strip(workspace_.indexOf(doc))->hide();
            state.recovered.clear();
            doc->setProperty("recoveredTab", false);
        }
        // This is the decoded saved text. A save concurrent with more typing has
        // no reliable base here, so treat its draft conservatively on restart.
        state.base = {};
        if (!doc->isDirty() && !doc->path().isEmpty())
            state.base = QtConcurrent::run(session::fingerprint, doc->text());
    };
    connect(doc, &Doc::opened, this, baseline);
    connect(doc, &Doc::reloaded, this, baseline);
    connect(doc, &Doc::saved, this, baseline);
    connect(doc, &Doc::dirtyChanged, this, [this, doc] { label(doc); });
    connect(doc, &Doc::pathChanged, this, [this, doc] { label(doc); });
    label(doc);
}

bool EditorSession::customized(Doc *doc)
{
    return !doc->property("tabTitle").toString().isEmpty() || doc->property("pinned").toBool() ||
           doc->property("tabColor").toInt() != 0 || doc->property("recoveredTab").toBool();
}

QString EditorSession::name(Doc *doc) const
{
    if (!doc->path().isEmpty())
        return doc->displayName();
    const auto title = doc->property("tabTitle").toString();
    if (!title.isEmpty())
        return title;
    const auto it = tracked_.constFind(doc);
    if (it == tracked_.cend())
        return doc->displayName();
    return it->recovered.isEmpty() ? QString("Untitled %1").arg(it->number)
                                   : QString("Recovered — %1").arg(QFileInfo(it->recovered).fileName());
}

void EditorSession::label(Doc *doc)
{
    const int i = workspace_.indexOf(doc);
    if (i < 0 || !tracked_.contains(doc))
        return;
    if (!doc->path().isEmpty())
        doc->setProperty("tabTitle", QVariant());
    QString title = name(doc);
    tabs_->setTabText(i, (doc->isDirty() ? "*" : "") + title.replace("&", "&&"));
    const auto &track = tracked_[doc];
    if (!track.recovered.isEmpty() && doc->path().isEmpty())
        tabs_->setTabToolTip(i, QDir::toNativeSeparators(track.recovered));
    const int color = doc->property("tabColor").toInt();
    using namespace titania::colors;
    const QRgb colors[] = {text, success, warning, error};
    auto *bar = tabs_->tabBar();
    bar->setTabTextColor(i, color >= 1 && color <= 3 ? QColor::fromRgba(colors[color]) : QColor());
    const bool pinned = doc->property("pinned").toBool();
    if (pinned == tabs_->tabIcon(i).isNull())
        tabs_->setTabIcon(i, pinned ? titania::fluentIcon(u'\uE718') : QIcon());
    if (workspace_.current() == doc)
        window_->updateCaption();
    window_->refreshDocuments();
    window_->updatePanes();
}

void EditorSession::begin(QStringList paths)
{
    pending_ = std::move(paths);
    if (!remember_)
    {
        restored();
        return;
    }
    window_->setEnabled(false);
    status("Restoring tabs…");
    asyncJob<session::Snapshot>(
        this, [dir = directory_] { return session::read(dir); },
        [this](session::Snapshot state) { restore(std::move(state)); });
}

void EditorSession::activate(QStringList paths)
{
    pending_ += paths;
    if (!restoring_ && !closing_)
        sendFiles();
}

void EditorSession::sendFiles()
{
    for (const auto &path : std::exchange(pending_, QStringList{}))
        window_->openFile(path);
    if (window_->isMinimized())
        window_->showNormal();
    window_->raise();
    window_->activateWindow();
}

void EditorSession::restore(session::Snapshot state)
{
    blocked_ = state.blocked;
    if (blocked_)
    {
        window_->remember_->setChecked(false);
        window_->remember_->setEnabled(false);
    }
    if (!state.warning.isEmpty())
        warnings_ << state.warning;
    if (state.tabs.isEmpty())
    {
        restored();
        return;
    }
    active_ = state.active;
    remaining_ = static_cast<int>(state.tabs.size());
    for (int i = 1; i < remaining_; ++i)
        workspace_.newDocument();
    for (int i = 0; i < state.tabs.size(); ++i)
    {
        auto *doc = workspace_.document(i);
        auto &track = tracked_[doc];
        const auto &tab = state.tabs[i];
        doc->setProperty("restorePane", tab.pane);
        track.number = tab.number;
        nextNumber_ = qMax(nextNumber_, track.number);
        track.recovered = tab.recoveredFrom;
        restoreTab(doc, tab);
    }
}

void EditorSession::restoreTab(Doc *doc, session::Tab tab)
{
    if (tab.path.isEmpty())
    {
        settle(doc, tab);
        return;
    }
    // Opening a named tab through the real editor retains its file watcher,
    // encoding, original save target and the file contents as its clean state.
    doc->setProperty("sessionOpening", true);
    doc->setReloadWhenClean(false);
    auto *attempt = new QObject(this);
    connect(doc, &Doc::openFailed, attempt, [this, doc, attempt, tab] {
        attempt->deleteLater();
        settle(doc, tab, true);
    });
    connect(doc, &Doc::opened, attempt, [this, doc, attempt, tab] {
        attempt->deleteLater();
        if (!tab.dirty)
        {
            settle(doc, tab);
            return;
        }
        if (tab.baseline.isEmpty() || doc->isLossy())
        {
            settle(doc, tab, true);
            return;
        }
        auto *check = new QFutureWatcher<QByteArray>(this);
        connect(check, &QFutureWatcher<QByteArray>::finished, this, [this, check, doc, tab] {
            const auto base = check->result();
            check->deleteLater();
            settle(doc, tab,
                   base != tab.baseline || int(doc->encoding()) != tab.encoding ||
                       doc->diskState() != core::DiskState::Unchanged);
        });
        check->setFuture(tracked_[doc].base);
    });
    doc->open(tab.path);
}

void EditorSession::settle(Doc *doc, const session::Tab &tab, bool detached)
{
    doc->setProperty("sessionOpening", false);
    doc->setReloadWhenClean(true);
    auto &track = tracked_[doc];
    if (detached)
    {
        doc->clear();
        track.base = {};
        track.recovered = tab.path;
    }
    if (tab.dirty)
    {
        // A detached, deliberately emptied file still needs a dirty untitled tab.
        if (doc->path().isEmpty() && tab.text.isEmpty())
            replaceText(doc, " ");
        if (!replaceText(doc, tab.text))
        {
            blocked_ = true;
            warnings_ << "Could not restore a draft. The original session has been kept.";
        }
    }
    doc->setProperty("tabTitle", tab.title);
    doc->setProperty("pinned", tab.pinned);
    doc->setProperty("tabColor", tab.color);
    doc->setProperty("recoveredTab", !track.recovered.isEmpty());
    const int index = workspace_.indexOf(doc);
    auto *e = tabs_->editor(index);
    e->setProperty("languageOverride", tab.language);
    window_->configureEditor(e);
    label(doc);
    if (!track.recovered.isEmpty())
    {
        auto *strip = tabs_->strip(index);
        strip->show(MessageStrip::Kind::Warning, tab.dirty ? "Recovered as a separate draft" : "File unavailable",
                    QDir::toNativeSeparators(track.recovered) +
                        (tab.dirty ? " changed or could not be verified. Save As to keep your edits separately."
                                   : " could not be opened. No unsaved text was stored for this tab."));
    }
    const auto end = static_cast<qint64>(doc->length());
    e->send(SCI_SETSEL, qBound<qint64>(0, tab.anchor, end), qBound<qint64>(0, tab.caret, end));
    for (int line : tab.bookmarks)
        if (line >= 0 && line < e->lineCount())
            e->send(SCI_MARKERADD, line, 0);
    e->send(SCI_SETFIRSTVISIBLELINE, tab.firstLine);
    e->send(SCI_SETXOFFSET, tab.xOffset);
    if (--remaining_ == 0)
        restored();
}

void EditorSession::restored()
{
    workspace_.setCurrentIndex(active_);
    restoring_ = false;
    window_->setEnabled(!closing_);
    window_->restorePanes();
    if (remember_ && !blocked_)
        timer_.start();
    if (!warnings_.isEmpty())
        onError(warnings_.join("\n"));
    warnings_.clear();
    if (checkpointPending_)
        QTimer::singleShot(0, this, &EditorSession::checkpoint);
    status(workspace_.count() > 1 ? QString("Restored %1 tabs").arg(workspace_.count()) : "Ready");
    sendFiles();
    if (tabs_->currentEditor())
        tabs_->currentEditor()->setFocus();
    if (closing_)
        QTimer::singleShot(0, this, &EditorSession::save);
}

void EditorSession::toggle(bool remember)
{
    if (blocked_ || restoring_ || closing_)
        return;
    remember_ = remember;
    if (remember)
        clearPending_ = false;
    QSettings().setValue("session/remember", remember);
    signature_.clear();
    if (remember_)
        timer_.start();
    else
    {
        timer_.stop();
        clearPending_ = true;
        QSettings().remove("session/files");
        for (auto &record : tracked_)
        {
            record.id.clear();
            record.text.clear();
        }
    }
    checkpoint();
}

void EditorSession::checkpoint()
{
    if (restoring_ || blocked_ || closing_ || (!remember_ && !clearPending_))
        return;
    if (writing_)
    {
        checkpointPending_ = true;
        return;
    }
    save();
}

void EditorSession::finish()
{
    if (closing_)
        return;
    QApplication::inputMethod()->commit();
    closing_ = true;
    timer_.stop();
    window_->setEnabled(false);
    if (!restoring_ && !writing_)
        QTimer::singleShot(0, this, &EditorSession::save);
}

session::Tab EditorSession::captureTab(int i)
{
    auto *doc = workspace_.document(i);
    const auto &track = tracked_[doc];
    auto *e = tabs_->editor(i);
    session::Tab t;
    t.pane = doc->property("visiblePane").toInt();
    t.title = doc->property("tabTitle").toString();
    t.color = doc->property("tabColor").toInt();
    t.pinned = doc->property("pinned").toBool();
    t.number = track.number;
    t.recoveredFrom = track.recovered;
    t.path = doc->path();
    t.dirty = doc->isDirty();
    t.encoding = static_cast<int>(doc->encoding());
    t.language = e->property("languageOverride").toString();
    t.anchor = e->send(SCI_GETANCHOR);
    t.caret = e->send(SCI_GETCURRENTPOS);
    t.firstLine = e->send(SCI_GETFIRSTVISIBLELINE);
    t.xOffset = e->send(SCI_GETXOFFSET);
    for (auto line = e->send(SCI_MARKERNEXT, 0, 1); line >= 0; line = e->send(SCI_MARKERNEXT, line + 1, 1))
        t.bookmarks << static_cast<int>(line);
    return t;
}

bool EditorSession::capture(session::Snapshot &snapshot, QByteArray &signature, bool fresh)
{
    for (int i = 0; i < workspace_.count(); ++i)
    {
        auto *doc = workspace_.document(i);
        if (doc->isBusy() || tracked_[doc].base.isRunning())
            return false;
    }
    QDataStream check(&signature, QIODevice::WriteOnly);
    snapshot.active = workspace_.currentIndex();
    check << snapshot.active;
    for (int i = 0; i < workspace_.count(); ++i)
    {
        auto *doc = workspace_.document(i);
        auto &track = tracked_[doc];
        auto t = captureTab(i);
        if (t.dirty)
        {
            const bool changed = track.id.isEmpty() || track.version != doc->revision();
            if (changed)
            {
                track.version = doc->revision();
                track.text = doc->text();
            }
            // Publish a fresh copy on exit even if a previous backup went missing.
            if (fresh || changed)
                track.id = session::newId();
            t.draft = track.id;
            t.text = track.text;
            if (track.base.isFinished() && track.base.resultCount())
                t.baseline = track.base.result();
        }
        else
        {
            track.id.clear();
            track.text.clear();
        }
        check << t.pane << t.title << t.pinned << t.color << t.path << t.number << t.recoveredFrom << t.language
              << t.draft << t.baseline << t.encoding << t.anchor << t.caret << t.firstLine << t.xOffset
              << t.bookmarks;
        snapshot.tabs.append(std::move(t));
    }
    return true;
}

void EditorSession::rememberClosed(int index)
{
    auto *doc = workspace_.document(index);
    // Never keep text the user explicitly discarded.
    if (doc->path().isEmpty() && (doc->isDirty() || !customized(doc)))
        return;
    auto t = captureTab(index);
    t.dirty = false;
    closed_.prepend(std::move(t));
    if (closed_.size() > 40)
        closed_.removeLast();
}

QStringList EditorSession::closedNames() const
{
    QStringList result;
    for (const auto &tab : closed_)
        result << (!tab.path.isEmpty()
                       ? QDir::toNativeSeparators(tab.path)
                       : (!tab.title.isEmpty() ? tab.title : QString("Untitled %1").arg(tab.number)));
    return result;
}

void EditorSession::reopen(int index)
{
    if (index < 0 || index >= closed_.size() || restoring_ || closing_ || namedBusy_)
        return;
    session::Snapshot state;
    state.tabs << closed_.takeAt(index);
    appendTabs(std::move(state));
}

// Named snapshots and reopened tabs merge into the window. An open file wins
// its path, and a second draft of that file becomes a separate recovery tab.
void EditorSession::appendTabs(session::Snapshot state)
{
    restoring_ = true;
    window_->setEnabled(false);
    timer_.stop();
    active_ = workspace_.currentIndex();
    const bool reuse =
        workspace_.count() == 1 && workspace_.current()->isUntouched() && !customized(workspace_.current());
    workspace_.setCurrentIndex(workspace_.count() - 1);
    QList<QPair<Doc *, session::Tab>> pending;
    for (int i = 0; i < state.tabs.size(); ++i)
    {
        auto tab = state.tabs[i];
        const int existing = tab.path.isEmpty() ? -1 : workspace_.indexOfPath(tab.path);
        if (existing >= 0 && !tab.dirty)
        {
            workspace_.document(existing)->setProperty("restorePane", tab.pane);
            if (i == state.active)
                active_ = existing;
            continue;
        }
        if (existing >= 0)
        {
            tab.recoveredFrom = tab.path;
            tab.path.clear();
        }
        auto *doc = reuse && pending.isEmpty() ? workspace_.document(0) : workspace_.newDocument();
        if (i == state.active)
            active_ = workspace_.indexOf(doc);
        tracked_[doc].recovered = tab.recoveredFrom;
        doc->setProperty("restorePane", tab.pane);
        pending.append({doc, std::move(tab)});
    }
    remaining_ = static_cast<int>(pending.size());
    if (!remaining_)
    {
        restored();
        return;
    }
    for (const auto &pair : pending)
        restoreTab(pair.first, pair.second);
}

QStringList EditorSession::names() const
{
    return QSettings().value("session/names").toStringList();
}

QString EditorSession::namedPath(const QString &name) const
{
    return directory_ + "-named/" + QString::fromLatin1(session::fingerprint(name.toUtf8()).toHex());
}

void EditorSession::saveNamed(QString name)
{
    if (namedBusy_ || closing_ || restoring_ || name.trimmed().isEmpty())
        return;
    session::Snapshot snapshot;
    QByteArray signature;
    if (!capture(snapshot, signature, true))
    {
        status("Wait for the current file operation to finish and save the session again.");
        return;
    }
    namedBusy_ = true;
    status("Saving session…");
    asyncJob<QString>(
        this, [path = namedPath(name), state = std::move(snapshot)] { return session::write(path, state); },
        [this, name](QString error) {
            namedBusy_ = false;
            if (!error.isEmpty())
            {
                onError(error);
                return;
            }
            auto list = names();
            if (!list.contains(name))
                list << name;
            list.sort(Qt::CaseInsensitive);
            QSettings().setValue("session/names", list);
            status("Saved session • " + name);
        });
}

void EditorSession::loadNamed(QString name)
{
    if (namedBusy_ || closing_ || restoring_ || !names().contains(name))
        return;
    namedBusy_ = true;
    window_->setEnabled(false);
    status("Opening session…");
    asyncJob<session::Snapshot>(
        this, [dir = namedPath(name)] { return session::read(dir); },
        [this](session::Snapshot state) {
            namedBusy_ = false;
            window_->setEnabled(true);
            if (state.tabs.isEmpty())
            {
                onError(state.warning.isEmpty() ? QString("This session could not be found.") : state.warning);
                sendFiles();
                return;
            }
            if (!state.warning.isEmpty())
                warnings_ << state.warning;
            appendTabs(std::move(state));
        });
}

void EditorSession::deleteNamed(QString name)
{
    if (namedBusy_ || closing_ || restoring_ || !names().contains(name))
        return;
    namedBusy_ = true;
    asyncJob<QString>(
        this, [dir = namedPath(name)] { return session::write(dir, {}); },
        [this, name](QString error) {
            namedBusy_ = false;
            if (!error.isEmpty())
            {
                onError(error);
                return;
            }
            auto list = names();
            list.removeAll(name);
            QSettings().setValue("session/names", list);
            status("Removed session • " + name);
        });
}

void EditorSession::save()
{
    // A previous write can finish while a named session is still opening.
    if (restoring_ || writing_)
        return;
    if (blocked_)
    {
        closing_ = false;
        window_->setEnabled(true);
        onError("Session protection is paused. Save your documents and use Close all before exiting.");
        return;
    }
    session::Snapshot snapshot;
    QByteArray signature;
    if (remember_ && !clearPending_)
    {
        if (!capture(snapshot, signature, closing_))
        {
            if (closing_)
                QTimer::singleShot(80, this, &EditorSession::save);
            return;
        }
        if (!closing_ && signature == signature_)
            return;
    }
    checkpointPending_ = false;
    signature_ = signature;
    clearPending_ = false;
    writing_ = true;
    asyncJob<QString>(
        this, [dir = directory_, snapshot = std::move(snapshot)] { return session::write(dir, snapshot); },
        [this, final = closing_](QString error) {
            writing_ = false;
            if (!error.isEmpty())
            {
                signature_.clear();
                if (!remember_)
                {
                    clearPending_ = true;
                    if (!closing_)
                    {
                        timer_.start();
                        if (!warned_)
                        {
                            warned_ = true;
                            onError("Jupiter could not clear the session backup. It will retry. " + error);
                        }
                        return;
                    }
                }
                if (closing_)
                {
                    closing_ = false;
                    window_->setEnabled(true);
                    timer_.start();
                    onError("Jupiter stayed open because it could not save your session. " + error);
                }
                else if (!warned_)
                {
                    warned_ = true;
                    onError("The latest changes have not been backed up. " + error);
                }
                return;
            }
            warned_ = false;
            if (final)
            {
                onClose();
                return;
            }
            if (!remember_ && !clearPending_)
                timer_.stop();
            if (closing_ || clearPending_ || (remember_ && checkpointPending_))
                save();
        });
}
} // namespace jupiteredit::ui
