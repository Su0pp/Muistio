#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSurfaceFormat>

#include "markdownhighlighter.h"
#include "markdownrenderer.h"
#include "notestore.h"

int main(int argc, char *argv[])
{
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

    NoteStore store;
    qmlRegisterSingletonInstance("Muistio", 1, 0, "NoteStore", &store);
    qmlRegisterType<MarkdownHighlighter>("Muistio", 1, 0, "MarkdownHighlighter");
    MarkdownRenderer::setStore(&store);
    qmlRegisterType<MarkdownRenderer>("Muistio", 1, 0, "MarkdownRenderer");

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;


    return app.exec();
}
