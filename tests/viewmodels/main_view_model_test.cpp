#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/version.hpp>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>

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
    CHECK(viewModel.windowTitle() == QStringLiteral("Untitled - JupiterEdit"));
    const std::vector<jupiter::core::Edit> typed{{0, 0, "text"}};
    REQUIRE(viewModel.document().applyUserEdits(typed));
    CHECK(viewModel.windowTitle() == QStringLiteral("*Untitled - JupiterEdit"));
    viewModel.document().undo();
    CHECK(viewModel.windowTitle() == QStringLiteral("Untitled - JupiterEdit"));
    CHECK(jupiteredit::MainViewModel::caretText(12, 5) == QStringLiteral("Ln 12, Col 5"));
}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    return Catch::Session().run(argc, argv);
}
