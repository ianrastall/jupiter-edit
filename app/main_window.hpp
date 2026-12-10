#pragma once

#include <jupiter/core.hpp>

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QSet>

#include <functional>
#include <optional>

class QAction;
class QLabel;
class QMenu;
class QToolButton;

namespace jupiter {
class DocumentTabs;
class DocumentViewModel;
class FindBar;
class SourceEditor;
}

namespace titania {
class SettingsWindow;
}

namespace jupiteredit {
class MainViewModel;
}

namespace jupiteredit::ui {

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(MainViewModel& viewModel, QWidget* parent = nullptr);

    // Opens a file given on the command line or dropped on the window.
    void openFile(const QString& path);

    // Exercises the menus, the tabs, the find bar and the settings window; used by the offscreen
    // app.smoke test.
    [[nodiscard]] bool smokeTest();

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void buildMenus();
    void buildStatusBar();
    void showSettings();
    void restoreLayout();
    void bindCurrent(jupiter::SourceEditor* editor);
    void updateRecentMenu();
    void fillEncodingMenu(QMenu* menu, bool reopen);
    void fillLineEndingsMenu(QMenu* menu);

    [[nodiscard]] jupiter::DocumentViewModel& current();
    [[nodiscard]] jupiter::SourceEditor* editor() const;

    void open();
    // Saves the document to its file, or asks for one. Returns false when the person cancelled.
    bool save(jupiter::DocumentViewModel& document);
    bool saveAs(jupiter::DocumentViewModel& document, std::optional<jupiter::core::Encoding> encoding = {});
    void saveWithEncoding(jupiter::core::Encoding encoding);
    void saveAll();
    void closeDocument(int index);
    void closeAll();
    void goToLine();
    // Runs `then` once `document` may be closed: at once when it has no unsaved changes, after a
    // save the person asks for, or never when they cancel.
    void whenDiscardable(jupiter::DocumentViewModel* document, std::function<void()> then);
    // The same for every document, asking about each with unsaved changes in turn.
    void whenAllDiscardable(std::function<void()> then, bool first = true);
    void showFailure(const QString& title, const QString& message);

    MainViewModel& viewModel_;
    jupiter::DocumentTabs* tabs_ = nullptr;
    jupiter::FindBar* findBar_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* caret_ = nullptr;
    QToolButton* encoding_ = nullptr;
    QToolButton* lineEndings_ = nullptr;
    QMenu* recentMenu_ = nullptr;
    QAction* undo_ = nullptr;
    QAction* redo_ = nullptr;
    QList<QAction*> selectionActions_;
    QAction* wordWrap_ = nullptr;
    QList<QMetaObject::Connection> currentConnections_;
    QPointer<titania::SettingsWindow> settings_;
    // What to do once a document's save in progress finishes.
    QHash<jupiter::DocumentViewModel*, std::function<void()>> afterSave_;
    // Documents whose changes the person chose not to save, while closing several.
    QSet<jupiter::DocumentViewModel*> discarded_;
    bool closing_ = false;
};

}
