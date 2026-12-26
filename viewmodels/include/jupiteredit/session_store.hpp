#pragma once

#include <QByteArray>
#include <QString>
#include <QList>

namespace jupiteredit::session
{
// Atomic, user-protected files. Call on a worker.
QString saveBlob(const QString &path, const QByteArray &data);
bool loadBlob(const QString &path, QByteArray &data);

struct Tab
{
    QString path;
    QString recoveredFrom;
    QString language;
    QString title;
    bool pinned = false;
    int color = 0;
    int pane = 0;
    QString draft;
    QByteArray baseline;
    QByteArray text;
    qint64 anchor = 0;
    qint64 caret = 0;
    qint64 firstLine = 0;
    qint64 xOffset = 0;
    QList<int> bookmarks;
    int number = 0;
    int encoding = 0;
    bool dirty = false;
};
struct Snapshot
{
    QList<Tab> tabs;
    int active = 0;
    QString warning;
    bool blocked = false;
};
QString newId();
QByteArray fingerprint(const QByteArray &bytes);
Snapshot read(const QString &directory);
QString write(const QString &directory, const Snapshot &snapshot);
} // namespace jupiteredit::session
