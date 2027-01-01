#include "metrics.h"
#include "gpumodel.h"

#include <QTemporaryDir>
#include <QtTest>
#include <limits>

namespace {
class Fixture {
public:
    QTemporaryDir root;
    Metrics metrics{root.path()};

    void put(const QString &path, const QByteArray &text) {
        QVERIFY(root.isValid());
        QFile file(root.path() + path);
        QVERIFY(QDir().mkpath(QFileInfo(file).path()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(text), text.size());
    }

    void disk(const QString &id, qint64 read, qint64 written, bool physical = true) {
        const QString path = "/sys/block/" + id + '/';
        if (physical)
            QVERIFY(QDir().mkpath(root.path() + path + "device"));
        put(path + "stat", "0 0 " + QByteArray::number(read) + " 0 0 0 " + QByteArray::number(written) + " 0");
    }
};
} // namespace

class MetricsTests : public QObject {
    Q_OBJECT
private slots:
    void compactSensors() {
        Fixture f;
        QCOMPARE(f.metrics.barGpuLoad(), -1);
        QCOMPARE(f.metrics.barTemperature(), -1.0);
        const QString gpu = "/sys/class/drm/card0/device/";
        const QString cpu = "/sys/class/hwmon/hwmon0/";
        f.put(gpu + "gpu_busy_percent", "101");
        f.put(cpu + "name", "coretemp");
        f.put(cpu + "temp1_input", "invalid");
        QCOMPARE(f.metrics.barGpuLoad(), -1);
        QCOMPARE(f.metrics.barTemperature(), -1.0);
        f.put(gpu + "gpu_busy_percent", "43");
        f.put(cpu + "temp1_input", "52750");
        QCOMPARE(f.metrics.barGpuLoad(), 43);
        QCOMPARE(f.metrics.barTemperature(), 52.75);
        f.put(gpu + "power/runtime_status", "suspended");
        QCOMPARE(f.metrics.barGpuLoad(), -1);
        f.put(gpu + "power/runtime_status", "active");
        QCOMPARE(f.metrics.barGpuLoad(), 43);
    }

    void systemValues() {
        Fixture f;
        f.put("/proc/uptime", "600.25 2000.10\n");
        f.put("/proc/loadavg", "1.23 2.34 3.45 4/123 100\n");
        f.put("/proc/cpuinfo", "model name\t: Test   CPU\ncpu MHz\t: 3100.25\ncpu MHz : 3200.75\n");
        f.put("/proc/meminfo", "MemTotal: 32000000 kB\nMemFree: 100 kB\nMemAvailable: 12000000 kB\n"
                               "SwapTotal: 8192 kB\nSwapFree: 1024 kB\n");
        const auto m = f.metrics.sample();
        QCOMPARE(m["cpuName"].toString(), "Test CPU");
        QCOMPARE(m["cpuMHz"].toDouble(), 3150.5);
        QCOMPARE(m["uptime"].toDouble(), 600.25);
        QCOMPARE(m["load1"].toDouble(), 1.23);
        QCOMPARE(m["load5"].toDouble(), 2.34);
        QCOMPARE(m["load15"].toDouble(), 3.45);
        QCOMPARE(m["memoryTotal"].toLongLong(), 32000000LL * 1024);
        QCOMPARE(m["memoryUsed"].toLongLong(), 20000000LL * 1024);
        QCOMPARE(m["swapTotal"].toLongLong(), 8192 * 1024);
        QCOMPARE(m["swapUsed"].toLongLong(), 7168 * 1024);
        QVERIFY(m["diskTotal"].toLongLong() > 0);
        QVERIFY(m["diskUsed"].toLongLong() >= 0);
        QVERIFY(m["diskUsed"].toLongLong() <= m["diskTotal"].toLongLong());

        f.put("/proc/meminfo", "SwapTotal: 0 kB\nSwapFree: 0 kB\n");
        QCOMPARE(f.metrics.sample()["swapUsed"].toLongLong(), 0);
    }

    void cpuAccountingAndHotplug() {
        Fixture f;
        f.put("/proc/stat", "cpu 100 10 40 200 10 5 5 0 100 0\ncpu0 1 0 1 8\ncpu2 3 0 2 5\nintr 823\n");
        auto m = f.metrics.sample();
        QCOMPARE(m["cpu"].toDouble(), -1);
        QCOMPARE(m["cores"].toList(), QVariantList({-1.0, -1.0}));

        f.put("/proc/stat", "cpu 120 15 50 235 15 10 10 15 120 5\ncpu0 1 0 1 18\n"
                            "cpu1 8000 0 0 22\ncpu2 13 0 2 5\n");
        m = f.metrics.sample();
        QCOMPARE(m["cpu"].toDouble(), 60);
        QCOMPARE(m["cores"].toList(), QVariantList({0.0, -1.0, 100.0}));

        f.put("/proc/stat", "cpu 1 1 1 1\ncpu0 1 0 1 18\ncpu2 13 0 3 6\n");
        m = f.metrics.sample();
        QCOMPARE(m["cpu"].toDouble(), -1);
        QCOMPARE(m["cores"].toList(), QVariantList({-1.0, 50.0}));
    }

