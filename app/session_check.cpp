#include "main_window.hpp"
#include "editor_session.hpp"
#include <jupiteredit/main_view_model.hpp>
#include <jupiter/document_tabs.hpp>
#include <jupiter/source_editor.hpp>
#include <QApplication>
#include <cstdio>
#include <QElapsedTimer>
#include <QFile>
#include <QSettings>
#include <QAction>
#include <QInputDialog>
#include <QLineEdit>
#include <QDockWidget>
#include <QListWidget>
#include <QKeyEvent>
#include <QTemporaryDir>
#include <QThread>

namespace jupiteredit::ui
{
namespace
{
template <class Predicate> bool waitFor(Predicate ready)
{
    QElapsedTimer time;
    time.start();
    while (!ready() && time.elapsed() < 10000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QThread::msleep(3);
    }
    return ready();
}

bool put(const QString &path, const QByteArray &content)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.flush();
}
bool append(jupiter::DocumentViewModel *doc, const QByteArray &bytes)
{
    jupiter::core::Edit edit{static_cast<std::size_t>(doc->length()), 0, bytes.toStdString()};
    return doc->applyExternalEdits({&edit, 1});
}
} // namespace

// Run the installed editor against disposable settings, files and session data.
// A nonzero exit code identifies the failed assertion by source line.
#define VERIFY_SESSION(condition)                                                                                  \
    do                                                                                                             \
    {                                                                                                              \
        if (!(condition))                                                                                          \
        {                                                                                                          \
            std::fprintf(stderr, "Session check failed at %d: %s\n", __LINE__, #condition);                        \
            return __LINE__;                                                                                       \
        }                                                                                                          \
    } while (false)
int MainWindow::checkSession()
{
    QTemporaryDir temp;
    VERIFY_SESSION(temp.isValid());
    QApplication::setQuitOnLastWindowClosed(false);
    QCoreApplication::setApplicationName("JupiterSessionTests");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
    const QString folder = temp.filePath("tabs");
    const QString first = temp.filePath("first.txt"), second = temp.filePath("second.txt"),
                  clean = temp.filePath("clean.txt");
    const QByteArray original = "original\r\n";
    for (const auto &path : {first, second, clean})
        VERIFY_SESSION(put(path, original));
    QString error;
    auto start = [&](MainWindow &window, const QString &dir) {
        QElapsedTimer clock;
        clock.start();
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        window.startSession(dir, {});
        window.session_->onError = [&error](QString message) { error = message; };
        const bool ok = waitFor([&] { return !window.session_->restoring(); }) && error.isEmpty();
        std::fprintf(stderr, "Open %d tabs in %lld ms\n", window.tabs_->count(), clock.elapsed());
        return ok;
    };
    auto exitWindow = [&](MainWindow &window) {
        QElapsedTimer clock;
        clock.start();
        window.close();
        const bool ok = waitFor([&] { return !window.isVisible() || !error.isEmpty(); }) && error.isEmpty();
        std::fprintf(stderr, "Close %d tabs in %lld ms\n", window.tabs_->count(), clock.elapsed());
        return ok;
    };
    // Simulate losing the process after a completed checkpoint. Do not run
    // the normal close handler or let it write the post-checkpoint edit.
    const auto interrupted = temp.filePath("interrupted");
    const QByteArray baseline = "🌒 é\r\nΚαλημέρα\n末尾\r";
    {
        MainViewModel vm;
        MainWindow w(vm);
        VERIFY_SESSION(start(w, interrupted));
        VERIFY_SESSION(append(&w.current(), baseline));
        w.session_->checkpoint();
        VERIFY_SESSION(
            waitFor([&] { return !w.session_->writing() && QFile::exists(interrupted + "/tabs.session"); }));
        VERIFY_SESSION(append(&w.current(), "pending"));
    }
    {
        MainViewModel vm;
        MainWindow w(vm);
        VERIFY_SESSION(start(w, interrupted));
        VERIFY_SESSION(w.current().text() == baseline && w.editor()->editorText() == baseline);
        const auto path = temp.filePath("mixed-utf16.txt");
        using Encoding = jupiter::core::Encoding;
        w.current().saveAs(path, Encoding::Utf16Le);
        VERIFY_SESSION(waitFor([&] { return !w.current().isBusy(); }));
        VERIFY_SESSION(!w.current().isDirty() && w.current().encoding() == Encoding::Utf16Le);
        auto *other = vm.workspace().newDocument();
        const auto copy = temp.filePath("mixed-copy.txt");
        QFile source(path);
        VERIFY_SESSION(source.open(QIODevice::ReadOnly));
        const auto originalBytes = source.readAll();
        VERIFY_SESSION(originalBytes.startsWith("\xff\xfe") && put(copy, originalBytes));
        other->open(copy);
        VERIFY_SESSION(waitFor([&] { return !other->isBusy(); }));
        VERIFY_SESSION(other->encoding() == Encoding::Utf16Le && other->text() == baseline);
        VERIFY_SESSION(append(other, "1"));
        other->save();
        VERIFY_SESSION(waitFor([&] { return !other->isBusy(); }));
        QFile saved(copy);
        VERIFY_SESSION(saved.open(QIODevice::ReadOnly));
        VERIFY_SESSION(saved.readAll() == originalBytes + QByteArray("1\0", 2));
        VERIFY_SESSION(exitWindow(w));
    }
    QList<QByteArray> expected;
    QStringList labels;
    {
        MainViewModel vm;
        MainWindow w(vm);
        VERIFY_SESSION(start(w, folder));
        auto &ws = vm.workspace();
        for (int i = 0; i < 15; ++i)
        {
            auto *doc = i == 0 ? ws.current() : ws.newDocument();
            if (i != 5)
                VERIFY_SESSION(append(doc, QByteArray::number(i) + " notes — ♞\r\nline two\n"));
        }
        for (const auto &path : {first, second, clean})
        {
            auto *doc = ws.newDocument();
            doc->open(path);
            VERIFY_SESSION(waitFor([&] { return !doc->isBusy(); }) && doc->text() == original);
            if (path != clean)
                VERIFY_SESSION(append(doc, "edited"));
        }
        ws.move(10, 1);
        ws.setCurrentIndex(3);
        w.editor()->setProperty("languageOverride", "Python");
        w.editor()->send(SCI_SETSEL, 1, 5);
        w.editor()->send(SCI_MARKERADD, 1, 0);
        // Wait for the actual timer, then type between checkpoints and exit immediately.
        VERIFY_SESSION(waitFor([&] { return QFile::exists(folder + "/tabs.session") && !w.session_->writing(); }));
        auto backup = session::read(folder);
        VERIFY_SESSION(backup.tabs.size() == 18 && backup.tabs[3].text == ws.current()->text());
        auto *typed = w.tabs_->editor(0);
        typed->send(SCI_GOTOPOS, typed->send(SCI_GETLENGTH));
        QKeyEvent key(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, "x");
        QApplication::sendEvent(typed, &key);
        VERIFY_SESSION(ws.document(0)->text() == backup.tabs[0].text + "x");
        for (int i = 0; i < ws.count(); ++i)
        {
            expected << ws.document(i)->text();
            labels << w.tabs_->tabText(i);
        }
        VERIFY_SESSION(exitWindow(w));
    }
    {
        MainViewModel vm;
        MainWindow w(vm);
        VERIFY_SESSION(start(w, folder));
        auto &ws = vm.workspace();
        VERIFY_SESSION(ws.count() == expected.size() && ws.currentIndex() == 3);
        for (int i = 0; i < ws.count(); ++i)
        {
            auto *doc = ws.document(i);
            VERIFY_SESSION(doc->text() == expected[i]);
            VERIFY_SESSION(w.tabs_->editor(i)->send(SCI_GETLENGTH) == expected[i].size());
            VERIFY_SESSION(doc->isDirty() == (!expected[i].isEmpty() && i != 17));
            VERIFY_SESSION(w.tabs_->tabText(i) == labels[i]);
        }
        VERIFY_SESSION(ws.document(15)->path() == first && ws.document(16)->path() == second);
        VERIFY_SESSION(w.editor()->send(SCI_GETANCHOR) == 1 && w.editor()->send(SCI_GETCURRENTPOS) == 5);
        VERIFY_SESSION((w.editor()->send(SCI_MARKERGET, 1) & 1) != 0);
        VERIFY_SESSION(w.editor()->property("languageOverride").toString() == "Python");
        VERIFY_SESSION(append(ws.document(0), " more text"));
        w.session_->checkpoint();
        VERIFY_SESSION(exitWindow(w));
    }
    QFile disk(first);
    VERIFY_SESSION(disk.open(QIODevice::ReadOnly) && disk.readAll() == original);
    disk.close();
    VERIFY_SESSION(put(first, "external") && QFile::remove(second) && put(clean, "updated"));
    {
        MainViewModel vm;
        MainWindow w(vm);
        VERIFY_SESSION(start(w, folder));
        auto &ws = vm.workspace();
        VERIFY_SESSION(ws.count() == 18 && ws.document(0)->text() == expected[0] + " more text");
        for (int i : {15, 16})
        {
            auto *doc = ws.document(i);
            VERIFY_SESSION(doc->path().isEmpty() && doc->isDirty() && doc->text() == expected[i]);
        }
        VERIFY_SESSION(ws.document(17)->text() == "updated" && !ws.document(17)->isDirty());
        VERIFY_SESSION(disk.open(QIODevice::ReadOnly) && disk.readAll() == "external");
        disk.close();
        w.closeDocument(17);
        VERIFY_SESSION(exitWindow(w));
    }
    VERIFY_SESSION(session::read(folder).tabs.size() == 17);
    {
        MainViewModel vm;
        MainWindow w(vm);
        const auto blocked = temp.filePath("blocked");
        VERIFY_SESSION(put(blocked, "file in the way"));
        VERIFY_SESSION(start(w, blocked));
        VERIFY_SESSION(append(vm.workspace().current(), "stay open"));
        w.close();
        VERIFY_SESSION(waitFor([&] { return !error.isEmpty(); }));
        VERIFY_SESSION(w.isVisible() && w.isEnabled() && vm.workspace().current()->text() == "stay open");
        error.clear();
        VERIFY_SESSION(QFile::remove(blocked) && exitWindow(w));
    }
    {
        MainViewModel vm;
        MainWindow w(vm);
        VERIFY_SESSION(start(w, folder));
        VERIFY_SESSION(vm.workspace().count() == 17 && vm.workspace().document(15)->text() == expected[15]);
        w.session_->toggle(false);
        VERIFY_SESSION(waitFor([&] { return !w.session_->writing(); }));
        VERIFY_SESSION(session::read(folder).tabs.isEmpty() && vm.workspace().count() == 17);
        w.session_->toggle(true);
        VERIFY_SESSION(exitWindow(w));
        VERIFY_SESSION(session::read(folder).tabs.size() == 17);
    }
    const auto tabsDir = temp.filePath("tab-management");
    const QString title = "Notes & ideas ♞";
    const QString sessionName = "Round 1 / scratch";
    const auto rename = [&](MainWindow &w, QString name) {
        auto *action = w.findChild<QAction *>("renameTab");
        if (!action || !action->isEnabled())
            return false;
        QTimer::singleShot(0, &w, [name] {
            for (auto *widget : QApplication::topLevelWidgets())
            {
                if (auto *dialog = qobject_cast<QInputDialog *>(widget))
                {
                    dialog->setTextValue(name);
                    dialog->accept();
                }
            }
        });
        action->trigger();
        return w.current().property("tabTitle").toString() == name;
    };
    {
        MainViewModel vm;
        MainWindow w(vm);
        auto &ws = vm.workspace();
        VERIFY_SESSION(start(w, tabsDir));
        VERIFY_SESSION(rename(w, title));
        auto *notes = ws.current();
        VERIFY_SESSION(notes->path().isEmpty() && !notes->isDirty());
        VERIFY_SESSION(w.windowTitle().contains(title));
        auto *pinned = w.openFile(clean);
        VERIFY_SESSION(waitFor([&] { return !pinned->isBusy(); }));
        VERIFY_SESSION(ws.count() == 2 && ws.document(0) == notes);
        w.findChild<QAction *>("pinTab")->trigger();
        VERIFY_SESSION(pinned->property("pinned").toBool());
        ws.setCurrentIndex(0);
        w.findChild<QAction *>("tabColor1")->trigger();
        VERIFY_SESSION(append(notes, "draft") && w.tabs_->tabText(0) == "*Notes && ideas ♞");
        w.saveCopy(temp.filePath("copy.txt"));
        VERIFY_SESSION(waitFor([&] { return !w.copying_; }));
        QFile copy(temp.filePath("copy.txt"));
        VERIFY_SESSION(copy.open(QIODevice::ReadOnly) && copy.readAll() == "draft" && notes->path().isEmpty() &&
                       notes->isDirty());
        ws.setCurrentIndex(1);
        auto *idle = w.openFile(first);
        VERIFY_SESSION(waitFor([&] { return !idle->isBusy(); }));
        ws.newDocument();
        auto *pending = ws.newDocument();
        pending->open(first);
        w.closeGroup(CloseGroup::Unchanged);
        VERIFY_SESSION(ws.count() == 3 && ws.document(0) == notes && ws.document(1) == pinned &&
                       ws.document(2) == pending);
        VERIFY_SESSION(waitFor([&] { return !pending->isBusy(); }));
        VERIFY_SESSION(append(pending, "changed"));
        w.closeGroup(CloseGroup::Unchanged);
        VERIFY_SESSION(ws.count() == 3 && pending->isDirty());
        w.documentDock_->show();
        w.documentFilter_->setText("ideas");
        VERIFY_SESSION(waitFor([&] { return w.documents_->count() == 1; }));
        w.documentFilter_->returnPressed();
        VERIFY_SESSION(ws.current() == notes);
        w.documentDock_->hide();
        VERIFY_SESSION(exitWindow(w));
    }
    {
        MainViewModel vm;
        MainWindow w(vm);
        auto &ws = vm.workspace();
        VERIFY_SESSION(start(w, tabsDir));
        VERIFY_SESSION(ws.count() == 3 && w.windowTitle().contains(title) && ws.currentIndex() == 0);
        VERIFY_SESSION(ws.current()->isDirty() && ws.current()->text() == "draft" &&
                       ws.current()->path().isEmpty());
        VERIFY_SESSION(ws.current()->property("tabColor").toInt() == 1 &&
                       ws.document(1)->property("pinned").toBool());
        VERIFY_SESSION(ws.document(2)->path() == first && ws.document(2)->isDirty());
        w.session_->saveNamed(sessionName);
        VERIFY_SESSION(waitFor([&] { return !w.session_->namedBusy(); }) &&
                       w.session_->names().contains(sessionName));
        VERIFY_SESSION(append(ws.current(), " later"));
        w.session_->loadNamed(sessionName);
        VERIFY_SESSION(waitFor([&] { return !w.session_->namedBusy() && !w.session_->restoring(); }));
        VERIFY_SESSION(ws.count() == 5 && ws.document(0)->text() == "draft later" &&
                       ws.document(3)->text() == "draft");
        VERIFY_SESSION(ws.document(4)->path().isEmpty() && ws.document(4)->isDirty());
        w.session_->deleteNamed(sessionName);
        VERIFY_SESSION(waitFor([&] { return !w.session_->namedBusy(); }) &&
                       !w.session_->names().contains(sessionName));
        ws.setCurrentIndex(1);
        w.findChild<QAction *>("pinTab")->trigger();
        w.closeGroup(CloseGroup::Unchanged);
        VERIFY_SESSION(ws.count() == 4 && ws.indexOfPath(clean) < 0);
        w.session_->reopen();
        VERIFY_SESSION(waitFor([&] { return !w.session_->restoring(); }) && ws.count() == 5 &&
                       ws.current()->path() == clean);
        VERIFY_SESSION(exitWindow(w));
    }
    {
        MainViewModel vm;
        MainWindow w(vm);
        VERIFY_SESSION(start(w, temp.filePath("blank")));
        vm.workspace().newDocument();
        w.closeGroup(CloseGroup::Unchanged);
        VERIFY_SESSION(vm.workspace().count() == 1 && w.current().isUntouched());
        auto &ws = vm.workspace();
        auto *left = ws.current();
        auto *center = ws.newDocument();
        auto *right = ws.newDocument();
        ws.setCurrentIndex(1);
        w.closeGroup(CloseGroup::Left);
        VERIFY_SESSION(ws.count() == 2 && ws.indexOf(left) < 0 && ws.current() == center &&
                       ws.document(1) == right);
        w.closeGroup(CloseGroup::Right);
        VERIFY_SESSION(ws.count() == 1 && ws.current() == center);
        VERIFY_SESSION(rename(w, "Temporary title"));
        VERIFY_SESSION(rename(w, QString()) && !w.windowTitle().contains("Temporary title"));
        VERIFY_SESSION(rename(w, "Saved name"));
        VERIFY_SESSION(append(center, "new document"));
        const QString path = temp.filePath("real name.txt");
        center->saveAs(path);
        VERIFY_SESSION(waitFor([&] { return !center->isBusy(); }) && center->path() == path);
        VERIFY_SESSION(!center->isDirty() && w.windowTitle().contains("real name.txt"));
        VERIFY_SESSION(center->property("tabTitle").toString().isEmpty());
        ws.newDocument();
        w.closeGroup(CloseGroup::Others);
        VERIFY_SESSION(ws.count() == 1 && ws.current()->isUntouched());
        VERIFY_SESSION(exitWindow(w));
    }
    return 0;
}
#undef VERIFY_SESSION
} // namespace jupiteredit::ui
