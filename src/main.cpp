// A desktop monitor. All system readings are local and read-only.

#include <QCommandLineParser>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <cstdio>
#include <cstring>

#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "appearance.h"
#include "backend.h"
#include "pixelart.h"
#include "theme.h"
#include "translator.h"

namespace {
// A visible tile stays useful while its neighbor has focus. Suspend sampling
// when the compositor stops exposing the window or it has been minimized.
class Visibility : public QObject {
public:
    explicit Visibility(Backend &backend) : m_backend(backend) {}
    bool eventFilter(QObject *object, QEvent *event) override {
        if (event->type() == QEvent::Expose || event->type() == QEvent::WindowStateChange ||
            event->type() == QEvent::Hide || event->type() == QEvent::Show) {
            auto *window = static_cast<QWindow *>(object);
            m_backend.setExposed(window->isExposed() && window->isVisible() &&
                                 window->visibility() != QWindow::Minimized);
        }
        return false;
    }
private:
    Backend &m_backend;
};

int commandLine(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription("Read-only Linux system monitor");
    parser.addVersionOption();
    parser.addHelpOption();
    parser.addOption({"snapshot", "Print one JSON sample without opening a window."});
    parser.process(app);
    if (!parser.isSet("snapshot"))
        parser.showHelp(1);
    auto read = Backend::systemReader();
    read();
    QThread::msleep(350);
    const auto sample = read();
    auto result = QJsonObject::fromVariantMap(sample.metrics);
    result.insert("processCount", int(sample.processes.size()));
    result.insert("temperatures", QJsonValue::fromVariant(sample.sensors));
    result.insert("fans", QJsonValue::fromVariant(sample.fans));
    std::fputs(QJsonDocument(result).toJson().constData(), stdout);
    return result["cpu"].toDouble(-1) >= 0 && result["memoryTotal"].toDouble(-1) > 0 ? 0 : 1;
}
}

int main(int argc, char *argv[]) {
    QCoreApplication::setApplicationName("omapulse");
    QCoreApplication::setApplicationVersion("1.0.0");
    if (argc > 1 && (!std::strcmp(argv[1], "--snapshot") || !std::strcmp(argv[1], "--version") ||
                      !std::strcmp(argv[1], "-v") || !std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h")))
        return commandLine(argc, argv);
    QGuiApplication app(argc, argv);

    // Matches the window to omapulse.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("omapulse");
    app.setWindowIcon(QIcon::fromTheme("omapulse", QIcon(":/omapulse.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Appearance appearance(theme);
    Backend backend;
    Visibility visibility(backend);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.addImageProvider("pixel", new PixelArt);
    engine.rootContext()->setContextProperty("appearance", &appearance);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *mainWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!mainWindow)
        return 1;
    mainWindow->installEventFilter(&visibility);
    backend.setExposed(mainWindow->isExposed());

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
