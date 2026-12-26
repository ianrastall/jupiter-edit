#include "main_window.hpp"
#include "editor_session.hpp"
#include <jupiteredit/main_view_model.hpp>
#include <jupiter/document_tabs.hpp>
#include <jupiter/source_editor.hpp>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QShortcut>
#include <QPushButton>
#include <QTabBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace jupiteredit::ui
{
using Doc = jupiter::DocumentViewModel;
using Workspace = jupiter::WorkspaceViewModel;
namespace
{
QString menuLabel(QString text)
{
    return text.replace("&", "&&");
}
bool confirmSession(QWidget *parent, const QString &title, const QString &action, const QString &message)
{
    QMessageBox box(QMessageBox::Question, title, message, QMessageBox::Cancel, parent);
    box.setTextFormat(Qt::PlainText);
    auto *proceed = box.addButton(action, QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == proceed;
}
bool canCloseClean(Doc *doc)
{
    return doc && !doc->isDirty() && !doc->isBusy() && !doc->property("pinned").toBool() &&
           doc->diskState() == jupiter::core::DiskState::Unchanged;
}
} // namespace

void MainWindow::updateCaption()
{
    auto *doc = viewModel_.workspace().current();
    if (!doc)
        return;
    if (!session_)
        setWindowTitle(viewModel_.windowTitle());
    else
        setWindowTitle((doc->isDirty() ? "*" : "") + session_->name(doc) + " - Jupiter");
}

void MainWindow::renameTab()
{
    QPointer<Doc> doc = &current();
    if (!session_ || doc->isBusy() || !doc->path().isEmpty())
        return;
    bool ok = false;
    auto name = QInputDialog::getText(this, tr("Rename tab"), tr("Tab name (leave blank for the default)"),
                                      QLineEdit::Normal, session_->name(doc), &ok)
                    .trimmed();
    if (!ok || !doc || viewModel_.workspace().indexOf(doc) < 0 || !doc->path().isEmpty())
        return;
    doc->setProperty("tabTitle", name);
    session_->label(doc);
    session_->checkpoint();
}

void MainWindow::closeGroup(CloseGroup group)
{
    auto &ws = viewModel_.workspace();
    const int active = ws.currentIndex();
    QList<QPointer<Doc>> targets;
    for (int i = ws.count() - 1; i >= 0; --i)
    {
        auto *doc = ws.document(i);
        if (doc->isBusy() || doc->property("pinned").toBool())
            continue;
        if ((group == CloseGroup::Unchanged && !canCloseClean(doc)) || (group == CloseGroup::Left && i >= active) ||
            (group == CloseGroup::Right && i <= active) || (group == CloseGroup::Others && i == active))
            continue;
        targets.append(QPointer<Doc>(doc));
    }
    if (group == CloseGroup::Unchanged)
    {
        int count = 0;
        for (const auto &doc : targets)
        {
            const int index = ws.indexOf(doc);
            if (index < 0 || !canCloseClean(doc))
                continue;
            if (session_)
                session_->rememberClosed(index);
            ws.close(index);
            ++count;
        }
        viewModel_.setStatus(count == 0   ? tr("No unchanged tabs to close")
                             : count == 1 ? tr("Closed one unchanged tab")
                                          : tr("Closed %1 unchanged tabs").arg(count));
        return;
    }
    closeBatch(std::move(targets));
}

// Keep document identities stable through a Save As dialog or asynchronous save.
// Cancel leaves the remaining tabs alone.
void MainWindow::closeBatch(QList<QPointer<Doc>> targets)
{
    auto &ws = viewModel_.workspace();
    while (!targets.isEmpty())
    {
        auto doc = targets.takeFirst();
        if (!doc || ws.indexOf(doc) < 0 || doc->isBusy() || doc->property("pinned").toBool())
            continue;
        if (doc->isDirty())
        {
            whenDiscardable(doc, [this, doc, rest = std::move(targets)]() mutable {
                auto &ws = viewModel_.workspace();
                const int i = ws.indexOf(doc);
                if (i >= 0 && doc)
                {
                    if (session_)
                        session_->rememberClosed(i);
                    ws.close(i);
                }
                closeBatch(std::move(rest));
            });
            return;
        }
        closeDocument(ws.indexOf(doc));
    }
}

void MainWindow::refreshDocuments()
{
    if (!documentDock_ || !documentDock_->isVisible() || refreshPending_)
        return;
    refreshPending_ = true;
    QTimer::singleShot(0, this, [this] {
        refreshPending_ = false;
        if (!documentDock_->isVisible())
            return;
        const auto &ws = viewModel_.workspace();
        const auto filter = documentFilter_->text().trimmed();
        documents_->clear();
        for (int i = 0; i < ws.count(); ++i)
        {
            auto *doc = ws.document(i);
            auto title = session_ ? session_->name(doc) : doc->displayName();
            const auto path = QDir::toNativeSeparators(doc->path());
            if (!title.contains(filter, Qt::CaseInsensitive) && !path.contains(filter, Qt::CaseInsensitive))
                continue;
            auto *row = new QListWidgetItem(tabs_->tabIcon(i), (doc->isDirty() ? "*" : "") + title, documents_);
            row->setToolTip(path.isEmpty() ? tabs_->tabToolTip(i) : path);
            row->setData(Qt::UserRole, QVariant::fromValue(QPointer<Doc>(doc)));
            const auto color = tabs_->tabBar()->tabTextColor(i);
            if (color.isValid())
                row->setForeground(color);
            if (i == ws.currentIndex())
                documents_->setCurrentItem(row);
        }
        if (!documents_->currentItem() && documents_->count())
            documents_->setCurrentRow(0);
    });
}

void MainWindow::buildTabCommands(QMenu *file, QMenu *view)
{
    auto *menu = menuBar()->addMenu(tr("&Tabs"));
    menu->setObjectName("tabMenu");
    auto *bar = tabs_->tabBar();
    bar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(bar, &QTabBar::customContextMenuRequested, this, [this, menu, bar](QPoint point) {
        int i = bar->tabAt(point);
        if (i < 0)
            return;
        tabs_->setCurrentIndex(i);
        menu->popup(bar->mapToGlobal(point));
    });
    connect(bar, &QTabBar::tabBarDoubleClicked, this, [this](int i) {
        if (i < 0)
            return;
        tabs_->setCurrentIndex(i);
        renameTab();
    });
    auto *rename = menu->addAction(tr("Rename tab…"), QKeySequence("Alt+F2"), this, &MainWindow::renameTab);
    rename->setObjectName("renameTab");
    auto *pin = menu->addAction(tr("Pin tab"));
    pin->setCheckable(true);
    pin->setObjectName("pinTab");
    connect(pin, &QAction::triggered, this, [this] {
        auto &doc = current();
        doc.setProperty("pinned", !doc.property("pinned").toBool());
        if (session_)
        {
            session_->label(&doc);
            session_->checkpoint();
        }
    });
    auto *colors = menu->addMenu(tr("Tab color"));
    auto *group = new QActionGroup(colors);
    for (auto label : {tr("Default"), tr("Green"), tr("Yellow"), tr("Pink")})
    {
        auto *action = colors->addAction(label);
        const auto index = group->actions().size();
        group->addAction(action);
        action->setObjectName(QString("tabColor%1").arg(index));
        action->setCheckable(true);
        connect(action, &QAction::triggered, this, [this, index] {
            current().setProperty("tabColor", int(index));
            if (session_)
            {
                session_->label(&current());
                session_->checkpoint();
            }
        });
        connect(colors, &QMenu::aboutToShow, this,
                [this, action, index] { action->setChecked(current().property("tabColor").toInt() == index); });
    }
    auto *paths = menu->addMenu(tr("File location"));
    paths->addAction(tr("Open containing folder"), this, [this] {
        if (!current().path().isEmpty())
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(current().path()).absolutePath()));
    });
    auto copy = [this, paths](QString label, auto value) {
        paths->addAction(label, this, [this, value] {
            if (!current().path().isEmpty())
                QApplication::clipboard()->setText(QDir::toNativeSeparators(value(QFileInfo(current().path()))));
        });
    };
    copy(tr("Copy full path"), [](const QFileInfo &f) { return f.absoluteFilePath(); });
    copy(tr("Copy filename"), [](const QFileInfo &f) { return f.fileName(); });
    copy(tr("Copy directory path"), [](const QFileInfo &f) { return f.absolutePath(); });
    menu->addSeparator();
    menu->addAction(tr("Close tab"), this, [this] { closeDocument(tabs_->currentIndex()); });
    menu->addAction(tr("Close all unchanged"), this, [this] { closeGroup(CloseGroup::Unchanged); });
    menu->addAction(tr("Close other tabs"), this, [this] { closeGroup(CloseGroup::Others); });
    menu->addAction(tr("Close tabs to the left"), this, [this] { closeGroup(CloseGroup::Left); });
    menu->addAction(tr("Close tabs to the right"), this, [this] { closeGroup(CloseGroup::Right); });
    menu->addAction(tr("Close all except pinned"), this, [this] { closeGroup(CloseGroup::Unpinned); });
    menu->addSeparator();
    auto *reopen = menu->addAction(tr("Reopen closed tab"), QKeySequence("Ctrl+Alt+Shift+T"), this, [this] {
        if (session_)
            session_->reopen();
    });
    auto *recent = menu->addMenu(tr("Recently closed"));
    connect(menu, &QMenu::aboutToShow, this, [this, rename, pin, paths, recent, reopen] {
        auto &doc = current();
        rename->setEnabled(doc.path().isEmpty() && !doc.isBusy());
        pin->setChecked(doc.property("pinned").toBool());
        paths->setEnabled(!doc.path().isEmpty());
        const bool available = session_ && !session_->closedNames().isEmpty();
        recent->setEnabled(available);
        reopen->setEnabled(available);
    });
    connect(menu, &QMenu::aboutToHide, this, [rename, reopen] {
        rename->setEnabled(true);
        reopen->setEnabled(true);
    });
    connect(recent, &QMenu::aboutToShow, this, [this, recent] {
        recent->clear();
        if (!session_)
            return;
        int i = 0;
        for (const auto &name : session_->closedNames())
        {
            recent->addAction(menuLabel(name), this, [this, i] { session_->reopen(i); });
            ++i;
        }
    });

    auto *sessions = new QMenu(tr("Named sessions"), file);
    file->insertMenu(remember_, sessions);
    sessions->addAction(tr("Save session as…"), this, [this] {
        if (!session_ || session_->namedBusy())
            return;
        auto name =
            QInputDialog::getText(this, tr("Save session"), tr("Session name (includes unsaved drafts)")).trimmed();
        if (name.isEmpty())
            return;
        if (session_->names().contains(name) &&
            !confirmSession(this, tr("Replace session?"), tr("Replace"),
                            tr("Replace the saved tabs and drafts in “%1”?").arg(name)))
            return;
        session_->saveNamed(name);
    });
    auto *load = sessions->addMenu(tr("Open alongside current tabs"));
    auto *remove = sessions->addMenu(tr("Delete saved session"));
    connect(sessions, &QMenu::aboutToShow, this, [this, sessions, load, remove] {
        load->clear();
        remove->clear();
        if (!session_)
            return;
        const auto names = session_->names();
        sessions->actions().first()->setEnabled(!session_->namedBusy());
        load->setEnabled(!names.isEmpty() && !session_->namedBusy());
        remove->setEnabled(load->isEnabled());
        for (const auto &name : names)
        {
            load->addAction(menuLabel(name), this, [this, name] { session_->loadNamed(name); });
            remove->addAction(menuLabel(name), this, [this, name] {
                if (confirmSession(
                        this, tr("Delete session?"), tr("Delete"),
                        tr("Delete the saved tabs and drafts in “%1”? Open tabs will stay open.").arg(name)))
                    session_->deleteNamed(name);
            });
        }
    });

    documentDock_ = new QDockWidget(tr("Documents"), this);
    documentDock_->setObjectName("openDocuments");
    documentDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    auto *pane = new QWidget(documentDock_);
    auto *layout = new QVBoxLayout(pane);
    documentFilter_ = new QLineEdit(pane);
    documentFilter_->setPlaceholderText(tr("Filter tabs by name or path"));
    documentFilter_->setClearButtonEnabled(true);
    documents_ = new QListWidget(pane);
    layout->addWidget(documentFilter_);
    layout->addWidget(documents_);
    documentDock_->setWidget(pane);
    addDockWidget(Qt::LeftDockWidgetArea, documentDock_);
    documentDock_->hide();
    view->addAction(documentDock_->toggleViewAction());
    menu->addAction(tr("Find tab…"), QKeySequence("Ctrl+Shift+O"), this, [this] {
        documentDock_->show();
        documentDock_->raise();
        documentFilter_->setFocus();
        documentFilter_->selectAll();
        refreshDocuments();
    });
    auto choose = [this](QListWidgetItem *item) {
        if (!item)
            return;
        auto &ws = viewModel_.workspace();
        auto object = item->data(Qt::UserRole).value<QPointer<Doc>>();
        for (int i = 0; i < ws.count(); ++i)
            if (ws.document(i) == object)
            {
                ws.setCurrentIndex(i);
                if (editor())
                    editor()->setFocus();
                return;
            }
    };
    connect(documents_, &QListWidget::itemClicked, this, choose);
    connect(documents_, &QListWidget::itemActivated, this, choose);
    connect(documentFilter_, &QLineEdit::returnPressed, this,
            [this, choose] { choose(documents_->currentItem()); });
    connect(documentFilter_, &QLineEdit::textChanged, this, [this] { refreshDocuments(); });
    auto *down = new QShortcut(QKeySequence(Qt::Key_Down), documentFilter_);
    down->setContext(Qt::WidgetShortcut);
    connect(down, &QShortcut::activated, this, [this] { documents_->setFocus(); });
    connect(documentDock_, &QDockWidget::visibilityChanged, this, [this] { refreshDocuments(); });
    auto &ws = viewModel_.workspace();
    connect(&ws, &Workspace::documentMoved, this, [this] { refreshDocuments(); });
    connect(&ws, &Workspace::documentRemoved, this, [this] { refreshDocuments(); });
    connect(&ws, &Workspace::currentChanged, this, [this] { refreshDocuments(); });
}
} // namespace jupiteredit::ui
