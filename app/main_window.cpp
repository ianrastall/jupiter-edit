#include "main_window.hpp"
#include "utilities.hpp"
#include "editor_session.hpp"

#include <jupiteredit/main_view_model.hpp>

#include <jupiter/document_tabs.hpp>
#include <jupiter/document_view_model.hpp>
#include <jupiter/find_bar.hpp>
#include <jupiter/source_editor.hpp>
#include <jupiter/workspace_view_model.hpp>

#include <titania/application.hpp>
#include <titania/icons.hpp>
#include <titania/settings_window.hpp>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QDockWidget>
#include <QKeyEvent>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QRegularExpression>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QToolButton>
#include <QTimer>
#include <QVBoxLayout>

#include <array>
#include <utility>

using jupiter::DocumentViewModel;
using jupiter::SourceEditor;
namespace core = jupiter::core;

namespace {

constexpr std::array encodings{
    core::Encoding::Utf8,
    core::Encoding::Utf8Bom,
    core::Encoding::Utf16Le,
    core::Encoding::Utf16Be,
    core::Encoding::Windows1252,
};

QString label(core::Encoding encoding)
{
    const std::string_view text = core::encodingLabel(encoding);
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

// The local files a drag carries, or nothing when it carries anything else.
QStringList localFiles(const QMimeData* data)
{
    QStringList files;
    if (data == nullptr || !data->hasUrls()) {
        return files;
    }
    for (const QUrl& url : data->urls()) {
        if (!url.isLocalFile()) {
            return {};
        }
        files.append(url.toLocalFile());
    }
    return files;
}

QAction* separator(QObject* parent)
{
    auto* action = new QAction(parent);
    action->setSeparator(true);
    return action;
}

}

jupiteredit::ui::MainWindow::MainWindow(MainViewModel& viewModel, QWidget* parent)
    : QMainWindow(parent)
    , viewModel_(viewModel)
{
    setMinimumSize(800, 500);
    setAcceptDrops(true);
    setWindowTitle(viewModel_.windowTitle());
    connect(&viewModel_, &MainViewModel::windowTitleChanged, this,
        [this] { updateCaption(); });

    jupiter::WorkspaceViewModel& workspace = viewModel_.workspace();
    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    tabs_ = new jupiter::DocumentTabs(&workspace, central);
    findBar_ = new jupiter::FindBar(central);
    layout->addWidget(tabs_, 1);
    layout->addWidget(findBar_);
    setCentralWidget(central);

    const auto watchDocument = [this](DocumentViewModel* document) {
        connect(document, &DocumentViewModel::saved, this, [this, document] {
            if (auto then = afterSave_.take(document)) {
                // The document may have been edited while the disk write ran.
                whenDiscardable(document, std::move(then));
            }
        });
        connect(document, &DocumentViewModel::failed, this, [this, document](const QString& title, const QString& message) {
            afterSave_.remove(document);
            if (!document->property("sessionOpening").toBool()) showFailure(title, message);
        });
    };
    for (int i = 0; i < workspace.count(); ++i) {
        watchDocument(workspace.document(i));
    }
    connect(&workspace, &jupiter::WorkspaceViewModel::documentAdded, this,
        [this, watchDocument](int index) { watchDocument(viewModel_.workspace().document(index)); });
    connect(&workspace, &jupiter::WorkspaceViewModel::documentRemoved, this, [this] {
        // A removed document is deleted later; forget what was waiting on it.
        for (auto it = afterSave_.begin(); it != afterSave_.end();) {
            it = viewModel_.workspace().indexOf(it.key()) < 0 ? afterSave_.erase(it) : std::next(it);
        }
    });
    connect(tabs_, &jupiter::DocumentTabs::closeRequested, this, &MainWindow::closeDocument);
    connect(tabs_, &jupiter::DocumentTabs::filesDropped, this, [this](const QStringList& files) {
        for (const QString& file : files) {
            openFile(file);
        }
    });
    connect(findBar_, &jupiter::FindBar::message, &viewModel_, &MainViewModel::setStatus);

    buildMenus();
    buildStatusBar();
    restoreLayout();
    connect(tabs_, &jupiter::DocumentTabs::currentEditorChanged, this, &MainWindow::bindCurrent);
    connect(tabs_, &jupiter::DocumentTabs::zoomChanged, this,
        [](int level) { QSettings().setValue(QStringLiteral("view/zoom"), level); });
    bindCurrent(tabs_->currentEditor());

    // Escape closes the find bar from the editor too; otherwise the editor gets it.
    auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escape, &QShortcut::activated, this, [this] {
        if (auto* dock=findChild<QDockWidget*>("workspaceSearch"); dock && dock->isAncestorOf(QApplication::focusWidget())) {
            dock->hide();
            if(editor())editor()->setFocus();
        } else if (documentDock_ && documentDock_->isAncestorOf(QApplication::focusWidget())) {
            if(editor())editor()->setFocus();
        } else if (findBar_->isVisible()) {
            findBar_->close();
        } else if (SourceEditor* target = editor()) {
            QKeyEvent press(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(target, &press);
        }
    });
}

DocumentViewModel& jupiteredit::ui::MainWindow::current()
{
    return viewModel_.document();
}

SourceEditor* jupiteredit::ui::MainWindow::editor() const
{
    return tabs_->currentEditor();
}

void jupiteredit::ui::MainWindow::buildMenus()
{
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New"), QKeySequence::New, this, [this] { viewModel_.workspace().newDocument(); });
    QAction* open = file->addAction(titania::fluentIcon(titania::glyph::open), tr("&Open…"));
    open->setShortcut(QKeySequence::Open);
    connect(open, &QAction::triggered, this, &MainWindow::open);
    recentMenu_ = file->addMenu(tr("Open &recent"));
    connect(recentMenu_, &QMenu::aboutToShow, this, &MainWindow::updateRecentMenu);
    remember_ = file->addAction(tr("Remember tabs and unsaved changes"));
    remember_->setCheckable(true);
    remember_->setChecked(QSettings().value("session/remember",true).toBool());
    connect(remember_,&QAction::triggered,this,[this](bool enabled){
        if (!session_)return;
        if(!enabled){
            QMessageBox prompt(QMessageBox::Question,tr("Stop remembering tabs?"),
                tr("Remove Jupiter’s session backup? Open documents will stay in this window. Jupiter will ask about unsaved changes when you exit."),
                QMessageBox::Cancel,this);
            auto* turnOff=prompt.addButton(tr("Stop remembering"),QMessageBox::DestructiveRole);
            prompt.setDefaultButton(QMessageBox::Cancel);
            prompt.exec();
            if(prompt.clickedButton()!=turnOff){remember_->setChecked(true);return;}
        }
        session_->toggle(enabled);
    });
    auto* previous=file->addAction(tr("Open last saved file list"),this,[this]{
        const auto paths=QSettings().value("session/files").toStringList();
        for(const auto& path:paths)if(QFileInfo::exists(path))openFile(path);
    });
    previous->setEnabled(!QSettings().value("session/files").toStringList().isEmpty());
    QMenu* reopen = file->addMenu(tr("Reopen &with encoding"));
    fillEncodingMenu(reopen, true);
    QAction* reload = file->addAction(titania::fluentIcon(titania::glyph::refresh), tr("Re&load"));
    reload->setShortcut(QKeySequence::Refresh);
    connect(reload, &QAction::triggered, this, [this] { current().reload(); });
    file->addSeparator();
    QAction* save = file->addAction(titania::fluentIcon(titania::glyph::save), tr("&Save"));
    save->setShortcut(QKeySequence::Save);
    connect(save, &QAction::triggered, this, [this] { this->save(current()); });
    file->addAction(tr("Save &as…"), QKeySequence::SaveAs, this, [this] { saveAs(current()); });
    file->addAction(tr("Save a copy…"),this,[this]{
        if(copying_ || current().isBusy())return;
        const auto path=QFileDialog::getSaveFileName(this,tr("Save a copy"),QFileInfo(current().path()).absolutePath());
        if(!path.isEmpty())saveCopy(path);
    });
    QMenu* saveWith = file->addMenu(tr("Save with &encoding"));
    fillEncodingMenu(saveWith, false);
    file->addAction(tr("Save a&ll"), QKeySequence("Ctrl+Alt+S"), this, &MainWindow::saveAll);
    file->addSeparator();
    file->addAction(tr("&Close"), QKeySequence::Close, this,
        [this] { closeDocument(viewModel_.workspace().currentIndex()); });
    file->addAction(tr("Close all unchanged"), this, [this]{ closeGroup(CloseGroup::Unchanged); });
    file->addAction(tr("Close all"), this, &MainWindow::closeAll);
    file->addSeparator();
    QAction* settings = file->addAction(titania::fluentIcon(titania::glyph::settings), tr("Settings"));
    settings->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    connect(settings, &QAction::triggered, this, &MainWindow::showSettings);
    file->addSeparator();
    QAction* exit = file->addAction(tr("E&xit"));
    connect(exit, &QAction::triggered, this, &QWidget::close);

    QMenu* edit = menuBar()->addMenu(tr("&Edit"));
    undo_ = edit->addAction(titania::fluentIcon(titania::glyph::undo), tr("&Undo"));
    undo_->setShortcut(QKeySequence::Undo);
    connect(undo_, &QAction::triggered, this, [this] { if (SourceEditor* e = editor()) e->undo(); });
    redo_ = edit->addAction(titania::fluentIcon(titania::glyph::redo), tr("&Redo"));
    redo_->setShortcut(QKeySequence::Redo);
    connect(redo_, &QAction::triggered, this, [this] { if (SourceEditor* e = editor()) e->redo(); });
    edit->addSeparator();
    QAction* cut = edit->addAction(tr("Cu&t"), QKeySequence::Cut, this, [this] { if (SourceEditor* e = editor()) e->cut(); });
    QAction* copy = edit->addAction(tr("&Copy"), QKeySequence::Copy, this, [this] { if (SourceEditor* e = editor()) e->copy(); });
    QAction* paste = edit->addAction(tr("&Paste"), QKeySequence::Paste, this, [this] { if (SourceEditor* e = editor()) e->paste(); });
    QAction* remove = edit->addAction(tr("&Delete"), this, [this] { if (SourceEditor* e = editor()) e->deleteSelection(); });
    selectionActions_ = {cut, copy, remove};
    edit->addSeparator();
    QAction* selectAll = edit->addAction(tr("Select &all"), QKeySequence::SelectAll, this,
        [this] { if (SourceEditor* e = editor()) e->selectAll(); });
    edit->addSeparator();
    QAction* find = edit->addAction(titania::fluentIcon(titania::glyph::search), tr("&Find…"));
    find->setShortcut(QKeySequence::Find);
    connect(find, &QAction::triggered, findBar_, &jupiter::FindBar::showFind);
    edit->addAction(tr("R&eplace…"), QKeySequence::Replace, findBar_, &jupiter::FindBar::showReplace);
    buildSearch(edit);
    edit->addAction(tr("Find in files…"),QKeySequence("Ctrl+Shift+F"),this,&MainWindow::findFiles);
    edit->addAction(tr("Find &next"), QKeySequence::FindNext, findBar_, &jupiter::FindBar::findNext);
    edit->addAction(tr("Find pre&vious"), QKeySequence::FindPrevious, findBar_, &jupiter::FindBar::findPrevious);
    edit->addSeparator();
    edit->addAction(tr("&Go to line…"), QKeySequence(Qt::CTRL | Qt::Key_G), this, &MainWindow::goToLine);
    QMenu* endings = edit->addMenu(tr("Convert line &endings"));
    fillLineEndingsMenu(endings);
    tabs_->setContextActions({undo_, redo_, separator(this), cut, copy, paste, remove, separator(this), selectAll});

    QMenu* view = menuBar()->addMenu(tr("&View"));
    wordWrap_ = view->addAction(tr("&Word wrap"));
    wordWrap_->setCheckable(true);
    wordWrap_->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Z));
    connect(wordWrap_, &QAction::toggled, this, [this](bool wrap) {
        tabs_->setWordWrap(wrap);
        QSettings().setValue(QStringLiteral("view/wordWrap"), wrap);
    });
    view->addSeparator();
    view->addAction(tr("Zoom &in"), QKeySequence::ZoomIn, this, [this] { tabs_->setZoomLevel(tabs_->zoomLevel() + 1); });
    view->addAction(tr("Zoom &out"), QKeySequence::ZoomOut, this, [this] { tabs_->setZoomLevel(tabs_->zoomLevel() - 1); });
    view->addAction(tr("&Reset zoom"), QKeySequence(Qt::CTRL | Qt::Key_0), this, [this] { tabs_->setZoomLevel(0); });
    view->addSeparator();
    view->addAction(tr("&Next tab"), QKeySequence(Qt::CTRL | Qt::Key_Tab), this, [this] {
        tabs_->setCurrentIndex((tabs_->currentIndex() + 1) % tabs_->count());
    });
    view->addAction(tr("&Previous tab"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab), this, [this] {
        tabs_->setCurrentIndex((tabs_->currentIndex() + tabs_->count() - 1) % tabs_->count());
    });
    view->addSeparator();
    QAction* fullScreen = view->addAction(tr("&Full screen"));
    fullScreen->setCheckable(true);
    fullScreen->setShortcut(QKeySequence::FullScreen);
    connect(fullScreen, &QAction::toggled, this, [this](bool full) { full ? showFullScreen() : showNormal(); });

    buildTabCommands(file,view);
    buildPanes(view);
    buildNavigation(file,view);
    editorMenus(edit,view);
    utilities_ = new Utilities(this, viewModel_.workspace(), [this]{ return editor(); });
    utilities_->menus(menuBar());
    buildMacros(edit);
    QMenu* help = menuBar()->addMenu(tr("&Help"));
    QAction* about = help->addAction(tr("&About %1").arg(titania::identity().name));
    connect(about, &QAction::triggered, this, [this] { titania::showAbout(this); });
}

