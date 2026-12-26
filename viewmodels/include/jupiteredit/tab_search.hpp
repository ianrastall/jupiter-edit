#pragma once
#include <jupiter/document_view_model.hpp>
#include <jupiter/workspace_view_model.hpp>
#include <QPointer>
#include <atomic>

namespace jupiteredit::search
{
using Doc = jupiter::DocumentViewModel;
using Workspace = jupiter::WorkspaceViewModel;
using Edits = std::vector<jupiter::core::Edit>;
enum class Mode
{
    Literal,
    Extended,
    Regex
};
struct Counter
{
    int start = 1, step = 1, repeat = 1, width = 0, base = 10;
    bool spaces = false, restart = false;
    [[nodiscard]] bool valid() const;
    [[nodiscard]] QString format(qsizetype ordinal) const;
};
struct Query
{
    QString find, replace;
    Mode mode = Mode::Literal;
    bool matchCase = false, wholeWord = false;
    Counter counter;
    [[nodiscard]] bool numbered() const;
};
struct Input
{
    QByteArray text;
    qsizetype start = 0;
    qsizetype end = -1;
};
struct Hit
{
    int tab = 0;
    int line = 0;
    qsizetype start = 0, length = 0;
    QString context, replacement;
};
struct Result
{
    QString error;
    QList<Hit> hits;
    QList<Edits> edits;
    int matchedTabs = 0, changedTabs = 0, changes = 0;
    bool truncated = false;
};
Result scan(const QList<Input> &inputs, const Query &query, const std::atomic_bool &stop);

struct Target
{
    QPointer<Doc> doc;
    quint64 revision;
    QString name;
    QString path;
};
struct Batch
{
    QList<Target> targets;
    bool all = true, ordered = false;
    bool current(const Workspace &ws) const;
    QString commit(Workspace &ws, const Result &result, Batch &undo) const;
    bool reverse(Workspace &ws);
};
} // namespace jupiteredit::search
