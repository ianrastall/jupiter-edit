#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/version.hpp>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>

TEST_CASE("main view model reports version and status")
{
    const jupiteredit::MainViewModel viewModel;
    CHECK(viewModel.version().toStdString() == jupiteredit::version());
    CHECK(viewModel.status() == QStringLiteral("Ready"));
}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    return Catch::Session().run(argc, argv);
}
