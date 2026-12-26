#include <jupiteredit/session_store.hpp>

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <windows.h>
#include <dpapi.h>
#include <limits>

namespace jupiteredit::session
{
namespace
{
constexpr quint32 previousFormat = 0x4a555002;
constexpr quint32 format = 0x4a555004;
// A single atomic write for a typical collection of notes. Large revisions stay
// separate so a caret movement never requires rewriting a large document.
constexpr qsizetype inlineLimit = 128 * 1024;
constexpr qsizetype inlineBudget = 4 * 1024 * 1024;
const QString manifest = QStringLiteral("tabs.session");

// DPAPI authenticates each blob and restricts decryption to this Windows user.
bool protect(const QByteArray &in, QByteArray &out, bool encrypt)
{
    if (in.size() > (std::numeric_limits<DWORD>::max)())
        return false;
    DATA_BLOB src{static_cast<DWORD>(in.size()), reinterpret_cast<BYTE *>(const_cast<char *>(in.constData()))};
    DATA_BLOB dst{};
    BOOL ok = encrypt
                  ? CryptProtectData(&src, L"Jupiter", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst)
                  : CryptUnprotectData(&src, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst);
    if (!ok)
        return false;
    out = QByteArray(reinterpret_cast<const char *>(dst.pbData), dst.cbData);
    SecureZeroMemory(dst.pbData, dst.cbData);
    LocalFree(dst.pbData);
    return true;
}

} // namespace

QString saveBlob(const QString &path, const QByteArray &data)
{
    QByteArray protectedBytes;
    if (!protect(data, protectedBytes, true))
        return "Windows could not protect the data.";
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(protectedBytes) != protectedBytes.size() || !file.commit())
        return "Could not write " + QDir::toNativeSeparators(path) + ". " + file.errorString();
    return {};
}

bool loadBlob(const QString &path, QByteArray &data)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const auto bytes = f.readAll();
    return f.error() == QFile::NoError && !bytes.isEmpty() && protect(bytes, data, false);
}

namespace
{
bool validId(const QString &id)
{
    return !QUuid::fromString(id).isNull() && QUuid::fromString(id).toString(QUuid::WithoutBraces) == id;
}

bool decode(QByteArray data, Snapshot &out)
{
    QDataStream in(&data, QIODevice::ReadOnly);
    in.setVersion(QDataStream::Qt_6_6);
    quint32 magic = 0;
    int count = 0;
    in >> magic >> count >> out.active;
    if ((magic > format || magic < previousFormat) || count < 0 || count > 100000 || out.active < 0 ||
        out.active >= qMax(count, 1))
        return false;
    for (int i = 0; i < count; ++i)
    {
        Tab tab;
        in >> tab.path >> tab.recoveredFrom >> tab.language >> tab.draft >> tab.baseline >> tab.anchor >>
            tab.caret >> tab.firstLine >> tab.xOffset >> tab.bookmarks >> tab.number >> tab.encoding >> tab.dirty;
        if (magic > previousFormat)
            in >> tab.title >> tab.pinned >> tab.color;
        if (magic == format)
            in >> tab.pane;
        if (tab.dirty && tab.draft.isEmpty())
        {
            in >> tab.text;
            if (!tab.text.isValidUtf8())
                return false;
        }
        else if (tab.dirty ? !validId(tab.draft) : !tab.draft.isEmpty())
            return false;
        if (in.status() != QDataStream::Ok)
            return false;
        out.tabs.append(std::move(tab));
    }
    return in.atEnd();
}
} // namespace

QString newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
QByteArray fingerprint(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

Snapshot read(const QString &directory)
{
    Snapshot state;
    const QDir dir(directory);
    const auto index = dir.filePath(manifest);
    if (!QFileInfo::exists(index))
        return state;
    QByteArray bytes;
    if (!loadBlob(index, bytes) || !decode(bytes, state))
    {
        state = {};
        state.warning = "The previous session could not be read.";
    }
    else
    {
        for (int i = state.tabs.size() - 1; i >= 0; --i)
        {
            auto &tab = state.tabs[i];
            if (!tab.dirty)
                continue;
            if (tab.draft.isEmpty())
            {
                tab.draft = newId();
                continue;
            }
            QByteArray payload;
            if (!loadBlob(dir.filePath(tab.draft + ".draft"), payload) ||
                !payload.startsWith(tab.draft.toLatin1()) || !payload.sliced(tab.draft.size()).isValidUtf8())
            {
                state.warning = "Some drafts could not be read. The remaining tabs were recovered.";
                if (i < state.active)
                    --state.active;
                state.tabs.removeAt(i);
            }
            else
            {
                tab.text = payload.sliced(tab.draft.size());
            }
        }
        state.active = qBound(0, state.active, qMax(0, static_cast<int>(state.tabs.size()) - 1));
    }
    if (!state.warning.isEmpty())
    {
        const QString backup = directory + "-unreadable-" + newId();
        if (QDir().rename(directory, backup))
        {
            state.warning += " The original session is preserved in " + QDir::toNativeSeparators(backup);
            for (auto &tab : state.tabs)
                if (tab.dirty)
                    tab.draft = newId();
        }
        else
        {
            state.blocked = true;
            state.warning += " Automatic recovery is paused to protect the original session.";
        }
    }
    return state;
}

QString write(const QString &directory, const Snapshot &snapshot)
{
    const QDir dir(directory);
    if (!dir.mkpath("."))
        return "Could not create " + QDir::toNativeSeparators(directory);
    QByteArray metadata;
    QDataStream out(&metadata, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_6);
    out << format << static_cast<int>(snapshot.tabs.size()) << snapshot.active;
    QSet<QString> keep;
    qsizetype remaining = inlineBudget;
    for (const auto &t : snapshot.tabs)
    {
        if (t.dirty && !validId(t.draft))
            return "Invalid draft identifier.";
        const bool packed = t.dirty && t.text.size() <= inlineLimit && t.text.size() <= remaining;
        if (t.dirty && !packed)
        {
            const QString name = t.draft + ".draft";
            // Revisions are immutable. Commit the new draft before publishing its name.
            if (!QFileInfo::exists(dir.filePath(name)))
            {
                const auto error = saveBlob(dir.filePath(name), t.draft.toLatin1() + t.text);
                if (!error.isEmpty())
                    return error;
            }
            keep.insert(name);
        }
        out << t.path << t.recoveredFrom << t.language << (packed ? QString{} : t.draft) << t.baseline << t.anchor
            << t.caret << t.firstLine << t.xOffset << t.bookmarks << t.number << t.encoding << t.dirty << t.title
            << t.pinned << t.color << t.pane;
        if (packed)
        {
            remaining -= t.text.size();
            out << t.text;
        }
    }
    if (out.status() != QDataStream::Ok)
        return "Could not prepare the session.";
    if (const auto error = saveBlob(dir.filePath(manifest), metadata); !error.isEmpty())
        return error;
    // Only prune our own now-unreferenced revisions after the atomic manifest replacement.
    for (const auto &file : dir.entryList({"*.draft"}, QDir::Files | QDir::NoSymLinks))
    {
        if (validId(file.chopped(6)) && !keep.contains(file) && !QFile::remove(dir.filePath(file)) &&
            snapshot.tabs.isEmpty())
            return "Could not clear an old draft in " + QDir::toNativeSeparators(directory);
    }
    return {};
}
} // namespace jupiteredit::session
