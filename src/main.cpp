#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QUrl>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QSurfaceFormat>

#include "markdownhighlighter.h"
#include "markdownrenderer.h"
#include "colorscheme.h"
#include "exporter.h"
#include "graphlayout.h"
#include "keymap.h"
#include "overlaymodel.h"
#include "spellchecker.h"
#include "texttools.h"
#include "notestore.h"

#include <cstdio>
#include <memory>

// What to open, from the command line or a file manager's "Open with".
// Relative paths are resolved here, against the directory Muistio was started in.
// Files become absolute paths; --today and --new become "today:" and
// "new:<title>\t<template>", which can't be mistaken for one. --add becomes
// "add:<note>\t<text>", one for each line, and --capture "capture:".
static bool requestsFromArgs(const QStringList &args, QStringList *out)
{
    bool onlyFiles = false;
    QString templateName, addTo;
    QStringList added;
    bool adding = false;
    int newAt = -1;
    const auto clean = [](const QString &s) { return s.simplified(); }; // one line, no tabs
    for (int i = 1; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (!onlyFiles && a.startsWith(QLatin1Char('-'))) {
            const QString name = a.section(QLatin1Char('='), 0, 0);
            const bool hasValue = a.contains(QLatin1Char('='));
            QString value = a.section(QLatin1Char('='), 1);
            const auto takeNext = [&] {
                if (!hasValue && i + 1 < args.size() && !args.at(i + 1).startsWith(QLatin1Char('-')))
                    value = args.at(++i);
            };
            if (a == QLatin1String("--")) {
                onlyFiles = true;
            } else if (a == QLatin1String("--today")) {
                *out << QStringLiteral("today:");
            } else if (name == QLatin1String("--new")) {
                takeNext();
                newAt = int(out->size());
                *out << QStringLiteral("new:") + clean(value);
            } else if (a == QLatin1String("--capture")) {
                *out << QStringLiteral("capture:");
            } else if (name == QLatin1String("--add")) {
                adding = true;
                if (!hasValue && i + 1 < args.size())
                    value = args.at(++i); // whatever it starts with: "- a list item"
                if (value == QLatin1String("-")) {
                    QFile in;
                    if (in.open(stdin, QIODevice::ReadOnly))
                        value = QString::fromUtf8(in.readAll());
                }
                const QStringList lines = value.split(QLatin1Char('\n'));
                for (const QString &l : lines)
                    if (!l.trimmed().isEmpty())
                        added << l.trimmed().replace(QLatin1Char('\t'), QLatin1Char(' '));
            } else if (name == QLatin1String("--to")) {
                takeNext();
                addTo = clean(value);
                if (addTo.isEmpty()) {
                    fprintf(stderr, "muistio: --to needs the name of a note\n");
                    return false;
                }
            } else if (name == QLatin1String("--template")) {
                takeNext();
                templateName = clean(value);
                if (templateName.isEmpty()) {
                    fprintf(stderr, "muistio: --template needs the name of a template\n");
                    return false;
                }
            } else if (a.startsWith(QLatin1String("--"))) {
                fprintf(stderr, "muistio: ignoring unknown option %s (see muistio --help)\n", qPrintable(a));
            }
            continue;
        }
        QString p;
        if (a.startsWith(QLatin1String("file:")))
            p = QUrl(a).toLocalFile();
        else if (!a.contains(QLatin1String("://")))
            p = QFileInfo(a).absoluteFilePath();
        if (!p.isEmpty())
            *out << QDir::cleanPath(p);
    }
    if (adding && added.isEmpty()) {
        fprintf(stderr, "muistio: --add needs some text, for example --add \"buy milk\"\n");
        return false;
    }
    if (!adding && !addTo.isEmpty())
        fprintf(stderr, "muistio: --to only works together with --add\n");
    if (!templateName.isEmpty()) {
        if (newAt < 0) { // --template on its own means a new note too
            newAt = int(out->size());
            *out << QStringLiteral("new:");
        }
        (*out)[newAt] += QLatin1Char('\t') + templateName;
    }
    // last, so that the places in the list above still hold
    for (const QString &l : std::as_const(added))
        *out << QStringLiteral("add:") + addTo + QLatin1Char('\t') + l;
    return true;
}