    void transferRates() {
        Fixture f;
        using namespace std::chrono_literals;
        const Metrics::Clock::time_point start{};
        f.put("/proc/net/dev", "lo: 10 0 0 0 0 0 0 0 10\neth0: 500 0 0 0 0 0 0 0 200\n"
                               "wlan0: 100 0 0 0 0 0 0 0 100\n");
        f.disk("nvme0n1", 300, 400);
        f.disk("sda", 100, 200);
        f.disk("dm-0", 300, 400, false);
        f.disk("stack", 300, 400);
        QVERIFY(QDir().mkpath(f.root.path() + "/sys/block/stack/slaves/nvme0n1"));
        auto m = f.metrics.sampleAt(start);
        for (const QString key : {"rxRate", "txRate", "readRate", "writeRate"})
            QCOMPARE(m[key].toDouble(), -1);

        f.put("/proc/net/dev", "lo: 5000 0 0 0 0 0 0 0 5000\neth0: 600 0 0 0 0 0 0 0 450\n"
                               "wlan0: 300 0 0 0 0 0 0 0 150\nnew0: 8800 0 0 0 0 0 0 0 400\n");
        f.disk("nvme0n1", 380, 430);
        f.disk("sda", 120, 210);
        f.disk("dm-0", 380, 430, false);
        f.disk("stack", 380, 430);
        f.disk("sdb", 99999, 88888);
        m = f.metrics.sampleAt(start + 2s);
        QCOMPARE(m["rxRate"].toDouble(), 150);
        QCOMPARE(m["txRate"].toDouble(), 150);
        QCOMPARE(m["readRate"].toDouble(), 50 * 512);
        QCOMPARE(m["writeRate"].toDouble(), 20 * 512);

        // New devices contribute no rates, and loopback, dm-crypt and
        // stacked devices never appear in either the total or the breakdown.
        const auto interfaces = m["interfaces"].toList();
        QCOMPARE(interfaces.size(), 3);
        QCOMPARE(interfaces.at(0).toMap().value("name").toString(), "eth0");
        QCOMPARE(interfaces.at(0).toMap().value("rxRate").toDouble(), 50);
        QCOMPARE(interfaces.at(0).toMap().value("txRate").toDouble(), 125);
        QCOMPARE(interfaces.at(1).toMap().value("name").toString(), "new0");
        QCOMPARE(interfaces.at(1).toMap().value("rxRate").toDouble(), -1);
        QCOMPARE(interfaces.at(2).toMap().value("name").toString(), "wlan0");
        QCOMPARE(interfaces.at(2).toMap().value("rxRate").toDouble(), 100);
        const auto drives = m["drives"].toList();
        QCOMPARE(drives.size(), 3);
        QCOMPARE(drives.at(0).toMap().value("name").toString(), "nvme0n1");
        QCOMPARE(drives.at(0).toMap().value("readRate").toDouble(), 40 * 512);
        QCOMPARE(drives.at(0).toMap().value("writeRate").toDouble(), 15 * 512);
        QCOMPARE(drives.at(1).toMap().value("name").toString(), "sda");
        QCOMPARE(drives.at(2).toMap().value("name").toString(), "sdb");
        QCOMPARE(drives.at(2).toMap().value("writeRate").toDouble(), -1);

        f.put("/proc/net/dev", "eth0: 1 0 0 0 0 0 0 0 2\n");
        QCOMPARE(f.metrics.sampleAt(start + 2500ms)["rxRate"].toDouble(), -1);
        f.put("/proc/net/dev", "eth0: 13 0 0 0 0 0 0 0 4\n");
        m = f.metrics.sampleAt(start + 3s);
        QCOMPARE(m["rxRate"].toDouble(), 24);
        QCOMPARE(m["txRate"].toDouble(), 4);
        QCOMPARE(m["readRate"].toDouble(), 0);
        QCOMPARE(f.metrics.sampleAt(start + 3s)["readRate"].toDouble(), -1);
    }

