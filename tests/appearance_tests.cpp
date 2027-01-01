#include "appearance.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

namespace {

const QByteArray dark = "background = #111111\nforeground = #ffffff\naccent = #cceeff\n";
const QByteArray light = "background = #eeeeee\nforeground = #171717\naccent = #222244\n";

Appearance::Paths pathsIn(const QTemporaryDir &dir) {
    return {dir.filePath("stock"), dir.filePath("config"), dir.filePath("current"), dir.filePath("prefs/settings.json")};
}

// Replace files the same way the desktop does. A watcher attached to the old
// inode alone will see the first replacement and silently miss the second.
bool replace(const QString &path, const QByteArray &contents) {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    return QDir().mkpath(QFileInfo(path).path()) && file.open(QIODevice::WriteOnly)
           && file.write(contents) == contents.size() && file.commit();
}

QByteArray contents(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QColor background(const Appearance &look) {
    return look.palette().value("bg").value<QColor>();
}

double luminance(const QColor &color) {
    auto linear = [](int channel) {
        const double x = channel / 255.;
        return x <= .04045 ? x / 12.92 : std::pow((x + .055) / 1.055, 2.4);
    };
    return .2126 * linear(color.red()) + .7152 * linear(color.green()) + .0722 * linear(color.blue());
}

} // namespace

class AppearanceTests : public QObject {
    Q_OBJECT

private slots:
    void barStyleWithoutDisplay() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        const Appearance::Paths paths{home.filePath("stock"), home.filePath(".config/omarchy"),
                                      home.filePath(".local/state/omarchy/current"),
                                      home.filePath("custom/omapulse/settings.json")};
        QVERIFY(replace(paths.current + "/theme/colors.toml", dark));
        QVERIFY(replace(paths.config + "/shell.toml", "[font]\nbase-size = 13\n"));
        QVERIFY(replace(paths.installation + "/themes/day/colors.toml", light));
        QVERIFY(replace(paths.config + "/themes/day/colors.toml", "background = #fcfcfc\n"));
        Theme desktop(paths.current);
        Appearance look(desktop, paths);

        QProcessEnvironment env;
        env.insert("HOME", home.path());
        env.insert("XDG_CONFIG_HOME", home.filePath("custom"));
        env.insert("OMARCHY_PATH", paths.installation);
        env.insert("QT_QPA_PLATFORM", "invalid"); // Fail if a GUI is ever required.
        for (int layout = 0; layout < 3; ++layout) {
            look.setLayout(layout);
            look.setVisualizer(layout != 1);
            look.setPattern(layout * 2);
            look.setSelected(layout == 1 ? "day" : "");
            look.adjustText(1);
            QVERIFY(!look.saveFailed());
            const auto saved = contents(paths.settings);
            QProcess command;
            command.setProcessEnvironment(env);
            command.start(QCoreApplication::applicationDirPath() + "/omapulse", {"--bar-style"});
            QVERIFY2(command.waitForFinished(5000), qPrintable(command.errorString()));
            QCOMPARE(command.exitStatus(), QProcess::NormalExit);
            QCOMPARE(command.exitCode(), 0);
            const auto line = command.readAllStandardOutput();
            QCOMPARE(line.count('\n'), 1);
            QVERIFY(line.endsWith('\n'));
            const auto style = QJsonDocument::fromJson(line).object();
            QCOMPARE(style.value("layout").toInt(-1), layout);
            QCOMPARE(style.value("visualizer"), QJsonValue(layout != 1));
            QCOMPARE(style.value("pattern").toInt(-1), layout * 2);
            QCOMPARE(style.value("textSize").toInt(), 18 + layout);
            const auto palette = style.value("palette").toObject();
            QCOMPARE(palette.value("bg").toString(), layout == 1 ? "#fcfcfc" : "#111111");
            const auto expected = look.palette();
            QCOMPARE(palette.size(), expected.size());
            for (auto it = expected.cbegin(); it != expected.cend(); ++it) {
                if (it.key() == "light")
                    QCOMPARE(palette.value(it.key()), QJsonValue(it.value().toBool()));
                else
                    QCOMPARE(palette.value(it.key()).toString(), it.value().value<QColor>().name());
            }
            QCOMPARE(contents(paths.settings), saved);
        }
    }

