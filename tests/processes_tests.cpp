#include "processes.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

namespace {

using namespace std::chrono_literals;

// Linux stat fields 4–13 are ignored; 14/15 are this process's ticks, 16/17
// its children's. Put very different values in virtual size and RSS.
QByteArray statRecord(QByteArray user = "50", QByteArray system = "10",
                      QByteArray start = "200", QByteArray rss = "24") {
    return "42 (a ) word (b)) R 1 2 3 4 5 6 7 8 9 10 " + user + " " + system
           + " 900 500 20 5 3 0 " + start + " 1111111111 " + rss + " 0 0\n";
}

struct Fixture {
    QTemporaryDir root;
    Processes monitor{root.path(), root.filePath("passwd"), 100, 4096};

    bool write(const QString &path, const QByteArray &content) {
        QFile file(root.filePath(path));
        return root.isValid() && QDir().mkpath(QFileInfo(file).path())
               && file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    }

    QVariantMap sample(std::chrono::milliseconds elapsed) {
        return monitor.sampleAt(Processes::Clock::time_point{} + elapsed).value(0).toMap();
    }
};

} // namespace

class ProcessesTests : public QObject {
    Q_OBJECT

private slots:
    void fieldsAndInitialRates() {
        Fixture f;
        QVERIFY(f.write("42/stat", statRecord()));
        QVERIFY(f.write("42/status", "Name:\tfoo\nUid:\t1000\t1001\t1002\t1003\n"));
        QVERIFY(f.write("passwd", "bad:x:invalid:\nlocal:x:1001:100:Full Name:/home/local:/bin/sh\n"));
        QVERIFY(f.write("42/io", "read_bytes: 1500\nwrite_bytes: 2500\n"));

        const auto row = f.sample(0ms);
        QCOMPARE(row.size(), 10);
        QCOMPARE(row.value("pid").toInt(), 42);
        QCOMPARE(row.value("startTime").toLongLong(), 200);
        QCOMPARE(row.value("name").toString(), "a ) word (b)");
        QCOMPARE(row.value("state").toString(), "R");
        QCOMPARE(row.value("memory").toLongLong(), 24 * 4096);
        QCOMPARE(row.value("threads").toInt(), 3);
        QCOMPARE(row.value("user").toString(), "local");
        QCOMPARE(row.value("cpu").toDouble(), -1.0);
        QCOMPARE(row.value("readRate").toDouble(), -1.0);
        QCOMPARE(row.value("writeRate").toDouble(), -1.0);
    }

    void ratesUseActualDurationAndOneCore() {
        Fixture f;
        QVERIFY(f.write("42/stat", statRecord()));
        QVERIFY(f.write("42/io", "rchar: 9\nread_bytes: 100\nwrite_bytes: 1024\n"));
        f.sample(0ms);

        QVERIFY(f.write("42/stat", statRecord("110", "25")));
        QVERIFY(f.write("42/io", "rchar: 900000\ncancelled_write_bytes: 99\nwrite_bytes: 2048\nread_bytes: 125\n"));
        auto row = f.sample(500ms);
        QCOMPARE(row.value("cpu").toDouble(), 150.0);
        QCOMPARE(row.value("readRate").toDouble(), 50.0);
        QCOMPARE(row.value("writeRate").toDouble(), 2048.0);

        row = f.sample(2500ms);
        QCOMPARE(row.value("cpu").toDouble(), 0.0);
        QCOMPARE(row.value("readRate").toDouble(), 0.0);
        QCOMPARE(row.value("writeRate").toDouble(), 0.0);
    }

    void matchingNamesAndStartTimesHaveSeparateCounters() {
        Fixture f;
        QVERIFY(f.write("42/stat", statRecord()));
        QVERIFY(f.write("43/stat", statRecord("400", "40").replace("42 (", "43 (")));
        QVERIFY(f.write("43/io", "read_bytes: 9007199254740992\n"));
        QCOMPARE(f.monitor.sampleAt({}).size(), 2);

        QVERIFY(f.write("42/stat", statRecord("55", "15")));
        QVERIFY(f.write("43/stat", statRecord("425", "55").replace("42 (", "43 (")));
        QVERIFY(f.write("43/io", "read_bytes: 9007199254740993\n"));
        QHash<int, QVariantMap> byPid;
        const auto rows = f.monitor.sampleAt(Processes::Clock::time_point{} + 1s);
        for (const auto &entry : rows) {
            const auto row = entry.toMap();
            byPid.insert(row.value("pid").toInt(), row);
        }
        QCOMPARE(byPid.value(42).value("cpu").toDouble(), 10.0);
        QCOMPARE(byPid.value(42).value("readRate").toDouble(), -1.0);
        QCOMPARE(byPid.value(43).value("cpu").toDouble(), 40.0);
        QCOMPARE(byPid.value(43).value("readRate").toDouble(), 1.0);
    }

