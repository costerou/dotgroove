#include "backend.h"

#include <QPersistentModelIndex>
#include <QSemaphore>
#include <QThreadPool>
#include <QtTest>
#include <atomic>
#include <memory>

namespace {

QVariantMap process(int pid, const QString &name, const QString &user, double cpu, int memory) {
    return {{"pid", pid}, {"name", name}, {"user", user}, {"cpu", cpu}, {"memory", memory}};
}

QList<int> pids(const ProcessTable &table) {
    QList<int> result;
    for (int i = 0; i < table.rowCount(); ++i)
        result << table.index(i).data(Qt::UserRole).toMap().value("pid").toInt();
    return result;
}

QVariantMap sensor(const QString &type, const QString &label, int level = 0, const QString &device = {}) {
    return {{"type", type}, {"label", label}, {"level", level}, {"device", device}};
}

// Hold the first sample at a known point while the window changes state.
// A bounded wait and shared ownership also allow a failed test to exit.
struct Reader {
    QSemaphore started, resume;
    std::atomic<int> calls{0}, active{0};
    std::atomic<bool> overlap{false}, onGuiThread{false};

    Snapshot read() {
        if (++active > 1)
            overlap = true;
        if (QThread::currentThread() == qApp->thread())
            onGuiThread = true;
        const int call = ++calls;
        if (call == 1) {
            started.release();
            resume.tryAcquire(1, 5000);
        }
        --active;
        Snapshot sample;
        sample.metrics["cpu"] = call;
        return sample;
    }
};

} // namespace

class BackendTests : public QObject {
    Q_OBJECT

private slots:
    void resumeReplacesStaleWorkerResult() {
        const auto reader = std::make_shared<Reader>();
        Backend backend([reader] { return reader->read(); });
        QSignalSpy updates(&backend, &Backend::updated);
        QSignalSpy pauses(&backend, &Backend::pausedChanged);
        backend.setPaused(true);
        backend.setExposed(true);
        QVERIFY(!backend.ready());
        QCOMPARE(reader->calls.load(), 0);
        backend.setPaused(false);
        QVERIFY(reader->started.tryAcquire(1, 2000));

        backend.setPaused(true);
        backend.setPaused(true);
        backend.setPaused(false);
        backend.setExposed(false);
        backend.setExposed(true);
        reader->resume.release();
        QTRY_VERIFY(backend.ready());
        backend.setExposed(false);

        QCOMPARE(pauses.count(), 4);
        QCOMPARE(updates.count(), 1);
        QCOMPARE(backend.metrics().value("cpu").toInt(), 2);
        QCOMPARE(reader->calls.load(), 2);
        QVERIFY(!reader->onGuiThread.load());
        QVERIFY(!reader->overlap.load());
    }

    void finishingWhilePausedDoesNotQueueExtraRestart() {
        const auto reader = std::make_shared<Reader>();
        Backend backend([reader] { return reader->read(); });
        backend.setExposed(true);
        QVERIFY(reader->started.tryAcquire(1, 2000));
        backend.setPaused(true);
        backend.setPaused(false);
        backend.setPaused(true);
        reader->resume.release();
        QVERIFY(QThreadPool::globalInstance()->waitForDone(2000));
        QCoreApplication::processEvents();
        QVERIFY(!backend.ready());

        backend.setExposed(false);
        backend.setPaused(false);
        QCOMPARE(reader->calls.load(), 1);
        backend.setExposed(true);
        QTRY_VERIFY(backend.ready());
        backend.setPaused(true);
        QCOMPARE(backend.metrics().value("cpu").toInt(), 2);
        QCOMPARE(reader->calls.load(), 2);
    }

    void processSortingFilteringAndRefresh() {
        ProcessTable table;
        QSignalSpy resets(&table, &ProcessTable::modelReset);
        QVariantList rows{process(20, "Beta", "sue", 50, -1), process(42, "alpha", "SAM", 0, 7),
                          process(17, "delta", "sam", -1, 12), process(11, "gamma", "sue", 50, 0)};
        table.replace(rows);
        QCOMPARE(pids(table), QList<int>({11, 20, 42, 17}));
        table.orderBy("cpu");
        QCOMPARE(pids(table), QList<int>({42, 11, 20, 17}));
        table.orderBy("memory");
        QCOMPARE(pids(table), QList<int>({17, 42, 11, 20}));
        table.orderBy("memory");
        QCOMPARE(pids(table), QList<int>({11, 42, 17, 20}));
        table.orderBy("name");
        table.orderBy("unknown");
        QCOMPARE(pids(table), QList<int>({42, 20, 17, 11}));
        table.setFilter("  aLpH  ");
        QCOMPARE(pids(table), QList<int>({42}));
        table.setFilter("11");
        QCOMPARE(pids(table), QList<int>({11}));
        table.setFilter("SaM");
        QCOMPARE(pids(table), QList<int>({42, 17}));

        // A reset would lose the view's scroll position. Keep the second
        // row alive through updates, including a change of row count.
        const QPersistentModelIndex second(table.index(1));
        rows.append(process(3, "zeta", "sam", 3, 5));
        table.replace(rows);
        QCOMPARE(pids(table), QList<int>({42, 17, 3}));
        QSignalSpy changed(&table, &ProcessTable::dataChanged);
        rows[2] = process(17, "delta", "sam", 25, 9);
        table.replace(rows);
        QVERIFY(!changed.isEmpty());
        QCOMPARE(second.data(Qt::UserRole).toMap().value("cpu").toInt(), 25);
        rows.removeLast();
        table.replace(rows);
        QVERIFY(second.isValid());
        QCOMPARE(table.count(), 2);
        QCOMPARE(resets.count(), 0);
    }