void jupiteredit::ui::MainWindow::fillEncodingMenu(QMenu* menu, bool reopen)
{
    auto* group = new QActionGroup(menu);
    for (const core::Encoding encoding : encodings) {
        QAction* action = menu->addAction(label(encoding));
        action->setCheckable(true);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, encoding, reopen] {
            if (reopen) {
                current().reload(encoding);
            } else {
                saveWithEncoding(encoding);
            }
        });
        connect(menu, &QMenu::aboutToShow, action, [this, action, encoding] {
            action->setChecked(current().encoding() == encoding);
        });
    }
    if (reopen) {
        connect(menu, &QMenu::aboutToShow, menu, [this, menu] {
            menu->setEnabled(!current().path().isEmpty());
        });
    }
}

void jupiteredit::ui::MainWindow::fillLineEndingsMenu(QMenu* menu)
{
    const std::array kinds{
        std::pair{core::LineEnding::CrLf, tr("Windows (CRLF)")},
        std::pair{core::LineEnding::Lf, tr("Unix (LF)")},
        std::pair{core::LineEnding::Cr, tr("Classic Mac (CR)")},
    };
    for (const auto& [kind, text] : kinds) {
        menu->addAction(text, this, [this, kind] {
            if (current().convertLineEndings(kind)) {
                viewModel_.setStatus(tr("Converted line endings to %1").arg(current().lineEndingsLabel()));
            }
        });
    }
}