// takes the "add:" requests out of a list: {note, text} with a line for each
static QPair<QString, QString> takeAdded(QStringList *requests)
{
    QString to;
    QStringList text;
    for (int i = 0; i < requests->size();) {
        const QString r = requests->at(i);
        if (!r.startsWith(QLatin1String("add:"))) {
            ++i;
            continue;
        }
        to = r.mid(4).section(QLatin1Char('\t'), 0, 0);
        text << r.section(QLatin1Char('\t'), 1);
        requests->removeAt(i);
    }
    return {to, text.join(QLatin1Char('\n'))};
}

static int reportAdded(const QVariantMap &done)
{
    if (!done.value(QStringLiteral("ok")).toBool()) {
        fprintf(stderr, "muistio: couldn't add that\n");
        return 1;
    }
    printf("Added to %s\n", qPrintable(done.value(QStringLiteral("name")).toString()));
    return 0;
}

static QString serverName()
{
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty())
        user = QDir::home().dirName();
    return QStringLiteral("muistio-") + user;
}

// Qt keeps the compiled interface in the cache folder and goes by file dates to
// see whether it's still right. In the Nix store every file has the same date,
// so after an update the old interface would stay: start over when the program
// is another one than last time.
static void dropStaleQmlCache()
{
    const QFileInfo program(QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath());
    if (program.lastModified().toSecsSinceEpoch() > 1)
        return; // a real date
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QFile made(cache + QStringLiteral("/qmlcache-program"));
    const QByteArray now = program.filePath().toUtf8();
    if (made.open(QIODevice::ReadOnly) && made.readAll() == now)
        return;
    made.close();
    QDir(cache + QStringLiteral("/qmlcache")).removeRecursively();
    QDir().mkpath(cache);
    if (made.open(QIODevice::WriteOnly | QIODevice::Truncate))
        made.write(now);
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
        printf("Usage: muistio [OPTIONS] [FILE...]\n\n"
               "Opens Muistio, or the given Markdown files in tabs. If Muistio is\n"
               "already running, everything opens in the existing window.\n\n"
               "  --today             open today's daily note, creating it if needed\n"
               "  --new [TITLE]       start a new note, or open the one with that title\n"
               "  --template NAME     start the new note from a template\n"
               "  --add TEXT          add a line to today's note without opening the window\n"
               "                      (\"-\" reads it from standard input)\n"
               "  --to NOTE           add it to this note instead\n"
               "  --capture           a small window to write one line in\n"
               "  --version           print the version\n"
               "  -h, --help          print this help\n");
        return 0;
    }

    // One window only: two would autosave over each other's changes.
    // A second launch hands its files to the running Muistio and exits.
    QStringList toOpen;
    if (!requestsFromArgs(args, &toOpen))
        return 2;
    const auto [addTo, addText] = takeAdded(&toOpen);
    // Adds it through the running Muistio, which has the notes open; empty if there's none.
    const auto addThere = [](const QString &text, const QString &to) -> QVariantMap {
        QLocalSocket s;
        s.connectToServer(serverName());
        if (!s.waitForConnected(500))
            return {};
        QByteArray out;
        const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &l : lines)
            out += "add:" + to.toUtf8() + '\t' + l.toUtf8() + '\n';
        s.write(out + "added?\n");
        s.waitForBytesWritten(1000);
        QByteArray reply;
        while (!reply.contains('\n') && s.waitForReadyRead(3000))
            reply += s.readAll();
        const QString r = QString::fromUtf8(reply).trimmed();
        return {{"ok", r.startsWith(QLatin1String("ok:"))}, {"name", r.mid(3)}};
    };
    const bool onlyCapture = toOpen == QStringList{QStringLiteral("capture:")} && addText.isEmpty();
    QCoreApplication::setApplicationName(QStringLiteral("Muistio"));
    QCoreApplication::setOrganizationName(QStringLiteral("Muistio"));
    {
        QCoreApplication probeApp(argc, argv); // no display needed just to hand files over
        if (!addText.isEmpty()) {
            QVariantMap done = addThere(addText, addTo);
            if (done.isEmpty()) {
                NoteStore store;
                QObject::connect(&store, &NoteStore::errorOccurred, &store,
                                 [](const QString &e) { fprintf(stderr, "muistio: %s\n", qPrintable(e)); });
                done = store.capture(addText, addTo);
            }
            const int status = reportAdded(done);
            if (toOpen.isEmpty() || status != 0)
                return status;
        }
        QLocalSocket probe;
        probe.connectToServer(serverName());
        if (probe.waitForConnected(500)) {
            // the launcher's permission to take focus, which the open window needs on Wayland
            const QByteArray token = qgetenv("XDG_ACTIVATION_TOKEN");
            if (!token.isEmpty())
                probe.write("token:" + token + '\n');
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

    dropStaleQmlCache();
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    ColorScheme scheme; // wallpaper colours, shared engine with Kansio and Kuva
    qmlRegisterSingletonInstance("Muistio", 1, 0, "ColorScheme", &scheme);

    NoteStore store;
    qmlRegisterSingletonInstance("Muistio", 1, 0, "NoteStore", &store);
    qmlRegisterSingletonInstance("Muistio", 1, 0, "NoteHistory", store.history());
    Keymap keymap;
    qmlRegisterSingletonInstance("Muistio", 1, 0, "Keymap", &keymap);
    TextTools textTools;
    qmlRegisterSingletonInstance("Muistio", 1, 0, "TextTools", &textTools);
    Exporter exporter(&store);
    SpellChecker spell; // before any highlighter, which connects to it
    qmlRegisterSingletonInstance("Muistio", 1, 0, "SpellChecker", &spell);
    qmlRegisterSingletonInstance("Muistio", 1, 0, "Exporter", &exporter);
    qmlRegisterType<GraphLayout>("Muistio", 1, 0, "GraphLayout");
    qmlRegisterType<OverlayModel>("Muistio", 1, 0, "OverlayModel");
    qmlRegisterType<MarkdownHighlighter>("Muistio", 1, 0, "MarkdownHighlighter");
    MarkdownRenderer::setStore(&store);
    MarkdownHighlighter::setStore(&store);
    qmlRegisterType<MarkdownRenderer>("Muistio", 1, 0, "MarkdownRenderer");

    if (onlyCapture) { // just the small window, and gone again after it
        store.captureElsewhere = addThere;
        QQmlApplicationEngine engine;
        engine.load(QUrl(QStringLiteral("qrc:/qml/CaptureApp.qml")));
        return engine.rootObjects().isEmpty() ? -1 : app.exec();
    }

    // files from this launch open once the window has restored its tabs
    store.requestOpen(toOpen, true);

    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(serverName()); // left behind by a crash
    server.listen(serverName());
    QObject::connect(&server, &QLocalServer::newConnection, &store, [&server, &store] {
        while (QLocalSocket *s = server.nextPendingConnection()) {
            auto buffer = std::make_shared<QByteArray>();
            const auto received = [s, buffer, &store] {
                buffer->append(s->readAll());
                // adding a line is answered straight away, and doesn't touch the window
                const int asked = int(buffer->indexOf("added?\n"));
                if (asked < 0)
                    return;
                QStringList lines = QString::fromUtf8(buffer->left(asked)).split(QLatin1Char('\n'));
                const auto [to, text] = takeAdded(&lines);
                buffer->clear();
                const QVariantMap done = store.capture(text, to);
                s->setProperty("added", true);
                s->write(done.value(QStringLiteral("ok")).toBool()
                             ? "ok:" + done.value(QStringLiteral("name")).toString().toUtf8() + '\n' : QByteArray("failed\n"));
                s->flush();
            };
            QObject::connect(s, &QLocalSocket::readyRead, &store, received);
            if (s->bytesAvailable() > 0) // it can be here already
                received();
            QObject::connect(s, &QLocalSocket::disconnected, &store, [s, buffer, &store] {
                buffer->append(s->readAll());
                QStringList paths;
                for (const QString &line : QString::fromUtf8(*buffer).split(QLatin1Char('\n')))
                    if (line.startsWith(QLatin1String("token:")))
                        qputenv("XDG_ACTIVATION_TOKEN", line.mid(6).toUtf8());
                    else if (!line.isEmpty())
                        paths << line;
                if (!s->property("added").toBool() || !paths.isEmpty())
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
