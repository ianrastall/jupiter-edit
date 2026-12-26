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
    b.ordered = true;
    CHECK_FALSE(b.current(ws));
    CHECK_FALSE(b.commit(ws, r, undo).isEmpty());
    b.ordered = false;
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

TEST_CASE("Counters advance per match across tabs and respect selection boundaries")
{
    Query query{"XXX", "part-${counter}/${counter}", Mode::Literal, true, false, {7, 2, 1, 3}};
    const QByteArray data = "♞ XXX and XXX\r\nXXX";
    auto r = scan({{data}, {"skip"}, {"XXX"}}, query, go);
    REQUIRE(r.error.isEmpty());
    REQUIRE(r.hits.size() == 4);
    CHECK(changed(data, r) == "♞ part-007/007 and part-009/009\r\npart-011/011");
    CHECK(r.hits.back().replacement == "part-013/013");
    query.counter.restart = true;
    query.counter.repeat = 2;
    r = scan({{data}, {"XXX"}}, query, go);
    REQUIRE(r.hits.size() == 4);
    CHECK(r.hits[1].replacement == "part-007/007");
    CHECK(r.hits[2].replacement == "part-009/009");
    CHECK(r.hits[3].replacement == "part-007/007");
    query.counter = {-5, -3, 1, 3};
    r = scan({{data, 4, 15}}, query, go);
    CHECK(changed(data, r) == "♞ part--005/-005 and part--008/-008\r\nXXX");
    query.replace = R"(\n$1-$${counter}-${counter})";
    CHECK(changed("XXX", scan({{"XXX"}}, query, go)) == R"(\n$1-${counter}--005)");
    query.mode = Mode::Extended;
    CHECK(changed("XXX", scan({{"XXX"}}, query, go)) == "\n$1-${counter}--005");
    query.counter.repeat = 0;
    CHECK_FALSE(scan({{data}}, query, go).error.isEmpty());
}

TEST_CASE("Regex counters work with groups, empty matches, no-op matches and long Unicode lines")
{
    Query query{R"((?<=<)(?<tag>\w+))", R"(${tag}-$1-${counter})", Mode::Regex, true, false, {15, 1, 1, 3, 16}};
    CHECK(changed("<p> <b>", scan({{"<p> <b>"}}, query, go)) == "<p-p-00F> <b-b-010>");
    query = {"^", "${counter} ", Mode::Regex, true, false, {7, 1, 1, 4, 8, true}};
    CHECK(changed("a\nb", scan({{"a\nb"}}, query, go)) == "   7 a\n  10 b");
    query = {"[01]", "${counter}", Mode::Regex, true, false, {1, 1, 1, 0, 2}};
    auto r = scan({{"10"}}, query, go);
    CHECK(changed("10", r) == "110");
    CHECK(r.changes == 1);
    const QByteArray line = QByteArray("🌑é").repeated(180000);
    const auto text = line + "#\r\n#\n#\r#";
    r = scan({{text}}, {"#", "${counter}"}, go);
    CHECK(changed(text, r) == line + "1\r\n2\n3\r4");
    REQUIRE(r.hits.size() == 4);
    CHECK(r.hits.back().line == 4);
    query = {"x", "${counter}", Mode::Literal, true, false, {2000000000, 2000000000}};
    CHECK(changed("xxx", scan({{"xxx"}}, query, go)) == "200000000040000000006000000000");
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
