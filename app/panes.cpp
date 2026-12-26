#include "main_window.hpp"
#include "editor_session.hpp"
#include <jupiteredit/main_view_model.hpp>
#include <jupiter/document_tabs.hpp>
#include <jupiter/message_strip.hpp>
#include <jupiter/source_editor.hpp>
#include <QApplication>
#include <QComboBox>
#include <QMenu>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace jupiteredit::ui
{
using Doc = jupiter::DocumentViewModel;
using Editor = jupiter::SourceEditor;
using Workspace = jupiter::WorkspaceViewModel;

// A document keeps exactly one editor, strip and undo stack. In split mode
// its tab page lends both widgets to a pane until the pane changes documents.
class EditorPanes final : public QObject
{
    friend class MainWindow;
    struct Side
    {
        QWidget *host = nullptr;
        QVBoxLayout *layout = nullptr;
        QComboBox *picker = nullptr;
        QPointer<Doc> doc;
        QPointer<QWidget> page;
        QPointer<Editor> editor;
        QPointer<jupiter::MessageStrip> strip;
        QMetaObject::Connection scrolling;
    };
    MainWindow *window;
    Workspace &ws;
    jupiter::DocumentTabs *tabs;
    QSplitter *split;
    Side sides[2];
    int active = 0;
    bool shown = false, changing = false, pending = false, scrolling = false;
    QAction *toggle, *swap, *other, *stack, *sync, *join;
    int ratio = 500;

  public:
    EditorPanes(MainWindow *w, QMenu *view)
        : QObject(w), window(w), ws(w->viewModel_.workspace()), tabs(w->tabs_),
          split(new QSplitter(Qt::Horizontal, w->centralWidget()))
    {
        split->setChildrenCollapsible(false);
        split->setObjectName("editorSplitter");
        static_cast<QVBoxLayout *>(w->centralWidget()->layout())->insertWidget(1, split, 1);
        split->hide();
        for (int i : {0, 1})
        {
            auto &side = sides[i];
            side.host = new QWidget(split);
            side.host->setMinimumWidth(160);
            side.layout = new QVBoxLayout(side.host);
            side.layout->setContentsMargins(0, 0, 0, 0);
            side.layout->setSpacing(2);
            auto *row = new QHBoxLayout;
            side.picker = new QComboBox;
            side.picker->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            side.picker->setMinimumContentsLength(5);
            side.picker->setAccessibleName(i ? "Second document" : "First document");
            row->addWidget(side.picker, 1);
            auto *single = new QToolButton;
            single->setText("Single view");
            single->setToolTip("Show just this document and keep all tabs open");
            row->addWidget(single);
            side.layout->addLayout(row);
            connect(single, &QToolButton::clicked, this, [this, i] {
                activate(i);
                disable();
            });
            connect(side.picker, &QComboBox::activated, this, [this, i](int index) {
                auto *doc = ws.document(index);
                if (!doc)
                    return;
                if (doc == sides[1 - i].doc)
                {
                    swapSides();
                    activate(i);
                }
                else
                {
                    active = i;
                    ws.setCurrentIndex(index);
                    update();
                    activate(i);
                }
            });
        }
        view->addSeparator();
        toggle = view->addAction("Side by side", QKeySequence("Ctrl+\\"), this, [this] {
            if (shown)
                disable();
            else
                enable();
        });
        toggle->setObjectName("sideBySide");
        toggle->setCheckable(true);
        other = view->addAction("Focus other pane", QKeySequence("F6"), this, [this] { activate(1 - active); });
        swap = view->addAction("Swap panes", this, [this] { swapSides(); });
        stack = view->addAction("Stack panes vertically");
        stack->setCheckable(true);
        stack->setChecked(QSettings().value("panes/stacked", false).toBool());
        split->setOrientation(stack->isChecked() ? Qt::Vertical : Qt::Horizontal);
        connect(stack, &QAction::toggled, this, [this](bool on) {
            split->setOrientation(on ? Qt::Vertical : Qt::Horizontal);
            QSettings().setValue("panes/stacked", on);
            sizes();
        });
        sync = view->addAction("Scroll panes together");
        sync->setCheckable(true);
        sync->setChecked(QSettings().value("panes/sync", false).toBool());
        connect(sync, &QAction::toggled, this, [this](bool on) {
            QSettings().setValue("panes/sync", on);
            if (on)
                alignScroll(active);
        });
        join = view->addAction("Return to one pane", this, [this] { disable(); });
        if (auto *menu = w->findChild<QMenu *>("tabMenu"))
        {
            menu->addSeparator();
            menu->addAction(toggle);
            menu->addAction(swap);
            menu->addAction(other);
        }
        actions();
        ratio = qBound(100, QSettings().value("panes/ratio", 500).toInt(), 900);
        connect(split, &QSplitter::splitterMoved, this, [this] {
            const auto lengths = split->sizes();
            ratio = qBound(100, 1000 * lengths[0] / qMax(1, lengths[0] + lengths[1]), 900);
        });
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
            if (!shown || changing || !now || !window->isVisible())
                return;
            for (int i : {0, 1})
            {
                auto &s = sides[i];
                if (!s.editor || (now != s.editor && !s.editor->isAncestorOf(now)))
                    continue;
                active = i;
                ws.setCurrentIndex(ws.indexOf(s.doc));
                break;
            }
        });
        connect(tabs, &jupiter::DocumentTabs::currentEditorChanged, this, [this] { update(); });
        connect(&ws, &Workspace::documentAdded, this, [this] { queueLabels(); });
        connect(&ws, &Workspace::documentMoved, this, [this] { queueLabels(); });
        connect(&ws, &Workspace::documentRemoved, this, [this] {
            if (!shown)
                return;
            if (ws.count() < 2)
            {
                disable();
                return;
            }
            update();
            queueLabels();
        });
    }

  private:
    bool eventFilter(QObject *target, QEvent *event) override
    {
        if (shown && !changing && event->type() == QEvent::MouseButtonPress)
        {
            for (int i : {0, 1})
                if (sides[i].editor && target == sides[i].editor->viewport() && active != i)
                    activate(i);
        }
        return false;
    }
    void actions()
    {
        toggle->setChecked(shown);
        for (auto *a : {other, swap, stack, sync, join})
            a->setEnabled(shown);
    }
    void sizes()
    {
        split->setSizes({ratio, 1000 - ratio});
    }
    void activate(int i)
    {
        if (!shown || !sides[i].doc)
            return;
        active = i;
        ws.setCurrentIndex(ws.indexOf(sides[i].doc));
        if (sides[i].editor)
            sides[i].editor->setFocus();
    }
    void labels()
    {
        if (!shown)
            return;
        for (auto &s : sides)
        {
            const QSignalBlocker block(s.picker);
            s.picker->clear();
            for (int i = 0; i < tabs->count(); ++i)
            {
                s.picker->addItem(tabs->tabIcon(i), tabs->tabText(i).replace("&&", "&"));
                s.picker->setItemData(i, tabs->tabToolTip(i), Qt::ToolTipRole);
            }
            s.picker->setCurrentIndex(ws.indexOf(s.doc));
            s.picker->setToolTip(s.picker->currentData(Qt::ToolTipRole).toString());
        }
    }
    void queueLabels()
    {
        if (!shown || pending)
            return;
        pending = true;
        QTimer::singleShot(0, this, [this] {
            pending = false;
            labels();
        });
    }
    void alignScroll(int i)
    {
        if (changing || scrolling || !shown || !sync->isChecked())
            return;
        if (!sides[i].editor || !sides[1 - i].editor)
            return;
        QScopedValueRollback guard(scrolling, true);
        const auto line = sides[i].editor->send(SCI_GETFIRSTVISIBLELINE);
        sides[1 - i].editor->send(SCI_SETFIRSTVISIBLELINE, line);
    }
    void release(int i)
    {
        auto &s = sides[i];
        disconnect(s.scrolling);
        if (s.editor)
            s.editor->viewport()->removeEventFilter(this);
        if (s.doc)
            s.doc->setProperty("visiblePane", 0);
        if (s.page && s.editor && s.strip)
        {
            auto *layout = static_cast<QVBoxLayout *>(s.page->layout());
            const bool warning = !s.strip->isHidden();
            layout->addWidget(s.strip);
            layout->addWidget(s.editor, 1);
            s.strip->setVisible(warning);
            s.editor->show();
        }
        else
        {
            if (s.editor)
                s.editor->deleteLater();
            if (s.strip)
                s.strip->deleteLater();
        }
        s.doc = nullptr;
        s.editor = nullptr;
        s.page = nullptr;
        s.strip = nullptr;
    }
    void place(int i, Doc *doc)
    {
        const int index = ws.indexOf(doc);
        if (index < 0 || !tabs->editor(index))
            return;
        auto &s = sides[i];
        if (s.doc == doc)
            return;
        release(i);
        s.doc = doc;
        s.page = tabs->widget(index);
        s.editor = tabs->editor(index);
        s.strip = tabs->strip(index);
        doc->setProperty("visiblePane", i + 1);
        auto *e = s.editor.data();
        auto first = e->send(SCI_GETFIRSTVISIBLELINE);
        const bool warning = !s.strip->isHidden();
        s.layout->addWidget(s.strip);
        s.layout->addWidget(e, 1);
        s.strip->setVisible(warning);
        e->show();
        e->send(SCI_SETFIRSTVISIBLELINE, first);
        window->configureEditor(e);
        e->viewport()->installEventFilter(this);
        s.scrolling =
            connect(e->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, i] { alignScroll(i); });
    }
    void showPair(Doc *a, Doc *b)
    {
        if (!a || !b || a == b)
            return;
        QScopedValueRollback guard(changing, true);
        if (shown)
        {
            release(0);
            release(1);
        }
        shown = true;
        active = ws.current() == b ? 1 : 0;
        place(0, a);
        place(1, b);
        tabs->setFixedHeight(tabs->tabBar()->sizeHint().height() + 2);
        split->show();
        sizes();
        labels();
        actions();
        activate(active);
    }
    void beside(const QString &path)
    {
        auto *keep = ws.current();
        if (!keep || ws.indexOfPath(path) == ws.currentIndex())
            return;
        if (shown)
            activate(1 - active);
        else if (keep->isUntouched() && ws.indexOfPath(path) < 0)
            ws.newDocument();
        auto *doc = window->openFile(path);
        if (!shown && doc && doc != keep)
            showPair(keep, doc);
    }
    void enable()
    {
        if (ws.count() == 1)
            ws.newDocument();
        auto index = ws.currentIndex();
        auto otherIndex = index == 0 ? 1 : index - 1;
        showPair(ws.document(qMin(index, otherIndex)), ws.document(qMax(index, otherIndex)));
    }
    void disable()
    {
        if (!shown)
            return;
        QScopedValueRollback guard(changing, true);
        shown = false;
        split->hide();
        tabs->setMinimumHeight(0);
        tabs->setMaximumHeight(QWIDGETSIZE_MAX);
        QSettings().setValue("panes/ratio", ratio);
        release(0);
        release(1);
        actions();
        if (auto *e = tabs->currentEditor())
            e->setFocus();
    }
    void swapSides()
    {
        if (!shown)
            return;
        showPair(sides[1].doc, sides[0].doc);
    }
    void update()
    {
        if (!shown || changing || !ws.current() || ws.count() < 2)
            return;
        if (window->session_ && window->session_->restoring())
            return;
        QScopedValueRollback guard(changing, true);
        auto *current = ws.current();
        if (current == sides[0].doc)
            active = 0;
        else if (current == sides[1].doc)
            active = 1;
        else
        {
            if (ws.indexOf(sides[0].doc) < 0)
                active = 0;
            if (ws.indexOf(sides[1].doc) < 0)
                active = 1;
            place(active, current);
        }
        const int opposite = 1 - active;
        if (ws.indexOf(sides[opposite].doc) < 0)
        {
            int alt = ws.currentIndex() > 0 ? ws.currentIndex() - 1 : 1;
            place(opposite, ws.document(alt));
        }
        for (auto &s : sides)
        {
            QSignalBlocker block(s.picker);
            s.picker->setCurrentIndex(ws.indexOf(s.doc));
        }
        queueLabels();
        if (sides[active].editor && !sides[active].editor->hasFocus())
            sides[active].editor->setFocus();
    }
    void restore()
    {
        Doc *a = nullptr;
        Doc *b = nullptr;
        for (int i = 0; i < ws.count(); ++i)
        {
            auto *doc = ws.document(i);
            const int side = doc->property("restorePane").toInt();
            if (side == 1)
                a = doc;
            if (side == 2)
                b = doc;
            doc->setProperty("restorePane", QVariant());
        }
        if (a && b && (ws.current() == a || ws.current() == b))
            showPair(a, b);
        else
            update();
    }
};