    void deviceCountersAndReset() {
        Fixture f;
        using namespace std::chrono_literals;
        const Metrics::Clock::time_point start{};
        f.put("/proc/net/dev", "eth0: 5000000000 0 0 0 0 0 0 0 7000000000\n");
        f.put("/sys/class/net/eth0/operstate", "up\n");
        f.disk("sda", 6000000000LL, 8000000000LL);
        auto sample = f.metrics.sampleAt(start);
        auto nic = sample["interfaces"].toList().value(0).toMap();
        auto drive = sample["drives"].toList().value(0).toMap();
        QCOMPARE(nic["state"].toString(), "up");
        QCOMPARE(nic["rxBytes"].toLongLong(), 5000000000LL);
        QCOMPARE(nic["txBytes"].toLongLong(), 7000000000LL);
        QCOMPARE(nic["rxRate"].toDouble(), -1);
        QCOMPARE(nic["txRate"].toDouble(), -1);
        QCOMPARE(drive["readBytes"].toLongLong(), 6000000000LL * 512);
        QCOMPARE(drive["writeBytes"].toLongLong(), 8000000000LL * 512);
        QCOMPARE(drive["readRate"].toDouble(), -1);
        QCOMPARE(drive["writeRate"].toDouble(), -1);

        f.put("/proc/net/dev", "eth0: 10 0 0 0 0 0 0 0 20\n");
        f.put("/sys/class/net/eth0/operstate", "down\n");
        f.disk("sda", 12, 16);
        sample = f.metrics.sampleAt(start + 1s);
        nic = sample["interfaces"].toList().value(0).toMap();
        drive = sample["drives"].toList().value(0).toMap();
        QCOMPARE(nic["state"].toString(), "down");
        QCOMPARE(nic["rxRate"].toDouble(), -1);
        QCOMPARE(nic["txBytes"].toLongLong(), 20);
        QCOMPARE(drive["readRate"].toDouble(), -1);
        QCOMPARE(drive["writeBytes"].toLongLong(), 16 * 512);
        QCOMPARE(sample["readRate"].toDouble(), -1);

        f.put("/proc/net/dev", "eth0: 12 0 0 0 0 0 0 0 20\n");
        f.put("/sys/class/net/eth0/operstate", "unknown\n");
        f.disk("sda", 15, 18);
        sample = f.metrics.sampleAt(start + 1250ms);
        nic = sample["interfaces"].toList().value(0).toMap();
        drive = sample["drives"].toList().value(0).toMap();
        QVERIFY(!nic.contains("state"));
        QCOMPARE(nic["rxRate"].toDouble(), 8);
        QCOMPARE(nic["txRate"].toDouble(), 0);
        QCOMPARE(drive["readRate"].toDouble(), 12 * 512);
        QCOMPARE(drive["writeRate"].toDouble(), 8 * 512);
        QCOMPARE(sample["writeRate"], drive["writeRate"]);
        QCOMPARE(sample["rxRate"], nic["rxRate"]);

        f.put("/proc/net/dev", "eth0: malformed\n");
        f.disk("sda", std::numeric_limits<qint64>::max(), 10);
        sample = f.metrics.sampleAt(start + 2s);
        QVERIFY(sample["interfaces"].toList().isEmpty());
        QVERIFY(sample["drives"].toList().isEmpty());
        QCOMPARE(sample["txRate"].toDouble(), -1);
        QCOMPARE(sample["writeRate"].toDouble(), -1);
    }

    void cpuSensors() {
        Fixture f;
        f.put("/sys/class/hwmon/hwmon0/name", "nvme");
        f.put("/sys/class/hwmon/hwmon0/temp1_input", "82000");
        QCOMPARE(f.metrics.sample()["cpuTemp"].toDouble(), -1);
        f.put("/sys/class/thermal/thermal_zone2/type", "x86_pkg_temp");
        f.put("/sys/class/thermal/thermal_zone2/temp", "57000");
        QCOMPARE(f.metrics.sample()["cpuTemp"].toDouble(), 57);
        f.put("/sys/class/hwmon/hwmon2/name", "k10temp\n");
        f.put("/sys/class/hwmon/hwmon2/temp1_input", "67250");
        QCOMPARE(f.metrics.sample()["cpuTemp"].toDouble(), 67.25);
        f.put("/sys/class/hwmon/hwmon2/temp2_label", "Tdie");
        f.put("/sys/class/hwmon/hwmon2/temp2_input", "58250");
        QCOMPARE(f.metrics.sample()["cpuTemp"].toDouble(), 58.25);
    }

