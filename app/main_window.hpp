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
class QDockWidget;
class QLineEdit;
class QListWidget;
class QToolButton;

namespace jupiter {
class DocumentTabs;
class DocumentViewModel;
class SourceEditor;
}

namespace titania {
class SettingsWindow;
}

namespace jupiteredit {
class MainViewModel;
namespace search { struct Query; }
}

namespace jupiteredit::ui {

enum class SearchOperation;
class SearchPanel;
class EditorPanes;
class Navigation;
class EditorSession;
class Utilities;
class Macros;
class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(MainViewModel& viewModel, QWidget* parent = nullptr);

    // Opens a file given on the command line or dropped on the window.
    void startSession(const QString& folder, const QStringList& paths);
    static int checkSession();
    static int checkSearch();
    static int checkMacros();
    static int checkPanes();
    bool activateSession(const QStringList& paths);
    void checkTools();
    jupiter::DocumentViewModel* openFile(const QString& path);

    // Exercises the menus, the tabs, the find bar and the settings window; used by the offscreen
    // app.smoke test.
    [[nodiscard]] bool smokeTest();

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void configureEditor(jupiter::SourceEditor* editor);
    void findFiles();
    void buildSearch(QMenu* edit);
    void recordSearch(SearchOperation operation, const search::Query &query, bool selection);
    void selectOccurrences(bool all);
    void bookmarkCommand(int command);
    SearchPanel* search_ = nullptr;
    friend class SearchPanel;
    void editorMenus(QMenu* edit, QMenu* view);
    void buildMenus();
    void buildMacros(QMenu *edit);
    void loadMacros(const QString &folder);
    bool macrosBusy() const;
    friend class Macros;
    Macros *macros_ = nullptr;
    void buildPanes(QMenu* view);
    void openBeside(const QString& path);
    void savePaneLayout();
    void restorePanes();
    void updatePanes();
    void openWorkspaceFolder(const QString& path);
    void buildNavigation(QMenu* file,QMenu* view);
    EditorPanes* panes_=nullptr;
    Navigation* navigation_=nullptr;
    friend class EditorPanes;
    friend class Navigation;
    void buildTabCommands(QMenu* file, QMenu* view);
    void refreshDocuments();
    void updateCaption();
    void renameTab();
    enum class CloseGroup { Unchanged, Others, Left, Right, Unpinned };
    void closeGroup(CloseGroup group);
    void closeBatch(QList<QPointer<jupiter::DocumentViewModel>> targets);
    QDockWidget* documentDock_ = nullptr;
    QLineEdit* documentFilter_ = nullptr;
    QListWidget* documents_ = nullptr;
    bool refreshPending_ = false;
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
    void saveCopy(const QString& path);
    bool copying_ = false;
    void closeDocument(int index);
    void closeAll();
    void goToLine();
    // Runs `then` once `document` may be closed: at once when it has no unsaved changes, after a
    // save the person asks for, or never when they cancel.
    void whenDiscardable(jupiter::DocumentViewModel* document, std::function<void()> then);
    // The same for every document, asking about each with unsaved changes in turn.
    void whenAllDiscardable(std::function<void()> then, bool first = true);
    void showFailure(const QString& title, const QString& message);

    friend class EditorSession;
    EditorSession* session_ = nullptr;
    QAction* remember_ = nullptr;
    Utilities* utilities_ = nullptr;
    MainViewModel& viewModel_;
    jupiter::DocumentTabs* tabs_ = nullptr;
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