void MainWindow::buildPanes(QMenu *view)
{
    panes_ = new EditorPanes(this, view);
}
void MainWindow::updatePanes()
{
    if (panes_)
        panes_->queueLabels();
}
void MainWindow::savePaneLayout()
{
    if (panes_ && panes_->shown)
        QSettings().setValue("panes/ratio", panes_->ratio);
}
void MainWindow::openBeside(const QString &path)
{
    if (panes_)
        panes_->beside(path);
}
void MainWindow::restorePanes()
{
    if (panes_)
        panes_->restore();
}
} // namespace jupiteredit::ui

#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QThread>
#include <QTreeView>
#include <QFileSystemModel>
#include <QListWidget>
#include <QDockWidget>
#include <cstdio>

#define REQUIRE_PANES(expr)                                                                                        \
    do                                                                                                             \
    {                                                                                                              \
        if (!(expr))                                                                                               \
        {                                                                                                          \
            std::fprintf(stderr, "Pane check failed at %d: %s\n", __LINE__, #expr);                                \
            return __LINE__;                                                                                       \
        }                                                                                                          \
    } while (false)
int jupiteredit::ui::MainWindow::checkPanes()
{
    QTemporaryDir temp;
    REQUIRE_PANES(temp.isValid());
    QApplication::setQuitOnLastWindowClosed(false);
    QCoreApplication::setApplicationName("JupiterPaneTests");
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
        w.setAttribute(Qt::WA_DontShowOnScreen);
        w.show();
        w.startSession(temp.filePath("session"), {});
        return wait([&] { return !w.session_->restoring(); });
    };
    auto finish = [&](MainWindow &w) {
        w.close();
        return wait([&] { return !w.isVisible(); });
    };
    auto type = [](Editor *e) {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, "x");
        QApplication::sendEvent(e, &press);
    };
    auto click = [](Editor *e) {
        auto *vp = e->viewport();
        QPointF pt(vp->width() / 2, 20);
        for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease})
        {
            QMouseEvent event(type, pt, vp->mapToGlobal(pt), Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(vp, &event);
        }
    };
    auto seed = [](Doc *doc, QByteArray text) {
        jupiter::core::Edit edit{0, 0, text.toStdString()};
        return doc->applyExternalEdits({&edit, 1});
    };
    const auto path = temp.filePath("test.md");
    QFile f(path);
    REQUIRE_PANES(f.open(QIODevice::WriteOnly));
    f.write("# Introduction\r\n\r\n## Background\r\n");
    f.close();
    const auto lines = QByteArray("This is a line of text.\r\n").repeated(2000);
    {
        MainViewModel vm;
        MainWindow w(vm);
        REQUIRE_PANES(start(w));
        auto *p = w.panes_;
        auto &ws = vm.workspace();
        auto *a = ws.current();
        REQUIRE_PANES(seed(a, lines));
        auto *b = ws.newDocument();
        REQUIRE_PANES(seed(b, "right\r\n" + lines));
        QElapsedTimer clock;
        clock.start();
        REQUIRE_PANES(p->toggle->shortcut() == QKeySequence("Ctrl+\\"));
        p->toggle->trigger();
        REQUIRE_PANES(
            wait([&] { return p->shown && p->sides[0].editor->isVisible() && p->sides[1].editor->isVisible(); }));
        QApplication::processEvents();
        std::fprintf(stderr, "Split two 2,000-line tabs in %lld ms\n", clock.elapsed());
        auto *left = p->sides[0].editor.data();
        auto *right = p->sides[1].editor.data();
        REQUIRE_PANES(left == w.tabs_->editor(0) && right == w.tabs_->editor(1));
        REQUIRE_PANES(left->width() > 150 && left->height() > 150 &&
                      left->mapToGlobal(QPoint()).x() < right->mapToGlobal(QPoint()).x());
        REQUIRE_PANES(w.editor() == right);
        click(left);
        REQUIRE_PANES(w.editor() == left && &w.current() == a);
        type(left);
        REQUIRE_PANES(a->text() == left->editorText() && a->text().size() == lines.size() + 1 &&
                      b->text() == "right\r\n" + lines);
        w.undo_->trigger();
        REQUIRE_PANES(a->text() == lines);
        p->other->trigger();
        REQUIRE_PANES(w.editor() == right && &w.current() == b);
        p->sync->setChecked(true);
        right->send(SCI_SETFIRSTVISIBLELINE, 120);
        REQUIRE_PANES(wait([&] { return left->send(SCI_GETFIRSTVISIBLELINE) == 120; }));
        p->sync->setChecked(false);
        left->send(SCI_SETFIRSTVISIBLELINE, 40);
        REQUIRE_PANES(right->send(SCI_GETFIRSTVISIBLELINE) == 120);
        p->swap->trigger();
        REQUIRE_PANES(p->sides[0].doc == b && p->sides[1].doc == a && &w.current() == b);
        p->stack->trigger();
        REQUIRE_PANES(p->split->orientation() == Qt::Vertical);
        p->stack->trigger();
        auto *c = ws.newDocument();
        REQUIRE_PANES(p->sides[0].doc == c && p->sides[1].doc == a);
        REQUIRE_PANES(seed(c, "third"));
        p->sides[0].picker->activated(ws.indexOf(b));
        REQUIRE_PANES(p->sides[0].doc == b && p->sides[1].doc == a && w.editor() == right);
        ws.move(0, 2);
        REQUIRE_PANES(w.editor() == right && &w.current() == b);
        p->join->trigger();
        REQUIRE_PANES(!p->shown && w.editor() == right && right->isVisible() && !left->isVisible());
        REQUIRE_PANES(ws.count() == 3 && c->text() == "third");
        p->toggle->trigger();
        REQUIRE_PANES(p->shown);
        ws.setCurrentIndex(ws.indexOf(a));
        p->sides[0].picker->activated(ws.indexOf(b));
        p->sides[1].picker->activated(ws.indexOf(a));
        REQUIRE_PANES(p->sides[0].doc == b && p->sides[1].doc == a && &w.current() == a);
        REQUIRE_PANES(finish(w));
    }
    {
        MainViewModel vm;
        MainWindow w(vm);
        REQUIRE_PANES(start(w));
        auto *p = w.panes_;
        auto &ws = vm.workspace();
        REQUIRE_PANES(p->shown && ws.count() == 3);
        REQUIRE_PANES(p->sides[0].doc->text() == "right\r\n" + lines && p->sides[1].doc->text() == lines);
        REQUIRE_PANES(w.editor() == p->sides[1].editor);
        ws.close(ws.indexOf(p->sides[0].doc));
        REQUIRE_PANES(p->shown && ws.count() == 2 && w.editor()->isVisible());
        ws.close(ws.currentIndex());
        REQUIRE_PANES(ws.count() == 1 && !p->shown && w.editor()->isVisible());
        p->toggle->trigger();
        REQUIRE_PANES(p->shown && ws.count() == 2 && w.current().isUntouched());
        w.openWorkspaceFolder(temp.path());
        auto *tree = w.findChild<QTreeView *>("workspaceFiles");
        REQUIRE_PANES(tree && tree->isVisible());
        auto *model = qobject_cast<QFileSystemModel *>(tree->model());
        REQUIRE_PANES(model && wait([&] { return model->index(path).isValid(); }));
        tree->activated(model->index(path));
        auto *file = ws.current();
        REQUIRE_PANES(wait([&] { return !file->isBusy(); }) && file->path() == path &&
                      w.editor()->document() == file);
        auto *outline = w.findChild<QDockWidget *>("documentOutline");
        auto *items = w.findChild<QListWidget *>("outlineEntries");
        REQUIRE_PANES(outline && items);
        outline->show();
        REQUIRE_PANES(wait([&] { return items->count() == 2; }));
        items->itemActivated(items->item(1));
        REQUIRE_PANES(w.editor()->caretLine() == 3);
        w.findChild<QAction *>("navigationBack")->trigger();
        REQUIRE_PANES(w.editor()->caretLine() == 1);
        w.findChild<QAction *>("navigationForward")->trigger();
        REQUIRE_PANES(w.editor()->caretLine() == 3);
        type(w.editor());
        REQUIRE_PANES(file->isDirty() && w.save(*file));
        REQUIRE_PANES(wait([&] { return !file->isBusy(); }) && !file->isDirty());
        REQUIRE_PANES(f.open(QIODevice::ReadOnly) && f.readAll() == file->text());
        f.close();
        p->join->trigger();
        ws.setCurrentIndex(0);
        auto *keep = ws.current();
        w.openBeside(path);
        REQUIRE_PANES(p->shown && p->sides[0].doc == keep && p->sides[1].doc == file && &w.current() == file);
        p->join->trigger();
        REQUIRE_PANES(finish(w));
    }
    return 0;
}
#undef REQUIRE_PANES