    void capacityThresholdsAndAbsentTotals() {
        QCOMPARE(Backend::capacityLevel(-1), 0);
        QCOMPARE(Backend::capacityLevel(89.99), 0);
        QCOMPARE(Backend::capacityLevel(90), 1);
        QCOMPARE(Backend::capacityLevel(96.99), 1);
        QCOMPARE(Backend::capacityLevel(97), 2);
        Backend backend([] { return Snapshot{}; });
        Snapshot sample;
        sample.metrics = {{"memoryUsed", 180}, {"memoryTotal", 200}, {"gpuUsed", 194}, {"gpuTotal", 200},
                          {"diskUsed", 9}, {"diskTotal", 20}, {"swapUsed", 0}, {"swapTotal", 0}};
        backend.accept(sample);
        const auto metrics = backend.metrics();
        QCOMPARE(metrics.value("memoryPercent").toDouble(), 90.0);
        QCOMPARE(metrics.value("memoryLevel").toInt(), 1);
        QCOMPARE(metrics.value("vramPercent").toDouble(), 97.0);
        QCOMPARE(metrics.value("vramLevel").toInt(), 2);
        QCOMPARE(metrics.value("diskPercent").toDouble(), 45.0);
        QCOMPARE(metrics.value("diskLevel").toInt(), 0);
        QCOMPARE(metrics.value("swapPercent").toDouble(), -1.0);
        QCOMPARE(metrics.value("swapLevel").toInt(), 0);
        QCOMPARE(backend.alertCount(), 2);
        QCOMPARE(backend.highestLevel(), 2);
        QCOMPARE(backend.alertPage(), 3);

        sample.metrics = {{"diskUsed", 97}, {"diskTotal", 100}, {"swapUsed", 9}, {"swapTotal", 10}};
        backend.accept(sample);
        QCOMPARE(backend.metrics().value("diskLevel").toInt(), 2);
        QCOMPARE(backend.metrics().value("swapLevel").toInt(), 1);
        QCOMPARE(backend.metrics().value("vramPercent").toDouble(), -1.0);
        QCOMPARE(backend.alertCount(), 2);
    }

    void summaryAndAlertPriority() {
        Backend backend([] { return Snapshot{}; });
        Snapshot s;
        s.metrics = {{"gpuName", "discrete"}};
        const auto cpu = sensor("cpu", "Tdie");
        const auto gpu = sensor("gpu", "Junction", 0, "discrete");
        const auto drive = sensor("storage", "Composite");
        s.sensors = {sensor("storage", "Sensor 1"), sensor("cpu", "Package 0"), sensor("gpu", "Junction", 0, "integrated"),
                     sensor("gpu", "Edge", 0, "discrete"), drive, gpu, cpu};
        backend.accept(s);
        QCOMPARE(backend.summary(), QVariantList({cpu, gpu, drive}));
        QCOMPARE(backend.alertCount(), 0);

        const auto warm = sensor("cpu", "Core 3", 1);
        s.sensors.append(warm);
        s.fans = {QVariantMap{{"alarm", true}}, QVariantMap{{"alarm", false}}};
        s.metrics["memoryUsed"] = 98;
        s.metrics["memoryTotal"] = 100;
        backend.accept(s);
        QCOMPARE(backend.summary().first().toMap(), warm);
        QCOMPARE(backend.fans().size(), 2);
        QCOMPARE(backend.alertCount(), 3);
        QCOMPARE(backend.highestLevel(), 2);
        QCOMPARE(backend.alertPage(), 3);

        const auto hot = sensor("cpu", "Core 7", 2);
        s.sensors.append(hot);
        backend.accept(s);
        QCOMPARE(backend.summary(), QVariantList({hot, warm, gpu}));
        QCOMPARE(backend.sensors().first().toMap(), hot);
        QCOMPARE(backend.alertCount(), 4);
        QCOMPARE(backend.alertPage(), 1);
        backend.accept({});
        QCOMPARE(backend.alertCount(), 0);
        QCOMPARE(backend.highestLevel(), 0);
        QVERIFY(backend.summary().isEmpty());
    }

    void rollingHistoryUsesSixtySamples() {
        Backend backend([] { return Snapshot{}; });
        Snapshot s;
        s.processes = {process(2, "alpha", "sam", 50, 100), process(3, "beta", "sue", 0, 200)};
        backend.processes()->setFilter("alpha");
        for (int i = 0; i < 65; ++i) {
            s.metrics = {{"cpu", i}, {"memoryUsed", i}, {"memoryTotal", 200}};
            backend.accept(s);
        }
        QVERIFY(backend.asOf().isValid());
        QCOMPARE(backend.processes()->count(), 1);
        QCOMPARE(backend.metrics().value("processCount").toInt(), 2);
        const auto history = backend.history();
        QCOMPARE(history.size(), 7);
        for (const auto &series : history)
            QCOMPARE(series.toList().size(), 60);
        QCOMPARE(history.value("cpu").toList().first().toInt(), 5);
        QCOMPARE(history.value("cpu").toList().last().toInt(), 64);
        QCOMPARE(history.value("memoryPercent").toList().last().toDouble(), 32.0);
        QCOMPARE(history.value("rxRate").toList().last().toInt(), -1);
    }
};

QTEST_MAIN(BackendTests)
#include "backend_tests.moc"
