#include "desktopbar.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

namespace {
const QByteArray manifest = R"({"schemaVersion":1,"id":"io.github.costerou.dotgroove","kinds":["bar"],"entryPoints":{"bar":"Bar.qml"}})";
const QByteArray original = R"({"bar":{"position":"top","layout":{"left":["custom"]}},"plugins":["keep"]})";
const QByteArray selected = R"({"bar":{"id":"io.github.costerou.dotgroove","position":"top","layout":{"left":["custom"]}},"plugins":["keep"]})";

bool replace(const QString &path, const QByteArray &data) {
    QSaveFile file(path);
    return QDir().mkpath(QFileInfo(path).path()) && file.open(QIODevice::WriteOnly)
        && file.write(data) == data.size() && file.commit();
}

QByteArray read(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
} // namespace

class DesktopBarTests : public QObject {
    Q_OBJECT
    QTemporaryDir m_root;
    QString home, shell, plugin, command;
    const QByteArray oldHome = qgetenv("HOME"), oldPath = qgetenv("PATH");

    bool install() const {
        return replace(plugin + "/manifest.json", manifest) && replace(plugin + "/Bar.qml", "Item {}");
    }

private slots:
    void init() {
        QVERIFY(m_root.isValid());
        home = m_root.filePath(QTest::currentTestFunction());
        shell = home + "/.config/omarchy/shell.json";
        plugin = home + "/.config/omarchy/plugins/io.github.costerou.dotgroove";
        command = home + "/bin/omarchy";

        // Use an isolated HOME and a PATH containing only this fixture. No
        // invocation in these tests can reach the running Omarchy shell.
        QVERIFY(qputenv("HOME", home.toUtf8()));
        QVERIFY(qputenv("PATH", (home + "/bin").toUtf8()));
        QVERIFY(replace(command, R"(#!/bin/sh
set -eu
echo "$*" >> "$HOME/calls"
if [ -e "$HOME/reject" ]; then exit 1; fi
if [ -e "$HOME/ignore" ]; then exit 0; fi
case "$*" in
  "bar use io.github.costerou.dotgroove") source=selected ;;
  "bar reset") source=original ;;
  *) exit 2 ;;
esac
file="$HOME/.config/omarchy/shell.json"
/bin/cp "$HOME/$source" "$file.new"
/bin/mv "$file.new" "$file"
)"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QCOMPARE(QDir::homePath(), home);
        QCOMPARE(QStandardPaths::findExecutable("omarchy"), command);
        QVERIFY(replace(home + "/original", original));
        QVERIFY(replace(home + "/selected", selected));
    }

    void cleanup() {
        qputenv("HOME", oldHome);
        qputenv("PATH", oldPath);
    }

    void switchBothWays() {
        QVERIFY(install());
        QVERIFY(replace(shell, original));
        const auto backup = home + "/.local/state/omapulse/backups/before.json";
        QVERIFY(replace(backup, "preserve"));
        DesktopBar bar;
        QVERIFY(bar.installed());
        QVERIFY(!bar.active());
        QVERIFY(!bar.failed());
        QSignalSpy changes(&bar, &DesktopBar::changed);
        bar.toggle();
        QVERIFY(bar.busy());
        bar.toggle();
        QTRY_VERIFY(!bar.busy());
        QVERIFY(bar.active());
        QVERIFY(!bar.failed());
        QCOMPARE(read(shell), selected);
        bar.toggle();
        QTRY_VERIFY(!bar.busy());
        QVERIFY(!bar.active());
        QVERIFY(!bar.failed());
        QCOMPARE(read(shell), original);
        QCOMPARE(read(home + "/calls"), "bar use io.github.costerou.dotgroove\nbar reset\n");
        QCOMPARE(read(backup), "preserve");
        QVERIFY(changes.size() >= 4);
    }

    void watchesInstallationAndSelection() {
        DesktopBar bar;
        QVERIFY(!bar.installed());
        QVERIFY(!bar.active());
        QVERIFY(install());
        QTRY_VERIFY(bar.installed());
        QVERIFY(replace(shell, selected));
        QTRY_VERIFY(bar.active());
        QVERIFY(replace(shell, original));
        QTRY_VERIFY(!bar.active());
        QVERIFY(replace(shell, selected));
        QTRY_VERIFY(bar.active());
        QVERIFY(QDir().rename(plugin, plugin + ".old"));
        QTRY_VERIFY(!bar.installed());
        QVERIFY(bar.active());
        QVERIFY(install());
        QTRY_VERIFY(bar.installed());
        QVERIFY(replace(plugin + "/manifest.json", R"({"id":"another.bar"})"));
        QTRY_VERIFY(!bar.installed());
        QVERIFY(replace(plugin + "/manifest.json", manifest));
        QTRY_VERIFY(bar.installed());
        QVERIFY(QFile::remove(plugin + "/Bar.qml"));
        QTRY_VERIFY(!bar.installed());
        QVERIFY(!QFile::exists(home + "/calls"));
        bar.toggle();
        QTRY_VERIFY(!bar.busy());
        QVERIFY(!bar.active());
        QVERIFY(!bar.failed());
        QCOMPARE(read(home + "/calls"), "bar reset\n");
    }

    void recognizesMarketplaceEntry() {
        QVERIFY(replace(plugin + "/manifest.json", QByteArray(manifest).replace("Bar.qml", "bar/Bar.qml")));
        QVERIFY(replace(plugin + "/bar/Bar.qml", "Item {}"));
        DesktopBar bar;
        QVERIFY(bar.installed());
    }

    void recognizesVersionedEntry() {
        const QString entry = "ui-42a3fbc987654321/Bar.qml";
        QVERIFY(replace(plugin + "/manifest.json", QByteArray(manifest).replace("Bar.qml", entry.toUtf8())));
        QVERIFY(replace(plugin + "/" + entry, "Item {}"));
        DesktopBar bar;
        QVERIFY(bar.installed());
        QVERIFY(replace(plugin + "/manifest.json", QByteArray(manifest).replace("Bar.qml", "../Bar.qml")));
        QTRY_VERIFY(!bar.installed());
    }

    void externalSelectionBeforeClick() {
        QVERIFY(install());
        QVERIFY(replace(shell, original));
        DesktopBar bar;
        QVERIFY(replace(shell, selected));
        bar.toggle();
        QVERIFY(bar.active());
        QVERIFY(!bar.busy());
        QVERIFY(!QFile::exists(home + "/calls"));
    }

    void followsLinkedConfiguration() {
        QVERIFY(install());
        const auto target = home + "/dotfiles/shell.json";
        QVERIFY(replace(target, original));
        QVERIFY(QFile::link(target, shell));
        DesktopBar bar;
        QVERIFY(!bar.active());
        QVERIFY(replace(target, selected));
        QTRY_VERIFY(bar.active());
        QVERIFY(replace(target, original));
        QTRY_VERIFY(!bar.active());
        QVERIFY(QFileInfo(shell).isSymLink());
    }

    void resetMustSelectBuiltInBar() {
        QVERIFY(install());
        QVERIFY(replace(shell, selected));
        QVERIFY(replace(home + "/original", R"({"bar":{"id":"another.bar"}})"));
        DesktopBar bar;
        bar.toggle();
        QTRY_VERIFY(!bar.busy());
        QVERIFY(!bar.active());
        QVERIFY(bar.failed());
    }

    void unavailableOrBrokenConfig() {
        QVERIFY(replace(shell, original));
        DesktopBar bar;
        bar.toggle();
        QVERIFY(bar.failed());
        QVERIFY(!bar.busy());
        QVERIFY(install());
        QTRY_VERIFY(bar.installed());
        QVERIFY(replace(shell, "{"));
        bar.toggle();
        QVERIFY(bar.failed());
        QVERIFY(!bar.busy());
        QCOMPARE(read(shell), "{");
        QVERIFY(!QFile::exists(home + "/calls"));
    }

    void detectsAndRecoversFromFailure() {
        QVERIFY(install());
        QVERIFY(replace(shell, original));
        DesktopBar bar;
        for (const auto marker : {"/reject", "/ignore"}) {
            QVERIFY(replace(home + marker, ""));
            bar.toggle();
            QTRY_VERIFY(!bar.busy());
            QVERIFY(bar.failed());
            QVERIFY(!bar.active());
            QVERIFY(QFile::remove(home + marker));
        }
        bar.toggle();
        QTRY_VERIFY(!bar.busy());
        QVERIFY(!bar.failed());
        QVERIFY(bar.active());
        QVERIFY(QFile::remove(command));
        bar.toggle();
        QTRY_VERIFY(!bar.busy());
        QVERIFY(bar.failed());
        QVERIFY(bar.active());
    }
};

QTEST_GUILESS_MAIN(DesktopBarTests)
#include "desktopbar_tests.moc"
