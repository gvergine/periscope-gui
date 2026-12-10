// Periscope desktop GUI.
//
// Copyright 2026 Giovanni Vergine
// SPDX-License-Identifier: Apache-2.0
#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QScreen>
#include <QTimer>

#include "MainWindow.h"
#include "pwp/pwp.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Periscope"));
    QApplication::setOrganizationName(QStringLiteral("Periscope"));
    QApplication::setApplicationVersion(QStringLiteral(PERISCOPE_VERSION));
    QIcon icon;
    for (int size : {16, 32, 48, 64, 128, 256})
        icon.addFile(QStringLiteral(":/brand/app-icon-%1.png").arg(size), QSize(size, size));
    QApplication::setWindowIcon(icon);

    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("See which files your QNX processes open, live."));
    cli.addHelpOption();
    cli.addVersionOption();
    QCommandLineOption connectOpt(QStringLiteral("connect"),
        QStringLiteral("Connect to periscoped at <host[:port]> on startup."), QStringLiteral("host[:port]"));
    QCommandLineOption watchOpt(QStringLiteral("watch"),
        QStringLiteral("After connecting, watch processes with this <name>."), QStringLiteral("name"));
    QCommandLineOption screenshotOpt(QStringLiteral("screenshot"),
        QStringLiteral("Save a picture of the window to <file> after <ms> and quit (for docs and tests)."),
        QStringLiteral("file"));
    QCommandLineOption delayOpt(QStringLiteral("screenshot-delay"),
        QStringLiteral("Delay before --screenshot, in <ms>."), QStringLiteral("ms"), QStringLiteral("2000"));
    cli.addOptions({connectOpt, watchOpt, screenshotOpt, delayOpt});
    cli.addPositionalArgument(QStringLiteral("capture"), QStringLiteral("A .pscap file to open."), QStringLiteral("[capture]"));
    cli.process(app);

    MainWindow w;
    w.show();

    if (!cli.positionalArguments().isEmpty())
        w.openCapture(cli.positionalArguments().first());

    if (cli.isSet(connectOpt)) {
        const QString target = cli.value(connectOpt);
        const int colon = target.lastIndexOf(QLatin1Char(':'));
        const QString host = colon > 0 ? target.left(colon) : target;
        const quint16 port = colon > 0 ? quint16(target.mid(colon + 1).toUInt()) : quint16(PWP_DEFAULT_PORT);
        w.connectTo(host, port);
        if (cli.isSet(watchOpt))
            w.watchOnConnect(cli.value(watchOpt));
    }

    if (cli.isSet(screenshotOpt)) {
        const QString file = cli.value(screenshotOpt);
        QTimer::singleShot(cli.value(delayOpt).toInt(), &app, [&w, file] {
            w.selectFirstFailure();
            QApplication::processEvents();
            w.grab().save(file);
            QApplication::quit();
        });
    }
    return app.exec();
}