    void pidReuseAndDisappearanceDiscardHistory() {
        Fixture f;
        QVERIFY(f.write("42/stat", statRecord()));
        QVERIFY(f.write("42/io", "read_bytes: 5\nwrite_bytes: 6\n"));
        const auto initial = f.sample(0ms);

        QVERIFY(f.write("42/stat", statRecord("1000", "1000", "300")));
        QVERIFY(f.write("42/io", "read_bytes: 10000\nwrite_bytes: 20000\n"));
        const auto reused = f.sample(1s);
        QCOMPARE(reused.value("pid"), initial.value("pid"));
        QCOMPARE(reused.value("name"), initial.value("name"));
        QCOMPARE(reused.value("startTime").toLongLong(), 300);
        QVERIFY(reused.value("startTime") != initial.value("startTime"));
        QCOMPARE(reused.value("cpu").toDouble(), -1.0);
        QCOMPARE(reused.value("readRate").toDouble(), -1.0);
        QCOMPARE(reused.value("writeRate").toDouble(), -1.0);

        QVERIFY(QFile::remove(f.root.filePath("42/stat")));
        QVERIFY(f.sample(2s).isEmpty());
        QVERIFY(f.write("42/stat", statRecord("2000", "2000", "300")));
        const auto returned = f.sample(3s);
        QCOMPARE(returned.value("cpu").toDouble(), -1.0);
        QCOMPARE(returned.value("readRate").toDouble(), -1.0);
    }

    void resetAndMissingCountersRecoverIndependently() {
        Fixture f;
        QVERIFY(f.write("42/stat", statRecord()));
        QVERIFY(f.write("42/io", "read_bytes: 600\nwrite_bytes: 1000\n"));
        f.sample(0ms);

        QVERIFY(f.write("42/stat", statRecord("2", "110")));
        QVERIFY(f.write("42/io", "read_bytes: 10\nwrite_bytes: 1060\n"));
        auto row = f.sample(1s);
        QCOMPARE(row.value("cpu").toDouble(), -1.0);
        QCOMPARE(row.value("readRate").toDouble(), -1.0);
        QCOMPARE(row.value("writeRate").toDouble(), 60.0);

        QVERIFY(f.write("42/stat", statRecord("22", "110")));
        QVERIFY(f.write("42/io", "read_bytes: 50\ncancelled_write_bytes: 10000\n"));
        row = f.sample(2s);
        QCOMPARE(row.value("cpu").toDouble(), 20.0);
        QCOMPARE(row.value("readRate").toDouble(), 40.0);
        QCOMPARE(row.value("writeRate").toDouble(), -1.0);

        QVERIFY(QFile::remove(f.root.filePath("42/io")));
        row = f.sample(3s);
        QCOMPARE(row.value("cpu").toDouble(), 0.0);
        QCOMPARE(row.value("readRate").toDouble(), -1.0);
        QVERIFY(f.write("42/io", "read_bytes: 80\nwrite_bytes: 1200\n"));
        row = f.sample(4s);
        QCOMPARE(row.value("readRate").toDouble(), -1.0);
        QCOMPARE(row.value("writeRate").toDouble(), -1.0);
        QCOMPARE(f.sample(5s).value("writeRate").toDouble(), 0.0);
    }

    void invalidFieldsAndUnknownUser() {
        Fixture f;
        QVERIFY(f.write("42/stat", statRecord("?", "10", "200", "9223372036854775807")));
        QVERIFY(f.write("42/status", "Uid:\t2023\t3000000001\t0\t0\n"));
        QVERIFY(f.write("42/io", "read_bytes: invalid\nwrite_bytes: 0\n"));

        auto row = f.sample(0ms);
        QCOMPARE(row.value("user").toString(), "3000000001");
        QCOMPARE(row.value("memory").toLongLong(), -1);
        QVERIFY(f.write("42/stat", statRecord("90", "30", "200", "0")));
        QVERIFY(f.write("42/io", "read_bytes: 400\nwrite_bytes: 125\n"));
        row = f.sample(1s);
        QCOMPARE(row.value("cpu").toDouble(), -1.0);
        QCOMPARE(row.value("readRate").toDouble(), -1.0);
        QCOMPARE(row.value("writeRate").toDouble(), 125.0);
        QCOMPARE(row.value("memory").toLongLong(), 0);

        row = f.sample(1s);
        QCOMPARE(row.value("cpu").toDouble(), -1.0);
        QCOMPARE(row.value("readRate").toDouble(), -1.0);
    }

    void skipsBrokenOrMismatchedRecords() {
        Fixture f;
        QVERIFY(f.write("42/stat", statRecord().replace("a ) word (b)", "a\nname")));
        QVERIFY(f.write("73/stat", statRecord()));
        QVERIFY(f.write("74/stat", "74 (gone) Z 1 2 3\n"));
        QVERIFY(f.write("75/stat", "75 (gone"));
        QVERIFY(f.write("76/stat", ""));
        QVERIFY(f.write("self/stat", statRecord()));
        QVERIFY(f.write("042/stat", statRecord()));

        const auto rows = f.monitor.sampleAt({});
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].toMap().value("name").toString(), "a name");
        QVERIFY(!rows[0].toMap().value("user").toString().isEmpty());
    }
};

QTEST_APPLESS_MAIN(ProcessesTests)
#include "processes_tests.moc"
