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
struct Query
{
    QString find, replace;
    Mode mode = Mode::Literal;
    bool matchCase = false, wholeWord = false;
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
    bool all = true;
    bool current(const Workspace &ws) const;
    QString commit(Workspace &ws, const Result &result, Batch &undo) const;
    bool reverse(Workspace &ws);
};
} // namespace jupiteredit::search
