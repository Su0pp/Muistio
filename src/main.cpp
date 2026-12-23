#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QUrl>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSurfaceFormat>

#include "markdownhighlighter.h"
#include "markdownrenderer.h"
#include "colorscheme.h"
#include "exporter.h"
#include "spellchecker.h"
#include "texttools.h"
#include "notestore.h"

#include <cstdio>
#include <memory>

// Files to open, from the command line or a file manager's "Open with".
// Relative paths are resolved here, against the directory Muistio was started in.
static QStringList pathsFromArgs(const QStringList &args)
{
    QStringList out;
    bool onlyFiles = false;
    for (int i = 1; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (!onlyFiles && a == QLatin1String("--")) {
            onlyFiles = true;
            continue;
        }
        if (!onlyFiles && a.startsWith(QLatin1Char('-')))
            continue;
        QString p;
        if (a.startsWith(QLatin1String("file:")))
            p = QUrl(a).toLocalFile();
        else if (!a.contains(QLatin1String("://")))
            p = QFileInfo(a).absoluteFilePath();
        if (!p.isEmpty())
            out << QDir::cleanPath(p);
    }
    return out;
}

static QString serverName()
{
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty())
        user = QDir::home().dirName();
    return QStringLiteral("muistio-") + user;
}

int main(int argc, char *argv[])
{
    QStringList args;
    for (int i = 0; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);
    if (args.contains(QLatin1String("--version"))) {
        printf("Muistio %s\n", PROJECT_VERSION_STR);
        return 0;
    }
    if (args.contains(QLatin1String("--help")) || args.contains(QLatin1String("-h"))) {
        printf("Usage: muistio [FILE...]\n\n"
               "Opens Muistio, or the given Markdown files in tabs. If Muistio is\n"
               "already running, the files open in the existing window.\n");
        return 0;
    }

    // One window only: two would autosave over each other's changes.
    // A second launch hands its files to the running Muistio and exits.
    const QStringList toOpen = pathsFromArgs(args);
    {
        QCoreApplication probeApp(argc, argv); // no display needed just to hand files over
        QLocalSocket probe;
        probe.connectToServer(serverName());
        if (probe.waitForConnected(500)) {
            probe.write(toOpen.join(QLatin1Char('\n')).toUtf8() + '\n');
            probe.waitForBytesWritten(1000);
            probe.disconnectFromServer();
            if (probe.state() != QLocalSocket::UnconnectedState)
                probe.waitForDisconnected(1000);
            return 0;
        }
    }

    // Multisampling gives the vector icons and expressive shapes smooth edges.
    QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
    fmt.setSamples(4);
    QSurfaceFormat::setDefaultFormat(fmt);

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("Muistio"));
    QGuiApplication::setOrganizationName(QStringLiteral("Muistio"));
    QGuiApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION_STR));
    QGuiApplication::setDesktopFileName(QStringLiteral("muistio"));
    QGuiApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("muistio")));

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    ColorScheme scheme; // wallpaper colours, shared engine with Kansio and Kuva
    qmlRegisterSingletonInstance("Muistio", 1, 0, "ColorScheme", &scheme);

    NoteStore store;
    qmlRegisterSingletonInstance("Muistio", 1, 0, "NoteStore", &store);
    qmlRegisterSingletonInstance("Muistio", 1, 0, "NoteHistory", store.history());
    TextTools textTools;
    qmlRegisterSingletonInstance("Muistio", 1, 0, "TextTools", &textTools);
    Exporter exporter(&store);
    SpellChecker spell; // before any highlighter, which connects to it
    qmlRegisterSingletonInstance("Muistio", 1, 0, "SpellChecker", &spell);
    qmlRegisterSingletonInstance("Muistio", 1, 0, "Exporter", &exporter);
    qmlRegisterType<MarkdownHighlighter>("Muistio", 1, 0, "MarkdownHighlighter");
    MarkdownRenderer::setStore(&store);
    MarkdownHighlighter::setStore(&store);
    qmlRegisterType<MarkdownRenderer>("Muistio", 1, 0, "MarkdownRenderer");

    // files from this launch open once the window has restored its tabs
    store.requestOpen(toOpen, true);

    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(serverName()); // left behind by a crash
    server.listen(serverName());
    QObject::connect(&server, &QLocalServer::newConnection, &store, [&server, &store] {
        while (QLocalSocket *s = server.nextPendingConnection()) {
            auto buffer = std::make_shared<QByteArray>();
            QObject::connect(s, &QLocalSocket::readyRead, s, [s, buffer] { buffer->append(s->readAll()); });
            QObject::connect(s, &QLocalSocket::disconnected, &store, [s, buffer, &store] {
                buffer->append(s->readAll());
                QStringList paths;
                for (const QString &line : QString::fromUtf8(*buffer).split(QLatin1Char('\n')))
                    if (!line.isEmpty())
                        paths << line;
                store.requestOpen(paths, false); // empty: just bring the window forward
                s->deleteLater();
            });
        }
    });

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;


    return app.exec();
}
