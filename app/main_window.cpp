#include "main_window.hpp"

#include <jupiteredit/main_view_model.hpp>

#include <jupiter/document_view_model.hpp>
#include <jupiter/source_editor.hpp>

#include <titania/application.hpp>
#include <titania/icons.hpp>
#include <titania/settings_window.hpp>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStatusBar>

#include <utility>

using jupiter::DocumentViewModel;

jupiteredit::ui::MainWindow::MainWindow(MainViewModel& viewModel, QWidget* parent)
    : QMainWindow(parent)
    , viewModel_(viewModel)
{
    setMinimumSize(800, 500);
    setWindowTitle(viewModel_.windowTitle());
    connect(&viewModel_, &MainViewModel::windowTitleChanged, this,
        [this] { setWindowTitle(viewModel_.windowTitle()); });

    editor_ = new jupiter::SourceEditor(this);
    editor_->setDocument(&viewModel_.document());
    setCentralWidget(editor_);

    DocumentViewModel& document = viewModel_.document();
    connect(&document, &DocumentViewModel::failed, this, &MainWindow::showFailure);
    connect(&document, &DocumentViewModel::saved, this, [this] {
        if (auto then = std::exchange(afterSave_, {})) {
            whenDiscardable(std::move(then));
        }
    });
    connect(&document, &DocumentViewModel::failed, this, [this] { afterSave_ = {}; });

    buildMenus();
    buildStatusBar();
    restoreLayout();
    editor_->setFocus();
}

void jupiteredit::ui::MainWindow::buildMenus()
{
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New"), QKeySequence::New, this, &MainWindow::newDocument);
    file->addAction(tr("&Open…"), QKeySequence::Open, this, &MainWindow::open);
    file->addSeparator();
    QAction* save = file->addAction(titania::fluentIcon(titania::glyph::save), tr("&Save"));
    save->setShortcut(QKeySequence::Save);
    connect(save, &QAction::triggered, this, [this] { this->save(); });
    file->addAction(tr("Save &as…"), QKeySequence::SaveAs, this, [this] { saveAs(); });
    file->addSeparator();
    QAction* settings = file->addAction(titania::fluentIcon(titania::glyph::settings), tr("Settings"));
    settings->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    connect(settings, &QAction::triggered, this, &MainWindow::showSettings);
    file->addSeparator();
    QAction* exit = file->addAction(tr("E&xit"));
    connect(exit, &QAction::triggered, this, &QWidget::close);

    const DocumentViewModel& document = viewModel_.document();
    QMenu* edit = menuBar()->addMenu(tr("&Edit"));
    QAction* undo = edit->addAction(tr("&Undo"), QKeySequence::Undo, editor_, &jupiter::SourceEditor::undo);
    QAction* redo = edit->addAction(tr("&Redo"), QKeySequence::Redo, editor_, &jupiter::SourceEditor::redo);
    undo->setEnabled(document.canUndo());
    redo->setEnabled(document.canRedo());
    connect(&document, &DocumentViewModel::canUndoChanged, undo, &QAction::setEnabled);
    connect(&document, &DocumentViewModel::canRedoChanged, redo, &QAction::setEnabled);
    edit->addSeparator();
    QAction* cut = edit->addAction(tr("Cu&t"), QKeySequence::Cut, editor_, &jupiter::SourceEditor::cut);
    QAction* copy = edit->addAction(tr("&Copy"), QKeySequence::Copy, editor_, &jupiter::SourceEditor::copy);
    edit->addAction(tr("&Paste"), QKeySequence::Paste, editor_, &jupiter::SourceEditor::paste);
    QAction* remove = edit->addAction(tr("&Delete"), editor_, &jupiter::SourceEditor::deleteSelection);
    for (QAction* action : {cut, copy, remove}) {
        action->setEnabled(false);
        connect(editor_, &jupiter::SourceEditor::selectionChanged, action, &QAction::setEnabled);
    }
    edit->addSeparator();
    edit->addAction(tr("Select &all"), QKeySequence::SelectAll, editor_, &jupiter::SourceEditor::selectAll);
    editor_->setContextActions(edit->actions());

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    QAction* about = help->addAction(tr("&About %1").arg(titania::identity().name));
    connect(about, &QAction::triggered, this, [this] { titania::showAbout(this); });
}

