// A desktop monitor. All system readings are local and read-only.

#include <QCommandLineParser>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <sys/prctl.h>
#include <csignal>
#include <QThread>
#include <cstdio>
#include <cstring>

#include <LayerShellQt/Window>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QScreen>
#include <QStandardPaths>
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
#include "desktopbar.h"
#include "metrics.h"
#include "paneldismissal.h"
#include "playback.h"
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

// Only the panel is a singleton. A separately launched normal window is
// independent. The login's private runtime directory scopes the toggle socket.
enum class PanelAction { Open, Dismissed, Failed };
PanelAction togglePanel(QLocalServer &server) {
    const auto display = QFileInfo(qEnvironmentVariable("WAYLAND_DISPLAY", "wayland-0")).fileName();
    const auto path = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
                    + "/omapulse-panel-" + display;
    if (server.listen(path))
        return PanelAction::Open;
    QLocalSocket existing;
    existing.connectToServer(path);
    if (existing.waitForConnected(150))
        return PanelAction::Dismissed;
    // Clean up a stale socket after a crash, never a slow or inaccessible one.
    if (existing.error() == QLocalSocket::ConnectionRefusedError
        && QLocalServer::removeServer(path) && server.listen(path))
        return PanelAction::Open;
    qWarning() << "Cannot create System Monitor panel:" << server.errorString();
    return PanelAction::Failed;
}

void showPanel(QQuickWindow *window, const QString &screenName) {
    auto *screen = QGuiApplication::primaryScreen();
    for (auto *candidate : QGuiApplication::screens()) {
        if (candidate->name() == screenName) {
            screen = candidate;
            break;
        }
    }
    auto *panel = LayerShellQt::Window::get(window);
    panel->setScope("omapulse-dropdown");
    panel->setScreen(screen);
    panel->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop)
                      | LayerShellQt::Window::AnchorLeft);
    panel->setLayer(LayerShellQt::Window::LayerTop);
    // Zero respects the bar's exclusive zone but reserves no desktop space.
    panel->setExclusiveZone(0);
    panel->setMargins(QMargins(10, 10, 0, 0));
    panel->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
    panel->setCloseOnDismissed(true);
    const auto bounds = screen->size();
    const QSize size(qMin(1060, bounds.width() - 20), qMin(840, bounds.height() - 80));
    window->resize(size);
    panel->setDesiredSize(size);
    installPanelDismissal(window);
    window->show();
}

int commandLine(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription("Read-only Linux system monitor");
    parser.addVersionOption();
    parser.addHelpOption();
    parser.addOption({"snapshot", "Print one JSON sample without opening a window."});
    parser.addOption({"bar-style", "Print the active layout, text size and palette as one JSON line."});
    parser.addOption({"bar-sensor", "Stream GPU usage or CPU temperature for the bar.", "gpu|temperature"});
    parser.addOption({"visualizer", "Stream sixteen normalized playback levels for the desktop bar."});
    parser.addOption({"dropdown", "Toggle the desktop panel below the bar, optionally on the specified screen."});
    parser.process(app);
    if (parser.isSet("bar-sensor")) {
        const auto sensor = parser.value("bar-sensor");
        if (sensor != "gpu" && sensor != "temperature")
            parser.showHelp(1);
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        const Metrics metrics;
        QTimer timer;
        auto report = [&] {
            const int value = sensor == "gpu" ? metrics.barGpuLoad() : qRound(metrics.barTemperature());
            if (std::printf("%d\n", value) < 0 || std::fflush(stdout) != 0)
                app.quit();
            // Probe absent sensors occasionally so a device can resume or appear.
            timer.start(value < 0 ? 15000 : 3000);
        };
        QObject::connect(&timer, &QTimer::timeout, &app, report);
        report();
        return app.exec();
    }
    if (parser.isSet("visualizer")) {
        // The shell owns this process. Do not leave a listener behind if its
        // parent vanishes between frames, including during long silent periods.
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        Playback source;
        QObject::connect(&source, &Playback::levelsChanged, &app, [&] {
            const auto frame = QJsonArray::fromVariantList(source.levels());
            const auto data = QJsonDocument(frame).toJson(QJsonDocument::Compact);
            if (std::puts(data.constData()) < 0 || std::fflush(stdout) != 0)
                app.quit();
        });
        source.setEnabled(true);
        return app.exec();
    }
    if (parser.isSet("bar-style")) {
        // The bar shares the app's color and contrast calculations. Supplying
        // the theme directory skips Hyprland's window-rounding query and IPC.
        const auto paths = Appearance::Paths::desktop();
        Theme desktop(paths.current);
        const Appearance appearance(desktop, paths);
        const QJsonObject style{{"layout", appearance.layout()}, {"textSize", appearance.textSize()},
                                {"visualizer", appearance.visualizer()}, {"pattern", appearance.pattern()},
                                {"palette", QJsonObject::fromVariantMap(appearance.palette())}};
        std::puts(QJsonDocument(style).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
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
    if (argc > 1 && (!std::strcmp(argv[1], "--snapshot") || !std::strcmp(argv[1], "--bar-style") ||
                     !std::strcmp(argv[1], "--bar-sensor") || !std::strcmp(argv[1], "--visualizer") ||
                     !std::strcmp(argv[1], "--version") || !std::strcmp(argv[1], "-v") ||
                     !std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h")))
        return commandLine(argc, argv);
    QGuiApplication app(argc, argv);
    const bool dropdown = argc > 1 && !std::strcmp(argv[1], "--dropdown");
    QLocalServer panelToggle;
    if (dropdown) {
        if (!QGuiApplication::platformName().startsWith("wayland")) {
            qWarning("The desktop panel requires Wayland.");
            return 1;
        }
        const auto action = togglePanel(panelToggle);
        if (action != PanelAction::Open)
            return action == PanelAction::Dismissed ? 0 : 1;
    }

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
    DesktopBar desktopBar;
    Backend backend;
    Visibility visibility(backend);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.addImageProvider("pixel", new PixelArt);
    engine.setInitialProperties({{"dropdown", dropdown}});
    engine.rootContext()->setContextProperty("desktopBar", &desktopBar);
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
    if (dropdown) {
        QObject::connect(&panelToggle, &QLocalServer::newConnection, mainWindow, [mainWindow, &panelToggle] {
            while (auto *client = panelToggle.nextPendingConnection())
                client->deleteLater();
            mainWindow->close();
        });
        showPanel(mainWindow, argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString());
    }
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