    void graphics() {
        Fixture f;
        const QString apu = "/sys/class/drm/card0/device/";
        const QString gpu = "/sys/class/drm/card1/device/";
        f.put(apu + "mem_info_vram_total", "536870912");
        f.put(apu + "gpu_busy_percent", "94");
        f.put(apu + "product_name", "Integrated");
        f.put(gpu + "vendor", "0x1002\n");
        f.put(gpu + "device", "0x747e");
        f.put(gpu + "revision", "0xc8");
        f.put("/usr/share/libdrm/amdgpu.ids", "747E,\tD8,\tOther GPU\n747E,\tC8,\tAMD Radeon RX 7800 XT\n");
        f.put(gpu + "mem_info_vram_total", "17163091968");
        f.put(gpu + "mem_info_vram_used", "12345678901");
        f.put(gpu + "gpu_busy_percent", "19");
        f.put(gpu + "hwmon/hwmon4/temp1_input", "47500");
        f.put(gpu + "hwmon/hwmon4/power1_average", "41500000");
        f.put("/sys/class/drm/card1-DP-2/device/mem_info_vram_total", "99999999999");
        auto m = f.metrics.sample();
        QCOMPARE(m["gpuName"].toString(), "AMD Radeon RX 7800 XT");
        QCOMPARE(m["gpuTotal"].toLongLong(), 17163091968LL);
        QCOMPARE(m["gpuUsed"].toLongLong(), 12345678901LL);
        QCOMPARE(m["gpu"].toDouble(), 19);
        QCOMPARE(m["gpuTemp"].toDouble(), 47.5);
        QCOMPARE(m["gpuPower"].toDouble(), 41.5);

        f.put(apu + "mem_info_vram_total", "17163091968");
        m = f.metrics.sample();
        QCOMPARE(m["gpuName"].toString(), "Integrated");
        QCOMPARE(m["gpu"].toDouble(), 94);
        QCOMPARE(m["gpuTemp"].toDouble(), -1);
        f.put(apu + "power/runtime_status", "suspended");
        QCOMPARE(f.metrics.sample()["gpuName"].toString(), "AMD Radeon RX 7800 XT");
    }

    void partialGraphicsSupport() {
        Fixture f;
        const QString card = "/sys/class/drm/card0/device/";
        f.put(card + "vendor", "0x10de");
        f.put(card + "hwmon/hwmon5/temp1_input", "45250");
        f.put(card + "hwmon/hwmon5/power1_input", "15750000");
        const auto m = f.metrics.sample();
        QCOMPARE(m["gpuName"].toString(), "NVIDIA");
        QCOMPARE(m["gpuTemp"].toDouble(), 45.25);
        QCOMPARE(m["gpuPower"].toDouble(), 15.75);
        QCOMPARE(m["gpu"].toDouble(), -1);
        QCOMPARE(m["gpuUsed"].toDouble(), -1);
        QCOMPARE(m["gpuTotal"].toDouble(), -1);

        f.put(card + "vendor", "0x1002");
        QCOMPARE(gpuModel(f.root.path() + card, f.root.path()), "AMD Radeon");
        f.put(card + "product_name", "Test GPU");
        QCOMPARE(gpuModel(f.root.path() + card, f.root.path()), "Test GPU");
    }

    void invalidValuesAreUnavailable() {
        Fixture f;
        f.put("/proc/meminfo", "MemTotal: 10 kB\nMemAvailable: 20 kB\nSwapFree: 1 kB\n");
        f.put("/proc/uptime", "nan");
        f.put("/proc/cpuinfo", "model name\ncpu MHz : nan");
        f.put("/proc/loadavg", "-1 inf broken");
        f.put("/proc/stat", "cpu 123 foo 0 20\n");
        f.put("/sys/class/drm/card2/device/mem_info_vram_total", "1000");
        f.put("/sys/class/drm/card2/device/mem_info_vram_used", "1001");
        f.put("/sys/class/drm/card2/device/gpu_busy_percent", "101");
        const auto m = f.metrics.sample();
        QVERIFY(m["cpuName"].toString().isEmpty());
        for (const QString key : {"cpuMHz", "memoryUsed", "swapUsed", "uptime", "load1", "load5", "load15",
                                  "cpu", "gpu", "gpuUsed", "gpuPower"})
            QCOMPARE(m[key].toDouble(), -1);
        Metrics absent(f.root.path() + "/missing");
        const auto empty = absent.sample();
        QCOMPARE(empty.size(), 27);
        for (auto it = empty.cbegin(); it != empty.cend(); ++it) {
            if (it.key() == "cpuName" || it.key() == "gpuName")
                QVERIFY(it->toString().isEmpty());
            else if (it.key() == "cores" || it.key() == "interfaces" || it.key() == "drives")
                QVERIFY(it->toList().isEmpty());
            else
                QCOMPARE(it->toDouble(), -1);
        }
    }
};

QTEST_APPLESS_MAIN(MetricsTests)
#include "metrics_tests.moc"
