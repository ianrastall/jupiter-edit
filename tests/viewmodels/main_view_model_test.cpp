#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/version.hpp>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <jupiteredit/session_store.hpp>

#include <vector>

TEST_CASE("main view model reports version and status")
{
    const jupiteredit::MainViewModel viewModel;
    CHECK(viewModel.version().toStdString() == jupiteredit::version());
    CHECK(viewModel.status() == QStringLiteral("Ready"));
}

TEST_CASE("main view model titles the window after the document")
{
    jupiteredit::MainViewModel viewModel;
    CHECK(viewModel.windowTitle() == QStringLiteral("Untitled - Jupiter"));
    const std::vector<jupiter::core::Edit> typed{{0, 0, "text"}};
    REQUIRE(viewModel.document().applyUserEdits(typed));
    CHECK(viewModel.windowTitle() == QStringLiteral("*Untitled - Jupiter"));
    viewModel.document().undo();
    CHECK(viewModel.windowTitle() == QStringLiteral("Untitled - Jupiter"));
    CHECK(jupiteredit::MainViewModel::caretText(12, 5) == QStringLiteral("Ln 12, Col 5"));
}

TEST_CASE("main view model titles the window after the current tab")
{
    jupiteredit::MainViewModel viewModel;
    jupiter::WorkspaceViewModel &workspace = viewModel.workspace();
    const std::vector<jupiter::core::Edit> typed{{0, 0, "text"}};
    REQUIRE(viewModel.document().applyUserEdits(typed));
    workspace.newDocument();
    CHECK(workspace.count() == 2);
    CHECK(viewModel.windowTitle() == QStringLiteral("Untitled - Jupiter"));
    workspace.setCurrentIndex(0);
    CHECK(viewModel.windowTitle() == QStringLiteral("*Untitled - Jupiter"));
    viewModel.setStatus(QStringLiteral("Replaced 2 matches"));
    CHECK(viewModel.status() == QStringLiteral("Replaced 2 matches"));
}

TEST_CASE("session commits, cleans up old drafts and preserves readable siblings")
{
    using namespace jupiteredit::session;
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const auto folder = temp.filePath("session");
    Snapshot state;
    Tab tab;
    tab.text = QByteArray("Private unsaved draft.").repeated(10000);
    tab.draft = newId();
    tab.dirty = true;
    state.tabs << tab;
    tab.draft = newId();
    tab.text.clear();
    state.tabs << tab;
    tab.draft = newId();
    tab.text = QByteArray(256 * 1024, 'y');
    state.tabs << tab;
    state.active = 2;
    REQUIRE(write(folder, state).isEmpty());
    const auto path = [&](int i) { return folder + "/" + state.tabs[i].draft + ".draft"; };
    QFile draft(path(0));
    REQUIRE(draft.open(QIODevice::ReadOnly));
    CHECK_FALSE(draft.readAll().contains(state.tabs[0].text));
    draft.close();
    auto damaged = state;
    damaged.tabs[0].draft = "../bad";
    CHECK_FALSE(write(folder, damaged).isEmpty());
    auto good = read(folder);
    REQUIRE(good.tabs.size() == 3);
    CHECK(good.tabs[0].text == state.tabs[0].text);
    CHECK(good.tabs[1].dirty);
    CHECK(good.tabs[1].text.isEmpty());
    state.tabs[0].draft = newId();
    REQUIRE(write(folder, state).isEmpty());
    CHECK_FALSE(draft.exists());
    QFile broken(path(2));
    REQUIRE(broken.open(QIODevice::WriteOnly));
    REQUIRE(broken.write("oops") == 4);
    broken.close();
    auto partial = read(folder);
    CHECK_FALSE(partial.warning.isEmpty());
    REQUIRE(partial.tabs.size() == 2);
    CHECK(partial.tabs.front().text == state.tabs.front().text);
    CHECK(partial.active == 1);
    CHECK_FALSE(partial.blocked);
    CHECK(partial.tabs[1].text.isEmpty());
    CHECK(QDir(temp.path()).entryList({"session-unreadable-*"}, QDir::Dirs).size() == 1);
    REQUIRE(write(folder, partial).isEmpty());
    REQUIRE(write(folder, {}).isEmpty());
    CHECK(QDir(folder).entryList({"*.draft"}, QDir::Files).isEmpty());
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // Recent files are kept in the settings of this test program, not of the installed app.
    QCoreApplication::setOrganizationName(QStringLiteral("Titania"));
    QCoreApplication::setApplicationName(QStringLiteral("JupiterTests"));
    return Catch::Session().run(argc, argv);
}
#include <jupiteredit/text_target.hpp>