    void followsDesktopAcrossAtomicUpdates() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        const auto current = paths.current + "/theme/colors.toml";
        const auto name = paths.current + "/theme.name";
        QVERIFY(replace(current, dark));
        QVERIFY(replace(name, "winter-sky\n"));
        Theme desktop(paths.current);
        Appearance look(desktop, paths);
        QVERIFY(look.selected().isEmpty());
        QCOMPARE(look.name(), "Winter Sky");
        QCOMPARE(background(look), QColor("#111111"));
        QSignalSpy changed(&look, &Appearance::changed);

        QVERIFY(replace(current, light));
        QVERIFY(replace(name, "summer-day\n"));
        QTRY_COMPARE(background(look), QColor("#eeeeee"));
        QTRY_COMPARE(look.name(), "Summer Day");
        QVERIFY(look.palette().value("light").toBool());
        QVERIFY(!changed.isEmpty());
        QVERIFY(replace(current, dark));
        QTRY_COMPARE(background(look), QColor("#111111"));
        QVERIFY(!look.palette().value("light").toBool());
        QVERIFY(!QFileInfo::exists(paths.settings));
    }

    void discoversChoicesOnFirstRead() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        QVERIFY(replace(paths.current + "/theme/colors.toml", dark));
        QVERIFY(replace(paths.installation + "/themes/day/colors.toml", light));
        Theme desktop(paths.current);
        for (const auto &pin : {QString(), QString("day")}) {
            QVERIFY(replace(paths.settings, QJsonDocument(QJsonObject{{"theme", pin}}).toJson()));
            Appearance look(desktop, paths);
            QCOMPARE(look.selected(), pin);
            QCOMPARE(background(look), pin.isEmpty() ? desktop.background() : QColor("#eeeeee"));
            // No event loop turn for the file watcher. The first picker read
            // should see a theme that didn't exist at palette query time.
            const auto extra = paths.config + "/themes/night/colors.toml";
            QVERIFY(replace(extra, dark));
            QCOMPARE(look.choices().size(), 2);
            QVERIFY(QFile::remove(extra));
        }
        // Direct pin resolution must stay inside a single theme directory.
        QVERIFY(replace(paths.config + "/private/colors.toml", light));
        QVERIFY(replace(paths.settings, R"({"theme":"../private"})"));
        Appearance invalid(desktop, paths);
        QVERIFY(invalid.selected().isEmpty());
        QCOMPARE(background(invalid), desktop.background());
    }

    void themeDiscoveryAndPinnedOverlays() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        const QString stock = paths.installation + "/themes/";
        const QString user = paths.config + "/themes/";
        const QString overlay = user + "quiet-day/colors.toml";
        const QString palette = stock + "quiet-day/colors.toml";
        const QString current = paths.current + "/theme/colors.toml";
        QVERIFY(replace(current, dark));
        QVERIFY(replace(palette, light));
        QVERIFY(replace(overlay, "background = #fafafa\n"));
        QVERIFY(replace(user + "evening/colors.toml", dark));
        QVERIFY(replace(user + "incomplete/colors.toml", "accent = #ff0000\n"));
        QVERIFY(replace(stock + "broken/colors.toml", "background = #garbage\nforeground = #777777\n"));
        QVERIFY(replace(stock + "other-device/colors.toml", dark));
        QVERIFY(replace(stock + "other-device/hardware", "test,unsupported-device\n"));
        Theme desktop(paths.current);
        Appearance look(desktop, paths);
        QCOMPARE(look.choices().size(), 2);
        QCOMPARE(look.choices().first().toMap().value("id").toString(), "evening");
        const auto choice = look.choices().last().toMap();
        QCOMPARE(choice.value("id").toString(), "quiet-day");
        QCOMPARE(choice.value("name").toString(), "Quiet Day");
        const QVariantList swatches{QColor("#fafafa"), QColor("#222244"), QColor("#171717"), QColor("#171717")};
        QCOMPARE(choice.value("swatches").toList(), swatches);
        look.setSelected("quiet-day");
        QCOMPARE(background(look), QColor("#fafafa"));
        QCOMPARE(look.name(), "Quiet Day");
        QVERIFY(replace(current, "background = #222222\nforeground = #ffffff\n"));
        QTRY_COMPARE(desktop.background(), QColor("#222222"));
        QCOMPARE(background(look), QColor("#fafafa"));

        QSignalSpy choices(&look, &Appearance::choicesChanged);
        QVERIFY(replace(overlay, "background = #ffffee\n"));
        QTRY_COMPARE(background(look), QColor("#ffffee"));
        QVERIFY(!choices.isEmpty());
        QVERIFY(QFile::remove(overlay));
        QTRY_COMPARE(background(look), QColor("#eeeeee"));
        QCOMPARE(look.selected(), "quiet-day");

        // Removing the last source of a pin must restore the live desktop.
        QVERIFY(QFile::remove(palette));
        QTRY_VERIFY(look.selected().isEmpty());
        QCOMPARE(background(look), QColor("#222222"));
        QVERIFY(replace(current, dark));
        QTRY_COMPARE(background(look), QColor("#111111"));
        QVERIFY(replace(user + "new-theme/colors.toml", light));
        QTRY_COMPARE(look.choices().size(), 2);
    }

    void settingsPersistAtomicallyAndIndependently() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        const auto current = paths.current + "/theme/colors.toml";
        const auto stock = paths.installation + "/themes/quiet-day/colors.toml";
        QVERIFY(replace(current, dark));
        QVERIFY(replace(stock, light));
        Theme desktop(paths.current);
        {
            Appearance look(desktop, paths);
            QSignalSpy changes(&look, &Appearance::changed);
            look.setSelected("unknown");
            look.setLayout(-1);
            look.setLayout(3);
            look.setLayout(1);
            QVERIFY(changes.isEmpty());
            QVERIFY(!QFileInfo::exists(paths.settings));

            look.setSelected("quiet-day");
            QFile previous(paths.settings);
            QVERIFY(previous.open(QIODevice::ReadOnly));
            look.setLayout(2);
            look.adjustText(1);
            QVERIFY(!look.saveFailed());
            // A reader that opened the previous version still sees a complete
            // original document, even after two new versions were committed.
            const auto old = QJsonDocument::fromJson(previous.readAll()).object();
            QCOMPARE(old.value("layout").toInt(-1), 1);
            QCOMPARE(old.value("textDelta").toInt(-1), 0);
            const auto saved = QJsonDocument::fromJson(contents(paths.settings)).object();
            QCOMPARE(saved.value("theme").toString(), "quiet-day");
            QCOMPARE(saved.value("layout").toInt(), 2);
            QCOMPARE(saved.value("textDelta").toInt(), 1);
        }

        Appearance restored(desktop, paths);
        QCOMPARE(restored.layout(), 2);
        QCOMPARE(restored.textSize(), 17);
        QCOMPARE(restored.selected(), "quiet-day");
        QCOMPARE(background(restored), QColor("#eeeeee"));
        restored.setSelected({});
        QCOMPARE(background(restored), desktop.background());
        Appearance unpinned(desktop, paths);
        QVERIFY(unpinned.selected().isEmpty());
        QCOMPARE(contents(current), dark);
        QCOMPARE(contents(stock), light);
    }

    void tracksShellSizeAndLocalOffset() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        QVERIFY(QDir().mkpath(paths.current + "/theme"));
        QVERIFY(QDir().mkpath(paths.config));
        const auto themeShell = paths.current + "/theme/shell.toml";
        const auto userShell = paths.config + "/shell.toml";
        Theme desktop(paths.current);
        Appearance look(desktop, paths);
        QCOMPARE(look.textSize(), 16);
        QVERIFY(replace(themeShell, "[font]\nbase-size = 16\n"));
        QTRY_COMPARE(look.textSize(), 20);
        QVERIFY(replace(userShell, "[ignored]\nbase-size = 19\n[font]\nbase-size = 14 # user\n"));
        QTRY_COMPARE(look.textSize(), 18);
        look.adjustText(1);
        QCOMPARE(look.textSize(), 19);
        QVERIFY(replace(userShell, "[font]\nbase-size = 13\n"));
        QTRY_COMPARE(look.textSize(), 18);
        QVERIFY(QFile::remove(userShell));
        QTRY_COMPARE(look.textSize(), 21);
        look.adjustText(50);
        QCOMPARE(look.textSize(), 21);
        look.adjustText(-50);
        QCOMPARE(look.textSize(), 13);
        look.adjustText(0);
        QCOMPARE(look.textSize(), 20);
        QVERIFY(replace(themeShell, "[font]\nbase-size = bad\n"));
        QTRY_COMPARE(look.textSize(), 16);
    }

    void settingsFailureRecoveryAndPreviewIsolation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        const auto blocked = QFileInfo(paths.settings).path();
        QVERIFY(replace(blocked, "occupied"));
        Theme desktop(paths.current);
        Appearance look(desktop, paths);
        look.setLayout(0);
        QVERIFY(look.saveFailed());
        QCOMPARE(look.layout(), 0);
        QCOMPARE(contents(blocked), "occupied");
        QVERIFY(QFile::remove(blocked));
        look.adjustText(1);
        QVERIFY(!look.saveFailed());
        const auto before = contents(paths.settings);
        QVERIFY(!before.isEmpty());
        auto previewPaths = paths;
        previewPaths.settings.clear();
        Appearance preview(desktop, previewPaths);
        QCOMPARE(preview.textSize(), 16);
        preview.setLayout(2);
        preview.adjustText(3);
        QVERIFY(!preview.saveFailed());
        QCOMPARE(contents(paths.settings), before);
        Appearance restored(desktop, paths);
        QCOMPARE(restored.layout(), 0);
        QCOMPARE(restored.textSize(), 17);
    }

    void malformedSettingsAndMissingColors() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        Theme desktop(paths.current);
        for (const QByteArray &bad : {QByteArray("{"), QByteArray("[]"),
                                      QByteArray("{\"theme\":\"missing\",\"layout\":9,\"textDelta\":\"large\"}")}) {
            QVERIFY(replace(paths.settings, bad));
            Appearance look(desktop, paths);
            QCOMPARE(look.layout(), 1);
            QCOMPARE(look.textSize(), 16);
            QVERIFY(look.selected().isEmpty());
            QVERIFY(look.choices().isEmpty());
            QCOMPARE(background(look), desktop.background());
            QCOMPARE(contents(paths.settings), bad);
        }
        QVERIFY(replace(paths.settings, "{\"textDelta\":999}"));
        Appearance oversized(desktop, paths);
        QCOMPARE(oversized.textSize(), 21);
        const QVariantMap invalid{{"background", QColor()}, {"accent", "not-a-color"}};
        QCOMPARE(Appearance::readableColors(invalid, 0), Appearance::readableColors({}, 0));
    }

    void menuFontAndOptionalLogo() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        Theme desktop(paths.current);
        const auto old = qgetenv("OMARCHY_MENU_FONT");
        const auto restore = qScopeGuard([&] {
            if (old.isNull())
                qunsetenv("OMARCHY_MENU_FONT");
            else
                qputenv("OMARCHY_MENU_FONT", old);
        });
        QVERIFY(qputenv("OMARCHY_MENU_FONT", "  "));
        Appearance defaults(desktop, paths);
        QCOMPARE(defaults.menuFont(), "monospace");
        QVERIFY(qputenv("OMARCHY_MENU_FONT", "  Test Font  "));
        Appearance custom(desktop, paths);
        QCOMPARE(custom.menuFont(), "Test Font");
    }

    void semanticColorsFollowTheme() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto paths = pathsIn(dir);
        // Semantic names need not denote literal reds and yellows. The
        // shell's normal roles take precedence over the bright variants.
        QVERIFY(replace(paths.current + "/theme/colors.toml",
                        "color0 = #101010\ncolor7 = #eeeeee\ncolor4 = #cceeff\n"
                        "color1 = #50f872\ncolor3 = #50f7d4\ncolor9 = #ffaa99\ncolor11 = #ffeeaa\n"));
        Theme desktop(paths.current);
        Appearance look(desktop, paths);
        QCOMPARE(desktop.accent(), QColor("#cceeff"));
        for (int layout = 0; layout < 3; ++layout) {
            look.setLayout(layout);
            const auto palette = look.palette();
            QCOMPARE(palette.value("critical").value<QColor>(), QColor("#50f872"));
            QCOMPARE(palette.value("warning").value<QColor>(), QColor("#50f7d4"));
        }
        const QVariantMap partial{{"background", QColor("#ffffff")}, {"foreground", QColor("#111111")},
                                  {"bright_red", QColor("#303030")}, {"orange", QColor("#555555")}};
        const auto palette = Appearance::readableColors(partial, 0);
        QCOMPARE(palette.value("critical").value<QColor>(), QColor("#303030"));
        QCOMPARE(palette.value("warning").value<QColor>(), QColor("#555555"));
        QCOMPARE(palette.value("accent").value<QColor>(), QColor("#111111"));
        QCOMPARE(Appearance::readableColors({}, 0).value("bg").value<QColor>(), Theme::fallbackColor("background"));
    }

    void contrast_data() {
        QTest::addColumn<QVariantMap>("palette");
        QTest::addColumn<int>("layout");
        for (const QColor bg : {QColor("#101010"), QColor("#f8f8f8")}) {
            const QVariantMap colors{{"background", bg}, {"foreground", bg}, {"accent", bg}};
            for (int mode = 0; mode < 3; ++mode) {
                const auto result = Appearance::readableColors(colors, mode);
                QCOMPARE(result.value("bg").value<QColor>(), bg);
                QTest::addRow("monochrome-%s-%d", qPrintable(bg.name()), mode) << result << mode;
            }
        }
        if (qEnvironmentVariable("OMAPULSE_CHECK_INSTALLED_THEMES") != "1")
            return;

        // Read only the installed choices. A private current directory and
        // empty settings path isolate both the live desktop and preferences.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto paths = Appearance::Paths::desktop();
        paths.current = dir.path();
        paths.settings.clear();
        Theme desktop(paths.current);
        Appearance look(desktop, paths);
        const auto choices = look.choices();
        QVERIFY(!choices.isEmpty());
        qInfo() << "Checking" << choices.size() << "installed themes in three layouts";
        for (const auto &choice : choices) {
            const QString id = choice.toMap().value("id").toString();
            look.setSelected(id);
            QCOMPARE(look.selected(), id);
            for (int mode = 0; mode < 3; ++mode) {
                look.setLayout(mode);
                QTest::addRow("%s-%d", qPrintable(id), mode) << look.palette() << mode;
            }
        }
    }

    void contrast() {
        QFETCH(QVariantMap, palette);
        QFETCH(int, layout);
        const QStringList accents{"accent", "gold", "mint"};
        QCOMPARE(palette.value("lit"), palette.value(accents.at(layout)));
        QStringList errors;
        auto check = [&](const QString &foreground, const QString &surface) {
            const auto fg = palette.value(foreground).value<QColor>();
            const auto bg = palette.value(surface).value<QColor>();
            const double first = luminance(fg), second = luminance(bg);
            const double ratio = (qMax(first, second) + .05) / (qMin(first, second) + .05);
            if (!fg.isValid() || !bg.isValid() || ratio < 4.5)
                errors << QString("%1 %2 on %3 %4 = %5:1").arg(foreground, fg.name(), surface, bg.name())
                              .arg(ratio, 0, 'f', 3);
        };
        for (const auto *ink : {"fg", "bright", "soft", "accent", "lit", "gold", "mint", "green", "sun",
                                "critical", "warning"})
            for (const auto *surface : {"bg", "surface", "selection"})
                check(ink, surface);
        check("critical", "criticalBg");
        check("warning", "warningBg");
        for (const auto *ink : {"soft", "fg", "bright"}) {
            check(ink, "criticalBg");
            check(ink, "warningBg");
        }
        QVERIFY2(errors.isEmpty(), qPrintable(errors.join('\n')));
        QVERIFY(palette.value("warning") != palette.value("critical"));
    }
};

QTEST_MAIN(AppearanceTests)
#include "appearance_tests.moc"
