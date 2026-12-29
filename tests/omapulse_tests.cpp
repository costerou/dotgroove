#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "appearance.h"
#include "backend.h"
#include "pixelart.h"
#include <cmath>
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class SystemMonitorTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void pixelChartsRepresentOnlyObservedSamples() {
        PixelArt pixels;
        const auto fill = QColor("#f0c374").rgba();
        for (int mode = 0; mode < 3; ++mode) {
            const QString key = QString("plot/%1/f0c374/444444/0/").arg(mode);
            const auto chart = pixels.requestImage(key + "10,80,-1,10,50", nullptr, {120, 48});
            const auto empty = pixels.requestImage(key + "-1", nullptr, {120, 48});
            const auto meter = pixels.requestImage(QString("meter/%1/f0c374/444444/50/").arg(mode), nullptr, {120, 8});
            auto ink = [&](const QImage &img, int x1, int x2) {
                int dots = 0;
                for (int y = 0; y < img.height(); ++y)
                    for (int x = x1; x < x2; ++x)
                        dots += img.pixel(x, y) == fill;
                return dots;
            };
            QVERIFY(ink(chart, 0, 30) > 0);
            QCOMPARE(ink(chart, 38, 80), 0);
            QVERIFY(ink(chart, 90, 120) > 0);
            QCOMPARE(ink(empty, 0, 120), 0);
            QVERIFY(ink(meter, 0, 60) > 0);
            QCOMPARE(ink(meter, 60, 120), 0);
        }
    }

    void windowControlsAndReadings_data() {
        QTest::addColumn<bool>("installedThemes");
        QTest::newRow("controls") << false;
        if (qEnvironmentVariable("OMAPULSE_CHECK_INSTALLED_THEMES") == "1")
            QTest::newRow("installed-themes") << true;
    }

    void windowControlsAndReadings() {
        QFETCH(bool, installedThemes);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Appearance::Paths paths{dir.filePath("stock"), dir.filePath("config"),
                                dir.filePath("current"), dir.filePath("prefs/settings.json")};
        QVERIFY(QDir().mkpath(paths.current));
        if (installedThemes) {
            const auto local = Appearance::Paths::desktop();
            paths.installation = local.installation;
            paths.config = local.config;
            paths.settings.clear();
        } else {
            QVERIFY(QDir().mkpath(paths.installation + "/themes/dawn"));
            QVERIFY(write(paths.installation + "/themes/dawn/colors.toml",
                          "background = #f1f2fb\nforeground = #202132\naccent = #285bbc\n"
                          "yellow = #ad5302\ncyan = #147981\ngreen = #2e6328\n"));
        }
        Translator translator(dir.filePath("language"));
        QCoreApplication::installTranslator(&translator);
        Theme theme(paths.current);
        Appearance look(theme, paths);
        Backend backend([] { return Snapshot{}; });
        Snapshot sample;
        constexpr qint64 GiB = 1073741824;
        sample.metrics = {{"cpuName", "AMD Ryzen 7 9700X 8-Core Processor"}, {"cpuMHz", 4570}, {"gpuPower", 85},
                          {"gpuName", "AMD Radeon RX 7800 XT"}, {"gpuTotal", 16 * GiB}, {"gpuUsed", 5 * GiB},
                          {"cores", QVariantList{24, 48, 67, 22, 37, 12, 75, 35, 66, 7, 4, 55, 78, 16, 32, 40}},
                          {"uptime", 95760}, {"memoryTotal", 32 * GiB}, {"swapTotal", 8 * GiB},
                          {"swapUsed", GiB / 2}, {"diskTotal", 932 * GiB}, {"diskUsed", 461 * GiB},
                          {"load1", 4.7}, {"load5", 5.14}, {"load15", 3.8}};
        sample.sensors = {
            QVariantMap{{"type", "cpu"}, {"device", "AMD Ryzen 7 9700X"}, {"label", "Tctl"}, {"value", 58.2},
                        {"max", 85}, {"maxSource", "estimate"}, {"crit", 95}, {"critSource", "model"}, {"level", 0}},
            QVariantMap{{"type", "gpu"}, {"device", "AMD Radeon RX 7800 XT"}, {"label", "junction"}, {"value", 64.7},
                        {"max", 100}, {"maxSource", "estimate"}, {"crit", 110}, {"critSource", "driver"}, {"level", 0}},
            QVariantMap{{"type", "storage"}, {"device", "NVMe"}, {"label", "Composite"}, {"value", 43.5},
                        {"max", 80}, {"maxSource", "driver"}, {"crit", 85}, {"critSource", "driver"}, {"level", 0}}
        };
        sample.fans = {QVariantMap{{"device", "GPU"}, {"label", "Fan 1"}, {"rpm", 680}, {"max", 2500}, {"alarm", false}}};
        sample.metrics["interfaces"] = QVariantList{QVariantMap{{"name", "eth0"}, {"rxRate", 1200},
            {"txRate", 550}, {"rxBytes", 4 * GiB}, {"txBytes", GiB}, {"state", "up"}}};
        sample.metrics["drives"] = QVariantList{QVariantMap{{"name", "nvme0n1"}, {"readRate", 1400},
            {"writeRate", 55}, {"readBytes", 8 * GiB}, {"writeBytes", 2 * GiB}}};
        sample.processes = {
            QVariantMap{{"pid", 42}, {"name", "qt6"}, {"user", "guest"}, {"cpu", 38}, {"memory", GiB / 4},
                        {"readRate", 624}, {"writeRate", 0}, {"state", "R"}, {"threads", 9}},
            QVariantMap{{"pid", 12}, {"name", "terminal"}, {"user", "guest"}, {"cpu", 8}, {"memory", GiB / 5},
                        {"readRate", 0}, {"writeRate", 55}, {"state", "S"}, {"threads", 2}}
        };
        // These samples belong only to the UI tests and documentation images.
        for (int n = 0; n < 60; ++n) {
            sample.metrics["cpu"] = 39 + 14 * std::sin(n * .31) + 8 * std::sin(n * 1.28) + (n * 37 % 12);
            sample.metrics["gpu"] = 47 + 18 * std::cos(n * .43) + 6 * std::cos(n * 1.4) + n * 7 % 16;
            sample.metrics["memoryUsed"] = qint64((12 + n / 18. + std::sin(n * .3)) * GiB);
            sample.metrics["rxRate"] = (3.3 + 2.7 * std::sin(n * .24) + (n % 9) / 2.) * 1048576;
            sample.metrics["txRate"] = 90000 + 60000 * std::sin(n * .5);
            sample.metrics["readRate"] = (n % 11) * 1572864;
            sample.metrics["writeRate"] = (n % 7) * 393216;
            backend.accept(sample);
        }

        QStringList warnings;
        QQmlApplicationEngine engine;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
        engine.addImageProvider("pixel", new PixelArt);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        const QVariantMap fakeBar{{"installed",true},{"active",true},{"busy",false},{"failed",false}};
        engine.rootContext()->setContextProperty("desktopBar", fakeBar);
        engine.rootContext()->setContextProperty("appearance", &look);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY2(!engine.rootObjects().isEmpty(), qPrintable(warnings.join('\n')));
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        auto find = [&](const QString &name) { return item(window->contentItem(), name); };
        auto click = [&](const QString &name) {
            auto *button = find(name);
            QVERIFY2(button && button->isVisible() && button->isEnabled(), qPrintable(name));
            const auto point = button->mapToScene(button->boundingRect().center()).toPoint();
            QVERIFY2(QRect(QPoint(0, 0), window->size()).contains(point), qPrintable(name));
            QTest::mouseClick(window, Qt::LeftButton, {}, point);
            QCoreApplication::processEvents();
        };
        const auto screenshots = qEnvironmentVariable("OMAPULSE_TEST_SCREENSHOTS");
        auto capture = [&](const QString &name) {
            if (screenshots.isEmpty())
                return;
            QTest::mouseMove(window, QPoint(1, window->height() - 1));
            QTest::qWait(100);
            QVERIFY(QDir().mkpath(screenshots));
            QVERIFY(window->grabWindow().save(screenshots + "/" + name + ".png"));
        };
        auto *menu = window->findChild<QObject *>("themeMenu");
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(menu && help);
        QCOMPARE(window->title(), "System Monitor");
        QCOMPARE(look.layout(), 1);
        QVERIFY(find("cpuValue") && find("gpuValue") && find("memoryPercentValue") && find("rxRateValue"));
        QVERIFY(find("cpuValue")->property("text").toString().endsWith("%"));
        QVERIFY(find("memoryPercentValue")->property("text").toString().contains("GiB"));
        QVERIFY(!find("alerts")->isVisible());
        if (installedThemes) {
            const auto choices = look.choices();
            QVERIFY(!choices.isEmpty());
            int rendered = 0;
            for (const auto &entry : choices) {
                const auto id = entry.toMap().value("id").toString();
                look.setSelected(id);
                QCOMPARE(look.selected(), id);
                for (int mode = 0; mode < 3; ++mode) {
                    look.setLayout(mode);
                    QCoreApplication::processEvents();
                    const auto image = window->grabWindow();
                    QVERIFY2(!image.isNull(), qPrintable(id));
                    QCOMPARE(window->property("mode").toInt(), mode);
                    QCOMPARE(image.pixelColor(1, image.height() - 2), look.palette().value("bg").value<QColor>());
                    for (const auto *name : {"cpuValue", "gpuValue", "memoryPercentValue", "rxRateValue"}) {
                        const auto *value = find(name);
                        QVERIFY2(value && value->isVisible() && !value->property("truncated").toBool(), name);
                    }
                    ++rendered;
                }
            }
            qInfo() << "Rendered" << rendered << "layout and palette combinations";
            look.setSelected("flexoki-sepia");
            look.setLayout(1);
            QTest::keyClick(window, Qt::Key_T);
            QTRY_VERIFY(menu->property("opened").toBool());
            capture("themes");
            QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
            return;
        }
        capture("orbit");

        for (int i = 0; i < 3; ++i) {
            QTest::keyClick(window, Qt::Key(Qt::Key_1 + i), Qt::ControlModifier);
            QTRY_COMPARE(look.layout(), i);
            if (i != 1)
                capture(i == 0 ? "horizon" : "vector");
        }
        QVERIFY(!find("omarchyLogo"));
        QVERIFY(!find("pageKey0"));
        click("themesButton");
        QTRY_VERIFY(menu->property("opened").toBool());
        QVERIFY(look.visualizer());
        click("toggleVisualizer");
        QTRY_VERIFY(!look.visualizer());
        click("toggleVisualizer");
        QTRY_VERIFY(look.visualizer());
        QCOMPARE(look.pattern(), 0);
        for (const int pattern : {1, 2, 3, 4, 0}) {
            const QString key = "pattern" + QString::number(pattern);
            click(key);
            QTRY_COMPARE(look.pattern(), pattern);
            QVERIFY(find(key)->property("chosen").toBool());
        }
        QVERIFY(find("pixelBar")->property("selected").toBool());
        QVERIFY(!find("originalBar")->property("selected").toBool());
        click("layout1");
        QTRY_COMPARE(look.layout(), 1);
        click("palette-dawn");
        QTRY_COMPARE(look.selected(), "dawn");
        QVERIFY(look.palette().value("light").toBool());
        QCOMPARE(look.layout(), 1);
        click("layout0");
        QCOMPARE(look.selected(), "dawn");
        QCOMPARE(look.layout(), 0);
        click("layout2");
        QCOMPARE(look.layout(), 2);
        click("followDesktop");
        QVERIFY(look.selected().isEmpty());
        QCOMPARE(look.palette().value("bg").value<QColor>(), theme.background());
        const int originalSize = look.textSize();
        click("larger");
        QTRY_COMPARE(look.textSize(), originalSize + 1);
        QTest::qWait(60);
        click("smaller");
        QTRY_COMPARE(look.textSize(), originalSize);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        click("themesButton");
        QTRY_VERIFY(menu->property("opened").toBool());
        click("dismissMenu");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_T);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(look.selected(), "dawn");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());

        click("pauseButton");
        QVERIFY(backend.paused());
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(!backend.paused());
        for (const int page : {1, 2, 3, 0}) {
            click(QString("tab%1").arg(page));
            QTRY_COMPARE(window->property("page").toInt(), page);
        }
        click("card1");
        QTRY_COMPARE(window->property("page").toInt(), 3);
        QVERIFY(find("logicalCpu15"));
        QVERIFY(find("interfaceTable")->isVisible());
        QVERIFY(find("driveTable")->isVisible());
        auto *resources = find("resourcePage");
        QTest::keyClick(window, Qt::Key_End);
        QTRY_VERIFY(resources->property("contentY").toDouble() > 0);
        QTest::keyClick(window, Qt::Key_Home);
        QTRY_COMPARE(resources->property("contentY").toDouble(), 0.);
        QTest::keyClick(window, Qt::Key_PageDown);
        QTRY_VERIFY(resources->property("contentY").toDouble() > 0);
        QTest::keyClick(window, Qt::Key_PageUp);
        QTRY_COMPARE(resources->property("contentY").toDouble(), 0.);
        QCOMPARE(find("gpuModel")->property("text").toString(), "AMD Radeon RX 7800 XT");
        click("tab0");
        click("showSensors");
        QTRY_COMPARE(window->property("page").toInt(), 1);
        QTRY_VERIFY(find("temperature0") && find("temperature2"));
        const auto right = [](QQuickItem *i) { return i->mapToScene(QPointF(i->width(), 0)).x(); };
        QTRY_VERIFY(qAbs(right(find("temperature0")) - right(find("temperature2"))) < 1.);
        QCOMPARE(find("sensorStatus0")->property("text").toString(), "Normal");
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        QTRY_COMPARE(window->property("page").toInt(), 2);
        QTRY_VERIFY(find("processSearch")->hasActiveFocus());
        // Shortcuts must never intercept text typed into the search field.
        QTest::keyClick(window, Qt::Key_Q);
        QTest::keyClick(window, Qt::Key_T);
        QTest::keyClick(window, Qt::Key_6);
        QTRY_COMPARE(backend.processes()->filter(), "qt6");
        QCOMPARE(backend.processes()->count(), 1);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!find("processSearch")->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(find("processDetails")->isVisible());
        click("closeProcessDetails");
        click("sort_pid");
        QCOMPARE(backend.processes()->sortKey(), "pid");
        click("processSearchAction");
        QTRY_COMPARE(backend.processes()->count(), 2);
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::keyClick(window, Qt::Key_1);
        QTRY_COMPARE(window->property("page").toInt(), 0);

        auto cpu = sample.sensors.first().toMap();
        cpu["value"] = 97.1;
        cpu["level"] = 2;
        sample.sensors[0] = cpu;
        backend.accept(sample);
        QTRY_VERIFY(find("alerts")->isVisible());
        click("alerts");
        QTRY_COMPARE(window->property("page").toInt(), 1);
        auto *status = find("sensorStatus0");
        QVERIFY(status->property("text").toString().contains("Critical"));
        QCOMPARE(status->property("color").value<QColor>(), look.palette().value("critical").value<QColor>());
        capture("critical");
        cpu["value"] = 86.2;
        cpu["level"] = 1;
        sample.sensors[0] = cpu;
        backend.accept(sample);
        QTRY_VERIFY(status->property("text").toString().contains("High"));
        QCOMPARE(status->property("color").value<QColor>(), look.palette().value("warning").value<QColor>());
        cpu["value"] = -5;
        cpu["lowWarn"] = 0;
        cpu["low"] = true;
        sample.sensors[0] = cpu;
        backend.accept(sample);
        QTRY_COMPARE(status->property("text").toString(), "▼ Low");
        cpu.remove("value");
        cpu["fault"] = true;
        cpu["low"] = false;
        sample.sensors[0] = cpu;
        backend.accept(sample);
        QTRY_VERIFY(status->property("text").toString().contains("Fault"));
        QTRY_COMPARE(find("temperature0")->property("text").toString(), "—");
        sample.sensors.removeFirst();
        for (int n = 0; n < 20; ++n)
            sample.sensors.append(sample.sensors.first().toMap());
        sample.fans[0] = QVariantMap{{"device", "GPU"}, {"label", "Fan 1"}, {"rpm", -1}, {"fault", true}, {"alarm", true}};
        backend.accept(sample);
        click("alerts");
        QTRY_VERIFY(find("sensors")->property("contentY").toDouble() > 0.);
        sample.sensors.clear();
        sample.fans.clear();
        sample.metrics["memoryUsed"] = 31.6 * GiB;
        backend.accept(sample);
        QTRY_COMPARE(backend.highestLevel(), 2);
        click("alerts");
        QTRY_COMPARE(window->property("page").toInt(), 3);
        QCOMPARE(find("memoryCapacity")->property("color").value<QColor>(), look.palette().value("criticalBg").value<QColor>());
        QTRY_VERIFY(resources->property("contentY").toDouble() > 0);

        click("helpButton");
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_1);
        window->resize(600, 460);
        for (int n = 0; n < 6; ++n)
            QTest::keyClick(window, Qt::Key_Equal, Qt::ControlModifier);
        QTRY_COMPARE(look.textSize(), 21);
        QTest::qWait(80);
        auto *title = find("windowTitle");
        auto *live = find("liveStatus");
        QVERIFY(title && live);
        QVERIFY(!title->property("truncated").toBool());
        QVERIFY(live->mapToScene(QPointF(0, live->height())).y() < find("tab0")->mapToScene(QPointF()).y());
        QTest::keyClick(window, Qt::Key_T);
        QTRY_VERIFY(menu->property("opened").toBool());
        QVERIFY(find("paletteList")->height() > 2 * look.textSize());
        click("pattern4");
        QTRY_COMPARE(look.pattern(), 4);
        click("pattern0");
        QTRY_COMPARE(look.pattern(), 0);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Minus, Qt::ControlModifier);
        QTRY_COMPARE(look.textSize(), 20);
        QTest::keyClick(window, Qt::Key_0, Qt::ControlModifier);
        QTRY_COMPARE(look.textSize(), originalSize);

        QVERIFY(write(dir.filePath("language"), "da\n"));
        QTRY_COMPARE(window->title(), QString("Systemovervågning"));
        QVERIFY(write(dir.filePath("language"), "ar\n"));
        QTRY_VERIFY(window->property("rightToLeft").toBool());
        QVERIFY(write(dir.filePath("language"), "en\n"));
        QTRY_COMPARE(window->title(), "System Monitor");
        QTest::keyClick(window, Qt::Key_Q);
        QTRY_VERIFY(!window->isVisible());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(SystemMonitorTests)
#include "omapulse_tests.moc"