void jupiteredit::ui::MainWindow::updateRecentMenu()
{
    recentMenu_->clear();
    const QStringList files = viewModel_.recentFiles().files();
    for (int i = 0; i < files.size(); ++i) {
        QString text = QDir::toNativeSeparators(files.at(i));
        text.replace(QLatin1Char('&'), QStringLiteral("&&"));
        const QString path = files.at(i);
        recentMenu_->addAction(i < 9 ? QStringLiteral("&%1 %2").arg(i + 1).arg(text) : text, this,
            [this, path] { openFile(path); });
    }
    if (files.isEmpty()) {
        recentMenu_->addAction(tr("No recent files"))->setEnabled(false);
        return;
    }
    recentMenu_->addSeparator();
    recentMenu_->addAction(tr("&Clear recent files"), this, [this] { viewModel_.recentFiles().clear(); });
}

void jupiteredit::ui::MainWindow::buildStatusBar()
{
    status_ = new QLabel(viewModel_.status(), this);
    caret_ = new QLabel(MainViewModel::caretText(1, 1), this);
    encoding_ = new QToolButton(this);
    lineEndings_ = new QToolButton(this);
    for (QToolButton* button : {encoding_, lineEndings_}) {
        button->setAutoRaise(true);
        button->setPopupMode(QToolButton::InstantPopup);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }
    encoding_->setToolTip(tr("Encoding"));
    lineEndings_->setToolTip(tr("Line endings"));

    auto* encodingMenu = new QMenu(encoding_);
    QMenu* reopen = encodingMenu->addMenu(tr("Reopen with encoding"));
    fillEncodingMenu(reopen, true);
    QMenu* saveWith = encodingMenu->addMenu(tr("Save with encoding"));
    fillEncodingMenu(saveWith, false);
    encoding_->setMenu(encodingMenu);
    auto* endingsMenu = new QMenu(lineEndings_);
    fillLineEndingsMenu(endingsMenu);
    lineEndings_->setMenu(endingsMenu);

    statusBar()->addWidget(status_, 1);
    statusBar()->addPermanentWidget(caret_);
    statusBar()->addPermanentWidget(encoding_);
    statusBar()->addPermanentWidget(lineEndings_);
    connect(&viewModel_, &MainViewModel::statusChanged, this, [this] { status_->setText(viewModel_.status()); });
}

