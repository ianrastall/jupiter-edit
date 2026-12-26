#pragma once
#include <jupiter/document_view_model.hpp>
#include <jupiter/workspace_view_model.hpp>
#include <QPointer>
#include <QStringList>

namespace jupiteredit
{
enum class Destination
{
    Replace,
    Insert,
    NewTab
};

// Byte offsets belong to the captured document revision, never to whichever tab is active later.
struct TextTarget
{
    QPointer<jupiter::DocumentViewModel> document;
    std::uint64_t revision;
    jupiter::core::Range range;
    std::size_t caret;
    QByteArray original;
    QString eol;
    bool selection;
    static TextTarget capture(jupiter::DocumentViewModel *doc, jupiter::core::Range selection, std::size_t caret,
                              bool lines = false);
    [[nodiscard]] QString input() const;
    [[nodiscard]] QString commit(jupiter::WorkspaceViewModel &workspace, QString text, Destination where) const;
};

QStringList transforms();
QString transform(QString input, const QString &name);
} // namespace jupiteredit
