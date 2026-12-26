#include <jupiteredit/folder_search.hpp>
#include <QDirListing>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringConverter>
namespace jupiteredit
{
FolderResults searchFolder(const FolderQuery &options, const std::atomic_bool &stop)
{
    FolderResults out;
    if (!QFileInfo(options.path).isDir())
    {
        out.error = "Choose an existing folder.";
        return out;
    }
    if (options.pattern.isEmpty())
    {
        out.error = "Enter text to find.";
        return out;
    }
    const QRegularExpression re(
        options.regex ? options.pattern : QRegularExpression::escape(options.pattern),
        QRegularExpression::UseUnicodePropertiesOption |
            (options.matchCase ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption));
    if (!re.isValid())
    {
        out.error = re.errorString();
        return out;
    }
    QStringList masks;
    for (const auto &m : options.masks.split(';'))
        if (!m.trimmed().isEmpty())
            masks << m.trimmed();
    using Flag = QDirListing::IteratorFlag;
    auto flags = Flag::FilesOnly | (options.recursive ? Flag::Recursive : Flag::Default);
    constexpr qint64 limit = 32 * 1024 * 1024;
    for (const auto &entry : QDirListing(options.path, masks, flags))
    {
        if (stop.load())
            break;
        QFile file(entry.filePath());
        if (entry.size() > limit || !file.open(QIODevice::ReadOnly))
        {
            ++out.skipped;
            continue;
        }
        QByteArray bytes = file.read(limit + 1);
        if (bytes.size() > limit || file.error() != QFile::NoError)
        {
            ++out.skipped;
            continue;
        }
        const auto encoding = QStringConverter::encodingForData(bytes);
        if (!encoding && bytes.contains('\0'))
        {
            ++out.skipped;
            continue;
        }
        QStringDecoder decoder(encoding.value_or(QStringConverter::Utf8), QStringConverter::Flag::Stateless);
        QString text = decoder.decode(bytes);
        if (decoder.hasError() || text.contains(QChar::Null))
        {
            ++out.skipped;
            continue;
        }
        ++out.files;
        text.replace("\r\n", "\n").replace('\r', '\n');
        const QStringView body(text);
        qsizetype start = 0;
        for (int line = 1; start < body.size(); ++line)
        {
            if (stop.load())
                return out;
            auto end = body.indexOf('\n', start);
            if (end < 0)
                end = body.size();
            const auto content = body.sliced(start, end - start);
            const auto found = re.matchView(content);
            if (found.hasMatch())
            {
                const qsizetype from = std::max<qsizetype>(0, found.capturedStart() - 50);
                out.hits.push_back({entry.filePath(), content.sliced(from).left(220).trimmed().toString(), line});
                if (out.hits.size() >= 5000)
                {
                    out.truncated = true;
                    return out;
                }
            }
            start = end + 1;
        }
    }
    return out;
}
} // namespace jupiteredit
