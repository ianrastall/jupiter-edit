#include <jupiteredit/tab_search.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
using namespace jupiteredit::search;
const std::atomic_bool go = false;

QByteArray changed(QByteArray bytes, const Result &result)
{
    if (!result.error.isEmpty() || result.edits.isEmpty())
        return {};
    for (const auto &edit : result.edits.first())
        bytes.replace(edit.start, edit.removed, QByteArray::fromStdString(edit.inserted));
    return bytes;
}

TEST_CASE("Tab search uses UTF-8 bytes, original line breaks and whole words")
{
    const QByteArray data = "😀 ÉTÉ\r\nété\rÉtéx\nété";
    auto r = scan({{data}, {"none"}}, {"été", "☀", Mode::Literal, false, true}, go);
    REQUIRE(r.error.isEmpty());
    REQUIRE(r.hits.size() == 3);
    CHECK(r.matchedTabs == 1);
    CHECK(r.changedTabs == 1);
    CHECK(r.hits[0].start == 5);
    CHECK(r.hits[1].line == 2);
    CHECK(r.hits[2].line == 4);
    CHECK(changed(data, r) == "😀 ☀\r\n☀\rÉtéx\n☀");
    r = scan({{data}}, {"été", "été", Mode::Literal, true, true}, go);
    REQUIRE(r.hits.size() == 2);
    CHECK(r.changes == 0);
    r = scan({{"a X X", 2, 3}}, {"X", "Ω"}, go);
    CHECK(changed("a X X", r) == "a Ω X");
    r = scan({{"a.$1."}}, {".", "$1"}, go);
    CHECK(changed("a.$1.", r) == "a$1$1$1");
    r = scan({{"one\r\ntwo"}}, {"one\\r\\ntwo", "a\\tb", Mode::Extended}, go);
    CHECK(changed("one\r\ntwo", r) == "a\tb");
}

TEST_CASE("Regular expressions preview group expansions and zero-width matches")
{
    QByteArray data = "id=007\r\nid=42";
    auto result = scan({{data}}, {R"((?<=id=)(?<n>\d+))", R"($1:\1:${n}:$$)", Mode::Regex}, go);
    REQUIRE(result.error.isEmpty());
    CHECK(changed(data, result) == "id=007:007:007:$\r\nid=42:42:42:$");
    result = scan({{data}}, {"^", "> ", Mode::Regex}, go);
    CHECK(changed(data, result) == "> id=007\r\n> id=42");
    result = scan({{data}}, {R"(\R)", "\\t", Mode::Regex}, go);
    CHECK(changed(data, result) == "id=007\tid=42");
    CHECK_FALSE(scan({{data}}, {"(", "", Mode::Regex}, go).error.isEmpty());
    CHECK_FALSE(scan({{data}}, {"id", "$2", Mode::Regex}, go).error.isEmpty());
    CHECK_FALSE(scan({{data}}, {"", "delete"}, go).error.isEmpty());
    CHECK_FALSE(scan({{data}}, {"x", "y"}, std::atomic_bool(true)).error.isEmpty());
}

TEST_CASE("Open tab replacements are revision checked before changing any tab")
{
    Workspace ws;
    auto *one = ws.current();
    auto *two = ws.newDocument();
    auto append = [](Doc *doc) {
        const jupiter::core::Edit edit{size_t(doc->length()), 0, "xx"};
        REQUIRE(doc->applyExternalEdits({&edit, 1}));
    };
    append(one);
    append(two);
    auto batch = [&] {
        Batch b;
        for (auto *doc : {one, two})
            b.targets.append({doc, doc->revision(), {}, doc->path()});
        return b;
    };
    auto b = batch();
    Batch undo;
    const auto r = scan({{one->text()}, {two->text()}}, {"x", "AB"}, go);
    append(two);
    CHECK_FALSE(b.commit(ws, r, undo).isEmpty());
    CHECK(one->text() == "xx");
    two->undo();
    b = batch();
    ws.move(1, 0);
    REQUIRE(b.commit(ws, r, undo).isEmpty());
    CHECK(one->text() == "ABAB");
    CHECK(two->text() == "ABAB");
    REQUIRE(undo.reverse(ws));
    CHECK(one->text() == "xx");
    CHECK(two->text() == "xx");
    REQUIRE(batch().commit(ws, r, undo).isEmpty());
    append(one);
    CHECK_FALSE(undo.reverse(ws));
    CHECK(two->text() == "ABAB");
    b = batch();
    ws.close(0);
    CHECK_FALSE(b.current(ws));
}

TEST_CASE("Dense matches are compacted and truncated previews cannot apply")
{
    const QByteArray bytes = QByteArray("aX").repeated(10000);
    auto r = scan({{bytes}}, {"X", "xy"}, go);
    REQUIRE(r.hits.size() == 10000);
    CHECK(r.edits.first().size() == 1);
    CHECK(changed(bytes, r) == QByteArray("axy").repeated(10000));
    r = scan({{QByteArray(100001, 'x')}}, {"x", ""}, go);
    CHECK(r.truncated);
    Workspace ws;
    Batch b, undo;
    b.targets.append({ws.current(), ws.current()->revision(), {}, {}});
    CHECK_FALSE(b.commit(ws, r, undo).isEmpty());
}
} // namespace
