#include "main_window.hpp"

#include <jupiteredit/main_view_model.hpp>

#include <titania/application.hpp>

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QCryptographicHash>

int main(int argc, char *argv[])
{
    const titania::AppIdentity identity{
        QStringLiteral("Jupiter"),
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
    QCommandLineOption toolsCheck(QStringLiteral("check-tools"));
    toolsCheck.setFlags(QCommandLineOption::HiddenFromHelp);
    arguments.addOption(toolsCheck);
    QCommandLineOption sessionCheck(QStringLiteral("check-session"));
    sessionCheck.setFlags(QCommandLineOption::HiddenFromHelp);
    arguments.addOption(sessionCheck);
    QCommandLineOption searchCheck(QStringLiteral("check-search"));
    searchCheck.setFlags(QCommandLineOption::HiddenFromHelp);
    arguments.addOption(searchCheck);
    QCommandLineOption macroCheck(QStringLiteral("check-macros"));
    macroCheck.setFlags(QCommandLineOption::HiddenFromHelp);
    arguments.addOption(macroCheck);
    QCommandLineOption paneCheck(QStringLiteral("check-panes"));
    paneCheck.setFlags(QCommandLineOption::HiddenFromHelp);
    arguments.addOption(paneCheck);
    arguments.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Files to open."),
                                    QStringLiteral("[files...]"));
    arguments.process(app);

    if (arguments.isSet(macroCheck))
        return jupiteredit::ui::MainWindow::checkMacros();
    if (arguments.isSet(paneCheck))
        return jupiteredit::ui::MainWindow::checkPanes();
    if (arguments.isSet(searchCheck))
        return jupiteredit::ui::MainWindow::checkSearch();
    if (arguments.isSet(sessionCheck))
        return jupiteredit::ui::MainWindow::checkSession();
    const bool testing = arguments.isSet(smokeTest) || arguments.isSet(toolsCheck);
    if (!testing)
        titania::importLegacySettings(QStringLiteral("Titania"), QStringLiteral("JupiterEdit"));
    QStringList paths;
    for (const auto &arg : arguments.positionalArguments())
        paths << QFileInfo(arg).absoluteFilePath();
    const auto root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QLockFile owner(root + "/session.lock");
    QLocalServer server;
    if (!testing)
    {
        if (!QDir().mkpath(root))
        {
            QMessageBox::critical(nullptr, "Jupiter", "Could not open the local application data folder.");
            return 1;
        }
        // One writer per profile. Further launches forward files into that window.
        owner.setStaleLockTime(0);
        const auto name = "Titania.Jupiter." +
                          QString::fromLatin1(
                              QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
        if (!owner.tryLock(0))
        {
            QLocalSocket socket;
            socket.connectToServer(name);
            if (socket.waitForConnected(2500))
            {
                const auto request =
                    QJsonDocument(QJsonArray::fromStringList(paths)).toJson(QJsonDocument::Compact) + "\n";
                socket.write(request);
                socket.flush();
                if (socket.waitForReadyRead(5000) && socket.readAll() == "ok")
                    return 0;
            }
            QMessageBox::warning(nullptr, "Jupiter",
                                 "Jupiter is already open or still closing. Try again in a moment.");
            return 1;
        }
        server.setSocketOptions(QLocalServer::UserAccessOption);
        if (!server.listen(name))
        {
            QMessageBox::warning(nullptr, "Jupiter", "Could not start the local session. " + server.errorString());
            return 1;
        }
    }
    jupiteredit::MainViewModel viewModel;
    jupiteredit::ui::MainWindow window(viewModel);
    window.show();
    if (!testing)
    {
        window.startSession(root + "/session", paths);
        QObject::connect(&server, &QLocalServer::newConnection, &window, [&] {
            while (auto *socket = server.nextPendingConnection())
            {
                QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                auto accept = [socket, &window] {
                    if (!socket->canReadLine())
                        return;
                    const auto request = QJsonDocument::fromJson(socket->readLine());
                    if (request.isArray())
                    {
                        QStringList files;
                        for (auto value : request.array())
                            if (value.isString())
                                files << value.toString();
                        socket->write(window.activateSession(files) ? "ok" : "busy");
                        socket->flush();
                    }
                    socket->disconnectFromServer();
                };
                QObject::connect(socket, &QLocalSocket::readyRead, &window, accept);
                accept();
            }
        });
    }
    if (arguments.isSet(toolsCheck))
        QTimer::singleShot(0, &window, &jupiteredit::ui::MainWindow::checkTools);
    if (arguments.isSet(smokeTest))
    {
        QTimer::singleShot(0, &app, [&] { app.exit(window.smokeTest() ? 0 : 1); });
    }
    return app.exec();
}
