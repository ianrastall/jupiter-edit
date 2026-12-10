#pragma once

#include <jupiter/document_view_model.hpp>
#include <jupiter/recent_files.hpp>
#include <jupiter/workspace_view_model.hpp>

#include <QObject>
#include <QString>

namespace jupiteredit {

// State and commands for the main window: the open documents, the recent files and what the title
// and status bar say about them. Links Qt Core and Gui only; widgets bind to it.
class MainViewModel final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString status READ status WRITE setStatus NOTIFY statusChanged)
    Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY windowTitleChanged)

public:
    explicit MainViewModel(QObject* parent = nullptr);

    // The release version, available before any QApplication exists.
    [[nodiscard]] static QString applicationVersion();

    [[nodiscard]] QString version() const;
    [[nodiscard]] QString status() const;
    // A short result for the status bar ("Opened notes.txt").
    void setStatus(const QString& status);
    // "notes.txt - JupiterEdit" for the current document, with "*" before the name while it has
    // unsaved changes.
    [[nodiscard]] QString windowTitle() const;

    [[nodiscard]] jupiter::WorkspaceViewModel& workspace() { return workspace_; }
    [[nodiscard]] const jupiter::WorkspaceViewModel& workspace() const { return workspace_; }
    [[nodiscard]] jupiter::RecentFiles& recentFiles() { return recent_; }
    // The current document; there always is one.
    [[nodiscard]] jupiter::DocumentViewModel& document() { return *workspace_.current(); }
    [[nodiscard]] const jupiter::DocumentViewModel& document() const { return *workspace_.current(); }

    // "Ln 12, Col 5" for the status bar.
    [[nodiscard]] static QString caretText(int line, int column);

signals:
    void statusChanged();
    void windowTitleChanged();

private:
    void watch(jupiter::DocumentViewModel* document);

    jupiter::RecentFiles recent_;
    jupiter::WorkspaceViewModel workspace_;
    QString status_;
};

}
