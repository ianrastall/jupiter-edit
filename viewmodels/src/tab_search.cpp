#include <jupiteredit/tab_search.hpp>
#include <QRegularExpression>
#include <algorithm>
#include <limits>

namespace jupiteredit::search
{
bool Counter::valid() const
{
    return repeat > 0 && width >= 0 && width <= 64 && (base == 2 || base == 8 || base == 10 || base == 16);
}

QString Counter::format(qsizetype ordinal) const
{
    // The search cap and int inputs keep all intermediates within 64 bits.
    const qint64 value = start + qint64(step) * (ordinal / repeat);
    const QString sign = value < 0 ? "-" : "";
    const auto digits = QString::number(qAbs(value), base).toUpper();
    return spaces ? (sign + digits).rightJustified(width, ' ') : sign + digits.rightJustified(width, '0');
}

bool Query::numbered() const
{
    return replace.contains("${counter}");
}

namespace
{
constexpr qsizetype hitLimit = 100000;
constexpr qsizetype outputLimit = 128 * 1024 * 1024;
QString expand(const QString &value, const QRegularExpressionMatch *match, QString &error, qsizetype &remaining,
               QStringView counter = {}, bool literal = false)
{
    QString result;
    auto add = [&](QStringView s) {
        if (s.size() > remaining)
        {
            error = "Replacement text is too large. Narrow the search.";
            return;
        }
        result += s;
        remaining -= s.size();
    };
    for (qsizetype i = 0; i < value.size() && error.isEmpty(); ++i)
    {
        auto ch = value.at(i);
        const auto next = i + 1 < value.size() ? value.at(i + 1) : QChar();
        const auto tail = QStringView(value).sliced(i);
        if (!counter.isNull() && tail.startsWith(u"$${counter}"))
        {
            add(QStringView(u"${counter}"));
            i += 10;
        }
        else if (!counter.isNull() && tail.startsWith(u"${counter}"))
        {
            add(counter);
            i += 9;
        }
        else if (!literal && ch == '\\' &&
                 (next == '\\' || next == 'n' || next == 'r' || next == 't' || next == '0'))
        {
            QChar c = next == 'n'   ? QChar('\n')
                      : next == 'r' ? QChar('\r')
                      : next == 't' ? QChar('\t')
                      : next == '0' ? QChar()
                                    : next;
            add(QStringView(&c, 1));
            ++i;
        }
        else if (match && ch == '$' && next == '$')
        {
            add(QStringView(&ch, 1));
            ++i;
        }
        else if (match && ((ch == '$' && next == '{') || ((ch == '$' || ch == '\\') && next.isDigit())))
        {
            QString group;
            if (next == '{')
            {
                const auto end = value.indexOf('}', i + 2);
                if (end < 0)
                {
                    error = "Missing } in replacement group.";
                    break;
                }
                group = value.mid(i + 2, end - i - 2);
                i = end;
            }
            else
            {
                auto start = i + 1;
                while (i + 1 < value.size() && value.at(i + 1).isDigit())
                    ++i;
                group = value.mid(start, i - start + 1);
            }
            bool numeric = false;
            auto n = group.toInt(&numeric);
            const auto pattern = match->regularExpression();
            if (numeric && n >= 0 && n <= pattern.captureCount())
                add(match->capturedView(n));
            else if (!numeric && !group.isEmpty() && pattern.namedCaptureGroups().contains(group))
                add(match->capturedView(group));
            else
                error = "Unknown replacement group: " + group;
        }
        else
            add(QStringView(&ch, 1));
    }
    return result;
}

int lineBreaks(QStringView part, bool followedByLf = false)
{
    int n = 0;
    for (qsizetype i = 0; i < part.size(); ++i)
        if (part[i] == '\n' || (part[i] == '\r' && (i + 1 == part.size() ? !followedByLf : part[i + 1] != '\n')))
            ++n;
    return n;
}

// Scintilla and the Rust core use UTF-8 byte positions. Advance the UTF-16
// search cursor once, without re-encoding the whole prefix for every hit.
QString decode(QByteArrayView bytes)
{
    auto s = QString::fromUtf8(bytes);
    if (bytes.startsWith("\xef\xbb\xbf"))
        s.prepend(QChar(0xfeff));
    return s;
}
void compact(Edits &edits, const QByteArray &bytes)
{
    if (edits.size() <= 1000)
    {
        std::reverse(edits.begin(), edits.end());
        return;
    }
    // Large result sets would otherwise generate thousands of widget updates.
    const auto start = edits.front().start;
    auto at = start;
    std::string text;
    for (const auto &e : edits)
    {
        text.append(bytes.constData() + at, e.start - at);
        text += e.inserted;
        at = e.start + e.removed;
    }
    edits.clear();
    edits.push_back({start, at - start, std::move(text)});
}
} // namespace

Result scan(const QList<Input> &inputs, const Query &q, const std::atomic_bool &stop)
{
    Result out;
    const bool regex = q.mode == Mode::Regex;
    const bool numbered = q.numbered();
    if (numbered && !q.counter.valid())
    {
        out.error = "Check the counter format and repeat count.";
        return out;
    }
    QString pattern = q.find;
    qsizetype budget = outputLimit;
    if (q.mode == Mode::Extended)
        pattern = expand(pattern, nullptr, out.error, budget);
    if (pattern.isEmpty())
    {
        out.error = "Enter text to find.";
        return out;
    }
    if (!regex)
        pattern = QRegularExpression::escape(pattern);
    if (q.wholeWord)
        pattern = QStringLiteral("(?<!\\w)(?:") + pattern + QStringLiteral(")(?!\\w)");
    auto flags = QRegularExpression::UseUnicodePropertiesOption | QRegularExpression::MultilineOption;
    if (!q.matchCase)
        flags |= QRegularExpression::CaseInsensitiveOption;
    const QRegularExpression re(QStringLiteral("(*ANYCRLF)") + pattern, flags);
    if (!re.isValid())
    {
        out.error = "Invalid search pattern: " + re.errorString();
        return out;
    }
    const QString literal =
        !numbered && q.mode == Mode::Extended ? expand(q.replace, nullptr, out.error, budget) : q.replace;
    if (!out.error.isEmpty())
        return out;
    out.edits.resize(inputs.size());
    for (int tab = 0; tab < inputs.size(); ++tab)
    {
        if (stop.load())
        {
            out.error = "Search cancelled.";
            return out;
        }
        const auto &src = inputs[tab];
        const auto end = src.end < 0 ? src.text.size() : src.end;
        if (src.start < 0 || end < src.start || end > src.text.size())
        {
            out.error = "Invalid selection.";
            return out;
        }
        const auto s = decode(QByteArrayView(src.text).sliced(src.start, end - src.start));
        auto it = re.globalMatch(s);
        auto &edits = out.edits[tab];
        qsizetype byte = src.start, pos = 0;
        int line = 1;
        if (src.start)
            line += lineBreaks(decode(QByteArrayView(src.text).first(src.start)));
        const auto offset = q.counter.restart ? out.hits.size() : 0;
        bool first = true;
        while (it.hasNext())
        {
            if (stop.load())
            {
                out.error = "Search cancelled.";
                return out;
            }
            if (out.hits.size() >= hitLimit)
            {
                out.truncated = true;
                return out;
            }
            const auto m = it.next();
            const auto start = m.capturedStart(), finish = m.capturedEnd();
            if (start < pos || finish < start || (start < s.size() && s[start].isLowSurrogate()) ||
                (finish < s.size() && s[finish].isLowSurrogate()))
            {
                out.error = "The pattern split a Unicode character or returned overlapping positions.";
                return out;
            }
            if (first)
            {
                ++out.matchedTabs;
                first = false;
            }
            const auto gap = QStringView(s).sliced(pos, start - pos);
            const auto match = m.capturedView();
            byte += gap.toUtf8().size();
            line += lineBreaks(gap, start < s.size() && s[start] == '\n');
            const auto length = match.toUtf8().size();
            const QString counter = numbered ? q.counter.format(out.hits.size() - offset) : QString{};
            const QString replacement = regex || numbered ? expand(q.replace, regex ? &m : nullptr, out.error,
                                                                   budget, counter, q.mode == Mode::Literal)
                                                          : literal;
            if (!regex && !numbered)
                budget -= literal.size();
            if (budget < 0)
                out.error = "Replacement text is too large. Narrow the search.";
            if (!out.error.isEmpty())
                return out;
            auto left = start, right = finish;
            while (left > 0 && start - left < 24 && s[left - 1] != '\n' && s[left - 1] != '\r')
                --left;
            while (right < s.size() && right - finish < 60 && s[right] != '\n' && s[right] != '\r')
                ++right;
            QString context = s.mid(left, start - left) + "[" + match.left(120).toString() +
                              (match.size() > 120 ? "…" : "") + "]" + s.mid(finish, right - finish);
            out.hits.push_back({tab, line, byte, length, std::move(context), replacement});
            if (match != replacement)
            {
                if (edits.empty())
                    ++out.changedTabs;
                ++out.changes;
                edits.push_back(
                    {static_cast<size_t>(byte), static_cast<size_t>(length), replacement.toStdString()});
            }
            line += lineBreaks(match, finish < s.size() && s[finish] == '\n');
            byte += length;
            pos = finish;
        }
        if (!it.isValid())
        {
            out.error = "The expression could not finish. Simplify the pattern.";
            return out;
        }
        compact(edits, src.text);
    }
    return out;
}

bool Batch::current(const Workspace &ws) const
{
    if (all && targets.size() != ws.count())
        return false;
    int position = 0;
    for (const auto &t : targets)
        if (!t.doc || (all && ordered && ws.document(position++) != t.doc) || ws.indexOf(t.doc) < 0 ||
            t.doc->isBusy() || t.doc->path() != t.path || t.doc->revision() != t.revision)
            return false;
    return true;
}
QString Batch::commit(Workspace &ws, const Result &result, Batch &undo) const
{
    if (!result.error.isEmpty() || result.truncated || result.edits.size() != targets.size() || !current(ws))
        return "The preview is incomplete or tabs changed. Run Find all again.";
    Batch applied;
    applied.all = false;
    for (int i = 0; i < targets.size(); ++i)
    {
        const auto &edits = result.edits.at(i);
        if (edits.empty())
            continue;
        auto *doc = targets[i].doc.data();
        doc->breakTyping();
        if (!doc->applyExternalEdits(edits))
        {
            const bool restored = applied.targets.isEmpty() || applied.reverse(ws);
            return restored ? "Replacement failed. No changes were kept."
                            : "Replacement stopped. Review the changed tabs.";
        }
        applied.targets.append({doc, doc->revision(), targets[i].name, doc->path()});
    }
    if (!applied.targets.isEmpty())
        undo = std::move(applied);
    return {};
}
bool Batch::reverse(Workspace &ws)
{
    if (targets.isEmpty() || !current(ws))
        return false;
    for (const auto &t : targets)
        if (!t.doc->canUndo())
            return false;
    for (auto &t : targets)
        t.doc->undo();
    targets.clear();
    return true;
}
} // namespace jupiteredit::search
