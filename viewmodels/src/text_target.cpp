#include <jupiteredit/text_target.hpp>
#include <QCollator>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace jupiteredit
{
using namespace jupiter;
TextTarget TextTarget::capture(DocumentViewModel *doc, core::Range r, std::size_t caret, bool lines)
{
    const auto bytes = doc->text();
    const auto size = static_cast<std::size_t>(bytes.size());
    const bool selected = r.start != r.end;
    if (!selected)
        r = {0, size};
    if (lines && selected)
    {
        const auto newline = [&](std::size_t i) { return bytes[i] == '\r' || bytes[i] == '\n'; };
        while (r.start && !newline(r.start - 1))
            --r.start;
        if (r.end && !newline(r.end - 1))
            while (r.end < size && !newline(r.end))
                ++r.end;
    }
    const auto ending = doc->newLine();
    return {doc,
            doc->revision(),
            r,
            caret,
            bytes.sliced(r.start, r.end - r.start),
            ending == core::LineEnding::Cr   ? "\r"
            : ending == core::LineEnding::Lf ? "\n"
                                             : "\r\n",
            selected};
}

static QString normalized(QString text)
{
    return text.replace("\r\n", "\n").replace('\r', '\n');
}

QString TextTarget::input() const
{
    return normalized(QString::fromUtf8(original));
}

QString TextTarget::commit(WorkspaceViewModel &workspace, QString text, Destination where) const
{
    const bool fresh = where == Destination::NewTab;
    if (!fresh &&
        (!document || document != workspace.current() || document->revision() != revision || document->isBusy()))
        return "The source changed or is busy. Open the result in a new tab or start again.";
    text = normalized(std::move(text));
    const bool replace = where == Destination::Replace;
    if (replace && text == input())
        return "The result is unchanged.";
    // Retain the source's exact line terminators for line-preserving edits.
    QString output;
    if (replace && text.count('\n') == input().count('\n'))
    {
        qsizetype pos = 0, old = 0;
        output.reserve(text.size());
        while (true)
        {
            const auto stop = text.indexOf('\n', pos);
            if (stop < 0)
            {
                output += QStringView(text).sliced(pos);
                break;
            }
            output += QStringView(text).sliced(pos, stop - pos);
            while (old < original.size() && original[old] != '\r' && original[old] != '\n')
                ++old;
            if (old < original.size() && original[old] == '\r')
            {
                output += '\r';
                ++old;
            }
            if (old < original.size() && original[old] == '\n')
            {
                output += '\n';
                ++old;
            }
            pos = stop + 1;
        }
    }
    else
        output = text.replace("\n", eol);
    auto *dest = fresh ? workspace.newDocument() : document.data();
    const core::Edit edit{fresh     ? 0
                          : replace ? range.start
                                    : caret,
                          replace ? range.end - range.start : 0, output.toStdString()};
    if (edit.inserted.empty() && !edit.removed)
        return {};
    dest->breakTyping();
    if (!dest->applyExternalEdits({&edit, 1}))
        return "The document refused the edit.";
    return {};
}

QStringList transforms()
{
    return {"UPPERCASE",
            "lowercase",
            "Title Case",
            "Sentence case",
            "camelCase",
            "PascalCase",
            "snake_case",
            "kebab-case",
            "Straighten quotes",
            "URL encode",
            "URL decode",
            "Base64 encode",
            "Base64 decode",
            "Trim each line",
            "Remove blank lines",
            "Remove duplicate lines",
            "Collapse repeated spaces",
            "Sort lines A–Z",
            "Sort lines Z–A",
            "Reverse line order",
            "Number lines",
            "Remove trailing spaces",
            "Tabs to spaces",
            "Join lines"};
}

QString transform(QString s, const QString &name)
{
    const auto id = transforms().indexOf(name);
    if (id == 0)
        return s.toUpper();
    if (id == 1)
        return s.toLower();
    if (id == 2 || id == 3)
    {
        s = s.toLower();
        const QRegularExpression re(id == 2 ? R"(\p{L}[\p{L}\p{M}\p{N}'’]*)" : R"((?:^|[.!?]\s+|\n)\s*\p{L})");
        auto matches = re.globalMatch(s);
        QString out;
        qsizetype start = 0;
        while (matches.hasNext())
        {
            auto m = matches.next();
            auto i = id == 2 ? m.capturedStart() : m.capturedEnd() - 1;
            out += QStringView(s).sliced(start, i - start);
            out += s[i].toUpper();
            start = i + 1;
        }
        return out + s.mid(start);
    }
    if (id >= 4 && id <= 7)
    {
        s.replace(QRegularExpression(R"(([\p{Ll}\p{N}])(\p{Lu}))"), "\\1 \\2");
        auto words = s.toLower().split(QRegularExpression(R"([^\p{L}\p{M}\p{N}]+)"), Qt::SkipEmptyParts);
        if (id < 6)
            for (qsizetype i = id == 4 ? 1 : 0; i < words.size(); ++i)
                words[i][0] = words[i].at(0).toUpper();
        return words.join(id == 6 ? "_" : id == 7 ? "-" : "");
    }
    if (id == 8)
        return s.replace(QRegularExpression("[“”„‟«»]"), "\"").replace(QRegularExpression("[‘’‚‛]"), "'");
    if (id == 9)
        return QString::fromLatin1(s.toUtf8().toPercentEncoding("!'()*"));
    if (id == 10 || id == 12)
    {
        QByteArray decoded;
        if (id == 10)
        {
            if (s.contains(QRegularExpression("%(?![a-fA-F0-9]{2})")))
                return s;
            decoded = QByteArray::fromPercentEncoding(s.toUtf8());
        }
        else
        {
            auto result = QByteArray::fromBase64Encoding(QString(s).remove(QRegularExpression("\\s")).toUtf8(),
                                                         QByteArray::AbortOnBase64DecodingErrors);
            if (!result)
                return s;
            decoded = result.decoded;
        }
        return decoded.isValidUtf8() ? QString::fromUtf8(decoded) : s;
    }
    if (id == 11)
        return QString::fromLatin1(s.toUtf8().toBase64());
    if (id == 16)
        return s.replace(QRegularExpression("[\\t ]{2,}"), " ");
    if (id == 22)
        return s.replace("\t", "    ");
    bool terminated = s.endsWith('\n');
    if (terminated)
        s.chop(1);
    auto lines = s.split('\n');
    switch (id)
    {
    case 13:
        for (auto &line : lines)
            line = line.trimmed();
        break;
    case 14:
        lines.removeIf([](const QString &l) { return l.trimmed().isEmpty(); });
        break;
    case 15:
        lines.removeDuplicates();
        break;
    case 17:
    case 18: {
        QCollator collator;
        collator.setNumericMode(true);
        std::stable_sort(lines.begin(), lines.end(), [&](const auto &a, const auto &b) {
            return id == 17 ? collator.compare(a, b) < 0 : collator.compare(b, a) < 0;
        });
        break;
    }
    case 19:
        std::reverse(lines.begin(), lines.end());
        break;
    case 20:
        for (qsizetype i = 0; i < lines.size(); ++i)
            lines[i].prepend(QString::number(i + 1) + ". ");
        break;
    case 21: {
        const QRegularExpression re("[ \\t]+$");
        for (auto &line : lines)
            line.remove(re);
        break;
    }
    case 23:
        return lines.join(' ') + (terminated ? "\n" : "");
    default:
        break;
    }
    return lines.join('\n') + (terminated && !lines.isEmpty() ? "\n" : "");
}
} // namespace jupiteredit