void jupiteredit::ui::MainWindow::bindCurrent(SourceEditor* editor)
{
    for (const auto& c : std::as_const(currentConnections_)) {
        disconnect(c);
    }
    currentConnections_.clear();
    findBar_->setEditor(editor);
    if (editor == nullptr || editor->document() == nullptr) {
        return;
    }
    configureEditor(editor);
    DocumentViewModel* document = editor->document();
    undo_->setEnabled(document->canUndo());
    redo_->setEnabled(document->canRedo());
    for (QAction* action : std::as_const(selectionActions_)) {
        action->setEnabled(editor->hasSelection());
    }
    caret_->setText(MainViewModel::caretText(editor->caretLine(), editor->caretColumn()));
    encoding_->setText(document->encodingLabel());
    lineEndings_->setText(document->lineEndingsLabel());

    currentConnections_ << connect(document, &DocumentViewModel::canUndoChanged, undo_, &QAction::setEnabled)
                        << connect(document, &DocumentViewModel::canRedoChanged, redo_, &QAction::setEnabled)
                        << connect(editor, &SourceEditor::caretMoved, this,
                               [this](int line, int column) { caret_->setText(MainViewModel::caretText(line, column)); })
                        << connect(document, &DocumentViewModel::encodingChanged, this,
                               [this, document] { encoding_->setText(document->encodingLabel()); })
                        << connect(document, &DocumentViewModel::lineEndingsChanged, this,
                               [this, document] { lineEndings_->setText(document->lineEndingsLabel()); });
    for (QAction* action : std::as_const(selectionActions_)) {
        currentConnections_ << connect(editor, &SourceEditor::selectionChanged, action, &QAction::setEnabled);
    }
}