TEST_CASE("Tools commit one Unicode selection and refuse a stale revision")
{
    using namespace jupiteredit;
    jupiter::WorkspaceViewModel workspace;
    auto *doc = workspace.current();
    const jupiter::core::Edit initial{0, 0, "αße\r\nHello\nXYZ"};
    REQUIRE(doc->applyExternalEdits({&initial, 1}));
    const auto target = TextTarget::capture(doc, {2, 5}, 5);
    REQUIRE(target.input() == "ße");
    REQUIRE(target.commit(workspace, transform(target.input(), "UPPERCASE"), Destination::Replace).isEmpty());
    CHECK(doc->text().toStdString() == "αSSE\r\nHello\nXYZ");
    CHECK_FALSE(target.commit(workspace, "bad", Destination::Replace).isEmpty());
    doc->undo();
    CHECK(doc->text().toStdString() == initial.inserted);
    const auto all = TextTarget::capture(doc, {0, 0}, 0);
    CHECK(all.commit(workspace, all.input().toLower(), Destination::Replace).isEmpty());
    CHECK(doc->text().toStdString() == "αße\r\nhello\nxyz");
    CHECK(all.commit(workspace, "test", Destination::NewTab).isEmpty());
    CHECK(workspace.count() == 2);
    CHECK(workspace.current()->text() == "test");
    CHECK_FALSE(all.commit(workspace, "x", Destination::Insert).isEmpty());
}
TEST_CASE("Text transformations keep a final newline and support UTF-8")
{
    using namespace jupiteredit;
    CHECK(transforms().size() == 24);
    CHECK(transform("b\na\nb\n", "Remove duplicate lines") == "b\na\n");
    CHECK(transform("  a\t\n  b  ", "Trim each line") == "a\nb");
    CHECK(transform("α  β", "Collapse repeated spaces") == "α β");
    CHECK(transform("helloWorld test", "snake_case") == "hello_world_test");
    CHECK(transform("10\n2\n1", "Sort lines A–Z") == "1\n2\n10");
    CHECK(transform("hello. new day!", "Sentence case") == "Hello. New day!");
    CHECK(transform("one\ntwo\n", "Number lines") == "1. one\n2. two\n");
    const QString text = "☺ αß日本語 + %";
    CHECK(transform(transform(text, "URL encode"), "URL decode") == text);
    CHECK(transform(transform(text, "Base64 encode"), "Base64 decode") == text);
    CHECK(transform("invalid %U", "URL decode") == "invalid %U");
}

#include <jupiteredit/folder_search.hpp>
#include <QFile>
#include <QTemporaryDir>
#include <QDir>
TEST_CASE("Folder search filters files and reports actual line numbers")
{
    QTemporaryDir root;
    REQUIRE(root.isValid());
    QFile sample(root.filePath("test.txt"));
    REQUIRE(sample.open(QIODevice::WriteOnly));
    sample.write("hello\r\nAlpha 2\nalpha 13\n");
    sample.close();
    std::atomic_bool cancel = false;
    jupiteredit::FolderQuery q{root.path(), "*.cpp; *.txt", "alpha"};
    auto found = searchFolder(q, cancel);
    REQUIRE(found.hits.size() == 2);
    CHECK(found.hits.first().line == 2);
    q.matchCase = true;
    q.regex = true;
    q.pattern = "alpha [0-9]+";
    REQUIRE(searchFolder(q, cancel).hits.size() == 1);
    q.pattern = "[";
    CHECK_FALSE(searchFolder(q, cancel).error.isEmpty());
}

#include <QDataStream>
#include <windows.h>
#include <dpapi.h>

TEST_CASE("0.5 protected sessions retain drafts when upgraded to version 0.6")
{
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    QByteArray bytes;
    QDataStream old(&bytes, QIODevice::WriteOnly);
    old.setVersion(QDataStream::Qt_6_6);
    old << quint32(0x4a555002) << 2 << 1;
    for (int number : {3, 8}) {
        old << QString() << QString() << QString("Markdown") << QString() << QByteArray()
            << qint64(1) << qint64(4) << qint64(0) << qint64(0) << QList<int>{0} << number << 0 << true;
        old << QByteArray("Draft ") + QByteArray::number(number);
    }
    DATA_BLOB src{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(bytes.data())}, out{};
    REQUIRE(CryptProtectData(&src, L"Jupiter", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out));
    const QByteArray protectedBytes(reinterpret_cast<const char*>(out.pbData),out.cbData);
    LocalFree(out.pbData);
    QFile manifest(folder.filePath("tabs.session"));
    REQUIRE(manifest.open(QIODevice::WriteOnly));
    REQUIRE(manifest.write(protectedBytes)==protectedBytes.size());
    manifest.close();
    using namespace jupiteredit::session;
    auto state=read(folder.path());
    REQUIRE(state.warning.isEmpty());
    REQUIRE(state.tabs.size()==2);
    CHECK(state.active==1);
    CHECK(state.tabs[1].number==8);
    CHECK(state.tabs[0].text=="Draft 3");
    CHECK(state.tabs[1].text=="Draft 8");
    CHECK(state.tabs[1].title.isEmpty());
    state.tabs[1].title="New name";
    state.tabs[1].pinned=true;
    state.tabs[1].color=2;
    REQUIRE(write(folder.path(),state).isEmpty());
    const auto saved=read(folder.path());
    REQUIRE(saved.tabs.size()==2);
    CHECK(saved.tabs[1].text=="Draft 8");
    CHECK(saved.tabs[1].title=="New name");
    CHECK(saved.tabs[1].pinned);
    CHECK(saved.tabs[1].color==2);
}
