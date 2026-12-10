#include "main_window.hpp"

#include <jupiteredit/main_view_model.hpp>

#include <titania/application.hpp>

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char* argv[])
{
    const titania::AppIdentity identity{
        QStringLiteral("JupiterEdit"),
        QStringLiteral("Titania.JupiterEdit"),
        jupiteredit::MainViewModel::applicationVersion(),
        QStringLiteral("MIT"),
    };
    titania::prepareProcess(identity);
    QApplication app(argc, argv);
    titania::initialize(app, identity);

    QCommandLineParser arguments;
    arguments.addHelpOption();
    arguments.addVersionOption();
    QCommandLineOption smokeTest(QStringLiteral("smoke-test"));
    smokeTest.setFlags(QCommandLineOption::HiddenFromHelp);
    arguments.addOption(smokeTest);
    arguments.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Files to open."), QStringLiteral("[files...]"));
    arguments.process(app);

    jupiteredit::MainViewModel viewModel;
    jupiteredit::ui::MainWindow window(viewModel);
    window.show();
    for (const QString& file : arguments.positionalArguments()) {
        window.openFile(file);
    }
    if (arguments.isSet(smokeTest)) {
        QTimer::singleShot(0, &app, [&] { app.exit(window.smokeTest() ? 0 : 1); });
    }
    return app.exec();
}