DocumentViewModel* jupiteredit::ui::MainWindow::openFile(const QString& path)
{
    auto& ws = viewModel_.workspace();
    if (ws.indexOfPath(path) < 0 && current().isUntouched() && EditorSession::customized(&current()))
        ws.newDocument();
    return ws.open(path);
}

void jupiteredit::ui::MainWindow::open()
{
    const QString path = current().path();
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Open"),
        path.isEmpty() ? QString() : QFileInfo(path).absolutePath());
    for (const QString& file : files) {
        openFile(file);
    }
}

bool jupiteredit::ui::MainWindow::save(DocumentViewModel& document)
{
    if (document.path().isEmpty()) {
        return saveAs(document);
    }
    document.save();
    return true;
}

bool jupiteredit::ui::MainWindow::saveAs(DocumentViewModel& document, std::optional<core::Encoding> encoding)
{
    QString suggested = document.path();
    if (suggested.isEmpty()) {
        suggested = document.property("tabTitle").toString();
        if (suggested.isEmpty()) suggested = document.displayName();
        suggested.replace(QRegularExpression(R"([<>:"/\\|?*\x00-\x1f])"), "_");
        if (QFileInfo(suggested).suffix().isEmpty()) suggested += ".txt";
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Save as"), suggested);
    if (path.isEmpty()) {
        return false;
    }
    document.saveAs(path, encoding);
    return true;
}

void jupiteredit::ui::MainWindow::saveCopy(const QString& path)
{
    if(viewModel_.workspace().indexOfPath(path)>=0){
        showFailure(tr("Save a copy"),tr("Choose a file that isn’t open in Jupiter."));
        return;
    }
    copying_=true;
    auto* watcher=new QFutureWatcher<QString>(this);
    connect(watcher,&QFutureWatcher<QString>::finished,this,[this,watcher,path]{
        copying_=false;
        watcher->deleteLater();
        const auto error=watcher->result();
        if(!error.isEmpty())showFailure(tr("Could not save a copy"),error);
        else viewModel_.setStatus(tr("Saved a copy of the text to %1").arg(QDir::toNativeSeparators(path)));
    });
    watcher->setFuture(QtConcurrent::run([text=current().text(),encoding=current().encoding(),path]{
        auto copy=core::Document::create(text.toStdString());
        if(!copy)return QString::fromStdString(copy.error().message);
        auto result=copy->save(path.toUtf8().toStdString(),encoding);
        return result ? QString() : QString::fromStdString(result.error().message);
    }));
}

void jupiteredit::ui::MainWindow::saveWithEncoding(core::Encoding encoding)
{
    DocumentViewModel& document = current();
    if (document.path().isEmpty()) {
        saveAs(document, encoding);
    } else {
        document.saveAs(document.path(), encoding);
    }
}

void jupiteredit::ui::MainWindow::saveAll()
{
    const QList<DocumentViewModel*> dirty = viewModel_.workspace().dirtyDocuments();
    for (DocumentViewModel* document : dirty) {
        if (!save(*document)) {
            return;
        }
    }
}

void jupiteredit::ui::MainWindow::closeDocument(int index)
{
    DocumentViewModel* document = viewModel_.workspace().document(index);
    if (document == nullptr) {
        return;
    }
    whenDiscardable(document, [this, document] {
        const int index = viewModel_.workspace().indexOf(document);
        if (index < 0) return;
        if (session_) session_->rememberClosed(index);
        viewModel_.workspace().close(index);
    });
}

void jupiteredit::ui::MainWindow::closeAll()
{
    whenAllDiscardable([this] {
        jupiter::WorkspaceViewModel& workspace = viewModel_.workspace();
        for (int i = workspace.count() - 1; i >= 0; --i) {
            if (session_) session_->rememberClosed(i);
            workspace.close(i);
        }
    });
}

void jupiteredit::ui::MainWindow::goToLine()
{
    SourceEditor* target = editor();
    if (target == nullptr) {
        return;
    }
    bool ok = false;
    const int line = QInputDialog::getInt(this, tr("Go to line"), tr("Line (1 to %1):").arg(target->lineCount()),
        target->caretLine(), 1, target->lineCount(), 1, &ok);
    if (ok) {
        target->goToLine(line);
    }
}

void jupiteredit::ui::MainWindow::whenDiscardable(DocumentViewModel* document, std::function<void()> then)
{
    if (document->isSaving()) {
        afterSave_.insert(document, std::move(then));
        return;
    }
    if (!document->isDirty()) {
        then();
        return;
    }
    viewModel_.workspace().setCurrentIndex(viewModel_.workspace().indexOf(document));

    QString name = document->displayName();
    if (session_ && document->path().isEmpty()) {
        name = session_->name(document);
    }
    const auto question = tr("Save changes to %1?").arg(name);
    QMessageBox box(QMessageBox::Warning, question, question, QMessageBox::NoButton, this);
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(tr("Changes you don't save are lost."));
    QPushButton* saveButton = box.addButton(tr("Save"), QMessageBox::AcceptRole);
    QPushButton* discardButton = box.addButton(tr("Don't save"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(saveButton);
    box.exec();

    if (box.clickedButton() == discardButton) {
        then();
    } else if (box.clickedButton() == saveButton && save(*document)) {
        afterSave_.insert(document, std::move(then));
    }
}

void jupiteredit::ui::MainWindow::whenAllDiscardable(std::function<void()> then, bool first)
{
    if (first) {
        discarded_.clear();
    }
    jupiter::WorkspaceViewModel& workspace = viewModel_.workspace();
    for (int i = 0; i < workspace.count(); ++i) {
        DocumentViewModel* document = workspace.document(i);
        if (!discarded_.contains(document) && (document->isSaving() || document->isDirty())) {
            whenDiscardable(document, [this, document, then] {
                discarded_.insert(document);
                whenAllDiscardable(then, false);
            });
            return;
        }
    }
    discarded_.clear();
    then();
}

void jupiteredit::ui::MainWindow::showFailure(const QString& title, const QString& message)
{
    QMessageBox box(QMessageBox::Warning, title, title, QMessageBox::Ok, this);
    box.setInformativeText(message);
    box.exec();
}

void jupiteredit::ui::MainWindow::showSettings()
{
    if (!settings_) {
        settings_ = new titania::SettingsWindow(this);
    }
    settings_->present();
}

void jupiteredit::ui::MainWindow::restoreLayout()
{
    const QSettings settings;
    wordWrap_->setChecked(settings.value(QStringLiteral("view/wordWrap"), false).toBool());
    tabs_->setZoomLevel(settings.value(QStringLiteral("view/zoom"), 0).toInt());
    if (restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray())) {
        restoreState(settings.value(QStringLiteral("window/state")).toByteArray());
        return;
    }
    resize(1280, 800);
    if (const QScreen* screen = QApplication::primaryScreen()) {
        move(screen->availableGeometry().center() - rect().center());
    }
}

void jupiteredit::ui::MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    // Coming back to the window is when another program's changes to an open file show up.
    if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        const jupiter::WorkspaceViewModel& workspace = viewModel_.workspace();
        for (int i = 0; i < workspace.count(); ++i) {
            workspace.document(i)->checkDisk();
        }
    }
}

