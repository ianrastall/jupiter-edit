#pragma once

#include <jupiter/document_view_model.hpp>

#include <QObject>
#include <QString>

namespace jupiteredit {

// State and commands for the main window: the open document and what the title and status bar
// say about it. Links Qt Core and Gui only; widgets bind to it.
class MainViewModel final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY windowTitleChanged)

public:
    explicit MainViewModel(QObject* parent = nullptr);

    // The release version, available before any QApplication exists.
    [[nodiscard]] static QString applicationVersion();

    [[nodiscard]] QString version() const;
    [[nodiscard]] QString status() const;
    // "notes.txt - JupiterEdit", with "*" before the name while there are unsaved changes.
    [[nodiscard]] QString windowTitle() const;

    [[nodiscard]] jupiter::DocumentViewModel& document() { return document_; }
    [[nodiscard]] const jupiter::DocumentViewModel& document() const { return document_; }

    // "Ln 12, Col 5" for the status bar.
    [[nodiscard]] static QString caretText(int line, int column);

signals:
    void statusChanged();
    void windowTitleChanged();

private:
    void setStatus(const QString& status);

    jupiter::DocumentViewModel document_;
    QString status_;
};

}