void jupiteredit::ui::MainWindow::buildStatusBar()
{
    const DocumentViewModel& document = viewModel_.document();
    status_ = new QLabel(viewModel_.status(), this);
    caret_ = new QLabel(MainViewModel::caretText(1, 1), this);
    encoding_ = new QLabel(document.encodingLabel(), this);
    lineEndings_ = new QLabel(document.lineEndingsLabel(), this);
    statusBar()->addWidget(status_, 1);
    for (QLabel* field : {caret_, encoding_, lineEndings_}) {
        statusBar()->addPermanentWidget(field);
    }
    connect(&viewModel_, &MainViewModel::statusChanged, this, [this] { status_->setText(viewModel_.status()); });
    connect(editor_, &jupiter::SourceEditor::caretMoved, this,
        [this](int line, int column) { caret_->setText(MainViewModel::caretText(line, column)); });
    connect(&document, &DocumentViewModel::encodingChanged, this,
        [this] { encoding_->setText(viewModel_.document().encodingLabel()); });
    connect(&document, &DocumentViewModel::lineEndingsChanged, this,
        [this] { lineEndings_->setText(viewModel_.document().lineEndingsLabel()); });
}

void jupiteredit::ui::MainWindow::openFile(const QString& path)
{
    viewModel_.document().open(path);
}

void jupiteredit::ui::MainWindow::newDocument()
{
    whenDiscardable([this] { viewModel_.document().clear(); });
}

void jupiteredit::ui::MainWindow::open()
{
    const QString start = QFileInfo(viewModel_.document().path()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(this, tr("Open"), viewModel_.document().path().isEmpty() ? QString() : start);
    if (!path.isEmpty()) {
        whenDiscardable([this, path] { viewModel_.document().open(path); });
    }
}

bool jupiteredit::ui::MainWindow::save()
{
    DocumentViewModel& document = viewModel_.document();
    if (document.path().isEmpty()) {
        return saveAs();
    }
    document.save();
    return true;
}

bool jupiteredit::ui::MainWindow::saveAs()
{
    DocumentViewModel& document = viewModel_.document();
    const QString path = QFileDialog::getSaveFileName(this, tr("Save as"),
        document.path().isEmpty() ? document.displayName() + QStringLiteral(".txt") : document.path());
    if (path.isEmpty()) {
        return false;
    }
    document.saveAs(path);
    return true;
}

void jupiteredit::ui::MainWindow::whenDiscardable(std::function<void()> then)
{
    DocumentViewModel& document = viewModel_.document();
    if (document.isSaving()) {
        afterSave_ = std::move(then);
        return;
    }
    if (!document.isDirty()) {
        then();
        return;
    }

    QMessageBox box(QMessageBox::Warning, tr("Save changes to %1?").arg(document.displayName()),
        tr("Save changes to %1?").arg(document.displayName()), QMessageBox::NoButton, this);
    box.setInformativeText(tr("Changes you don't save are lost."));
    QPushButton* saveButton = box.addButton(tr("Save"), QMessageBox::AcceptRole);
    QPushButton* discardButton = box.addButton(tr("Don't save"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(saveButton);
    box.exec();

    if (box.clickedButton() == discardButton) {
        then();
    } else if (box.clickedButton() == saveButton && save()) {
        afterSave_ = std::move(then);
    }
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
    if (restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray())) {
        restoreState(settings.value(QStringLiteral("window/state")).toByteArray());
        return;
    }
    resize(1280, 800);
    if (const QScreen* screen = QApplication::primaryScreen()) {
        move(screen->availableGeometry().center() - rect().center());
    }
}

void jupiteredit::ui::MainWindow::closeEvent(QCloseEvent* event)
{
    if (!closing_) {
        // Unsaved changes are asked about first; a save in progress finishes before the window closes.
        event->ignore();
        whenDiscardable([this] {
            closing_ = true;
            // Queued: a close requested from inside closeEvent would be ignored.
            QMetaObject::invokeMethod(this, &QWidget::close, Qt::QueuedConnection);
        });
        return;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/state"), saveState());
    if (settings_) {
        settings_->close();
    }
    event->accept();
}

bool jupiteredit::ui::MainWindow::smokeTest()
{
    const auto menus = menuBar()->actions();
    if (menus.size() != 3 || status_->text() != QStringLiteral("Ready")
        || editor_->document() != &viewModel_.document()) {
        return false;
    }
    showSettings();
    const bool settingsShown = settings_ && settings_->isVisible()
        && settings_->windowTitle() == QStringLiteral("Settings - %1").arg(titania::identity().name);
    settings_->close();
    return settingsShown && windowTitle() == QStringLiteral("Untitled - JupiterEdit");
}