void jupiteredit::ui::MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (!localFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void jupiteredit::ui::MainWindow::dropEvent(QDropEvent* event)
{
    const QStringList files = localFiles(event->mimeData());
    for (const QString& file : files) {
        openFile(file);
    }
    if (!files.isEmpty()) {
        event->acceptProposedAction();
    }
}

void jupiteredit::ui::MainWindow::startSession(const QString& folder,const QStringList& paths)
{
    loadMacros(folder);
    session_=new EditorSession(this,viewModel_.workspace(),tabs_,folder,remember_->isChecked());
    session_->status=[this](const QString& message){viewModel_.setStatus(message);};
    session_->onError=[this](const QString& message){showFailure(tr("Session recovery"),message);};
    session_->onClose=[this]{
        closing_=true;
        QMetaObject::invokeMethod(this,&QWidget::close,Qt::QueuedConnection);
    };
    session_->begin(paths);
    updateCaption();
    refreshDocuments();
}

bool jupiteredit::ui::MainWindow::activateSession(const QStringList& paths)
{
    if(!session_ || session_->closing() || closing_) return false;
    session_->activate(paths);
    return true;
}

void jupiteredit::ui::MainWindow::closeEvent(QCloseEvent* event)
{
    if (!closing_) {
        if (copying_ || macrosBusy() || (session_ && (session_->namedBusy() || session_->restoring()))) {
            event->ignore();
            viewModel_.setStatus(tr("Wait for the current operation to finish before closing."));
            return;
        }
        if (session_ && session_->enabled()) {
            event->ignore();
            session_->finish();
            return;
        }
        // Explicitly disabling session restore retains the traditional save prompts.
        event->ignore();
        whenAllDiscardable([this] {
            if (session_ && session_->writing()) {session_->finish();return;}
            closing_ = true;
            // Queued: a close requested from inside closeEvent would be ignored.
            QMetaObject::invokeMethod(this, &QWidget::close, Qt::QueuedConnection);
        });
        return;
    }
    savePaneLayout();
    QSettings settings;
    QStringList paths;
    const auto& workspace=viewModel_.workspace();
    for(int i=0;i<workspace.count();++i) {
        const auto path=workspace.document(i)->path();
        if(!path.isEmpty())paths<<path;
    }
    if(remember_->isChecked())settings.setValue("session/files",paths);
    else settings.remove("session/files");
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/state"), saveState());
    if (settings_) {
        settings_->close();
    }
    event->accept();
}

void jupiteredit::ui::MainWindow::checkTools()
{
    QTimer::singleShot(45000,this,[]{QApplication::exit(3);});
    utilities_->checkHost([](bool ok){QApplication::exit(ok?0:2);});
}

bool jupiteredit::ui::MainWindow::smokeTest()
{
    const auto menus = menuBar()->actions();
    if (menus.size() != 9 || status_->text() != QStringLiteral("Ready") || tabs_->count() != 1
        || editor() == nullptr || editor()->document() != &current()) {
        return false;
    }
    const core::Edit seed{0,0,"One\r\nTwo"};
    if(!current().applyExternalEdits({&seed,1}))return false;
    editor()->send(SCI_SETSEL,0,3);
    const auto capture=jupiteredit::TextTarget::capture(&current(),editor()->selection(),3);
    if(!capture.commit(viewModel_.workspace(),"ONE",jupiteredit::Destination::Replace).isEmpty()
        || editor()->editorText()!="ONE\r\nTwo")return false;
    current().undo();
    if(editor()->editorText()!="One\r\nTwo")return false;
    current().undo();
    if(!editor()->editorText().isEmpty())return false;
    findBar_->showFind();
    const bool findShown = findBar_->isVisible();
    findBar_->close();
    showSettings();
    const bool settingsShown = settings_ && settings_->isVisible()
        && settings_->windowTitle() == QStringLiteral("Settings - %1").arg(titania::identity().name);
    settings_->close();
    return findShown && !findBar_->isVisible() && settingsShown
        && windowTitle() == QStringLiteral("Untitled - Jupiter");
}
