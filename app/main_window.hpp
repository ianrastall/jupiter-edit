#pragma once

#include <QMainWindow>
#include <QPointer>

#include <functional>

class QAction;
class QLabel;

namespace jupiter {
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

    // Opens a file given on the command line.
    void openFile(const QString& path);

    // Exercises the menus, the editor and the settings window; used by the offscreen app.smoke test.
    [[nodiscard]] bool smokeTest();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildMenus();
    void buildStatusBar();
    void showSettings();
    void restoreLayout();

    void newDocument();
    void open();
    // Saves to the document's file, or asks for one. Returns false when the person cancelled.
    bool save();
    bool saveAs();
    // Runs `then` once the document may be replaced: at once when it has no unsaved changes,
    // after a save the person asks for, or never when they cancel.
    void whenDiscardable(std::function<void()> then);
    void showFailure(const QString& title, const QString& message);

    MainViewModel& viewModel_;
    jupiter::SourceEditor* editor_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* caret_ = nullptr;
    QLabel* encoding_ = nullptr;
    QLabel* lineEndings_ = nullptr;
    QPointer<titania::SettingsWindow> settings_;
    std::function<void()> afterSave_;
    bool closing_ = false;
};

}
