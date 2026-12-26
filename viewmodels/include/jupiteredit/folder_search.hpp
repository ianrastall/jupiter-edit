#pragma once
#include <QStringList>
#include <atomic>
namespace jupiteredit
{
struct FolderQuery
{
    QString path, masks, pattern;
    bool matchCase = false, regex = false, recursive = true;
};
struct FolderHit
{
    QString path, excerpt;
    int line;
};
struct FolderResults
{
    QList<FolderHit> hits;
    QString error;
    int files = 0, skipped = 0;
    bool truncated = false;
};
FolderResults searchFolder(const FolderQuery &options, const std::atomic_bool &stop);
} // namespace jupiteredit
