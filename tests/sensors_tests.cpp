#include "sensors.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

namespace {

struct Fixture {
    QTemporaryDir root;
    Sensors sensors{root.path()};

    void put(const QString &path, const QByteArray &contents) {
        QFile file(root.filePath(path));
        QVERIFY(QDir().mkpath(QFileInfo(file).path()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(contents), contents.size());
    }

    QString chip(int index, const QByteArray &name) {
        const QString dir = QString("sys/class/hwmon/hwmon%1/").arg(index);
        put(dir + "name", name);
        return dir;
    }

    QString zone(int index, const QByteArray &type, const QByteArray &value) {
        const QString dir = QString("sys/class/thermal/thermal_zone%1/").arg(index);
        put(dir + "type", type);
        put(dir + "temp", value);
        return dir;
    }
};

QVariantMap find(const QVariantList &rows, const QString &id) {
    for (const auto &item : rows) {
        const auto row = item.toMap();
        if (row.value("id") == id)
            return row;
    }
    return {};
}

} // namespace

class SensorsTests : public QObject {
    Q_OBJECT

private slots:
    void cpuModelAndLiveThresholds() {
        Fixture f;
        f.put("proc/cpuinfo", "processor : 0\nmodel name\t: AMD Ryzen 7 9700X 8-Core Processor\n");
        const auto cpu = f.chip(2, "k10temp\n");
        f.put(cpu + "temp1_label", "Tctl");
        f.put(cpu + "temp1_input", "84999");
        f.put(cpu + "temp3_label", "Tccd1");
        f.put(cpu + "temp3_input", "95000");
        auto rows = f.sensors.sample();
        QCOMPARE(rows.size(), 2);
        auto row = find(rows, "hwmon2/temp1");
        QCOMPARE(row["device"].toString(), "AMD Ryzen 7 9700X");
        QCOMPARE(row["type"].toString(), "cpu");
        QCOMPARE(row["label"].toString(), "Tctl");
        QCOMPARE(row["value"].toDouble(), 84.999);
        QCOMPARE(row["crit"].toDouble(), 95);
        QCOMPARE(row["max"].toDouble(), 85);
        QCOMPARE(row["maxSource"].toString(), "estimate");
        QCOMPARE(row["critSource"].toString(), "model");
        QCOMPARE(row["level"].toInt(), 0);
        QCOMPARE(find(rows, "hwmon2/temp3")["level"].toInt(), 2);

        f.put(cpu + "temp1_input", "85000");
        QCOMPARE(find(f.sensors.sample(), "hwmon2/temp1")["level"].toInt(), 1);
        f.put(cpu + "temp1_max", "78000");
        f.put(cpu + "temp1_crit", "84000");
        row = find(f.sensors.sample(), "hwmon2/temp1");
        QCOMPARE(row["level"].toInt(), 2);
        QCOMPARE(row["max"].toDouble(), 78);
        QCOMPARE(row["crit"].toDouble(), 84);
        QCOMPARE(row["maxSource"].toString(), "driver");
        QCOMPARE(row["critSource"].toString(), "driver");
    }

    void unknownCpuAndFaults() {
        Fixture f;
        QVERIFY(f.sensors.sample().isEmpty());
        Fixture other;
        other.put("proc/cpuinfo", "model name : AMD Ryzen 7 9700X3D 8-Core Processor\n");
        const auto path = other.chip(7, "k10temp");
        other.put(path + "temp1_input", "91000");
        other.put(path + "temp2_input", "not a reading");
        other.put(path + "temp3_input", "-273150");
        other.put(path + "temp4_input", "65535000");
        other.put(path + "temp5_input", "92000");
        other.put(path + "temp5_enable", "0");
        other.put(path + "temp6_input", "94000");
        other.put(path + "temp6_fault", "1");
        other.put(path + "temp7_input", "98765432100");
        other.put(path + "tempX_input", "94000");
        const auto rows = other.sensors.sample();
        QCOMPARE(rows.size(), 2);
        const auto row = find(rows, "hwmon7/temp1");
        QCOMPARE(row["source"].toString(), "estimate");
        QCOMPARE(row["critSource"].toString(), "unknown");
        QCOMPARE(row["crit"].toDouble(), 0);
        QCOMPARE(row["level"].toInt(), 1);
        const auto fault = find(rows, "hwmon7/temp6");
        QVERIFY(fault["fault"].toBool());
        QVERIFY(fault["alarm"].toBool());
        QVERIFY(!fault.contains("value"));
        QCOMPARE(fault["level"].toInt(), 1);
        QVERIFY(!fault["low"].toBool());
    }

    void gpuChannelsAndFan() {
        Fixture f;
        const auto gpu = f.chip(6, "amdgpu");
        f.put(gpu + "device/vendor", "0x1002");
        f.put(gpu + "device/device", "0x747e");
        f.put(gpu + "device/revision", "0xc8");
        f.put("usr/share/libdrm/amdgpu.ids", "747E, C8, AMD Radeon RX 7800 XT\n");
        f.put(gpu + "temp1_label", "edge");
        f.put(gpu + "temp1_input", "100000");
        f.put(gpu + "temp1_crit", "100000");
        f.put(gpu + "temp1_emergency", "105000");
        f.put(gpu + "temp2_label", "junction");
        f.put(gpu + "temp2_input", "100000");
        f.put(gpu + "temp2_crit", "110000");
        f.put(gpu + "temp2_crit_hyst", "-273150");
        f.put(gpu + "temp3_label", "mem");
        f.put(gpu + "temp3_input", "97500");
        f.put(gpu + "temp3_crit", "108000");
        f.put(gpu + "temp3_max", "110000");
        f.put(gpu + "fan1_input", "0");
        f.put(gpu + "fan1_enable", "0");
        f.put(gpu + "fan1_min", "500");
        f.put(gpu + "fan1_max", "3200");

        const auto integrated = f.chip(7, "amdgpu");
        f.put(integrated + "device/product_name", "AMD Radeon Graphics");
        f.put(integrated + "temp1_input", "45000");
        f.put(integrated + "temp1_label", "edge");
        auto rows = f.sensors.sample();
        QCOMPARE(rows.size(), 4);
        QCOMPARE(find(rows, "hwmon6/temp1")["device"].toString(), "AMD Radeon RX 7800 XT");
        QCOMPARE(find(rows, "hwmon6/temp1")["level"].toInt(), 2);
        QCOMPARE(find(rows, "hwmon6/temp2")["max"].toDouble(), 100);
        QCOMPARE(find(rows, "hwmon6/temp2")["level"].toInt(), 1);
        QCOMPARE(find(rows, "hwmon6/temp3")["max"].toDouble(), 98);
        QCOMPARE(find(rows, "hwmon6/temp3")["level"].toInt(), 0);
        QCOMPARE(find(rows, "hwmon7/temp1")["device"].toString(), "AMD Radeon Graphics");
        QCOMPARE(find(rows, "hwmon7/temp1")["source"].toString(), "estimate");

        QCOMPARE(f.sensors.fans().size(), 1);
        auto fan = f.sensors.fans().first().toMap();
        QCOMPARE(fan["rpm"].toInt(), 0);
        QCOMPARE(fan["min"].toInt(), 500);
        QCOMPARE(fan["max"].toInt(), 3200);
        QVERIFY(!fan["alarm"].toBool());
        f.put(gpu + "fan1_input", "invalid");
        f.put(gpu + "fan1_fault", "1");
        f.sensors.sample();
        fan = f.sensors.fans().first().toMap();
        QCOMPARE(fan["rpm"].toInt(), -1);
        QVERIFY(fan["alarm"].toBool());
        QVERIFY(fan["fault"].toBool());

        f.put(gpu + "device/power/runtime_status", "suspended");
        QCOMPARE(f.sensors.sample().size(), 1);
        QVERIFY(f.sensors.fans().isEmpty());
        f.put(gpu + "device/power/runtime_status", "active");
        QCOMPARE(f.sensors.sample().size(), 4);
    }

    void fanLimitsAndAutomaticStops() {
        Fixture f;
        const auto board = f.chip(0, "gigabyte_wmi");
        const auto channel = board + "fan2";
        f.put(channel + "_min", "500");
        f.put(channel + "_max", "2200");
        const auto check = [&](const QByteArray &reading, int rpm, bool alarm) {
            f.put(channel + "_input", reading);
            f.sensors.sample();
            const auto fan = find(f.sensors.fans(), "hwmon0/fan2");
            QCOMPARE(fan["rpm"].toInt(), rpm);
            QCOMPARE(fan["alarm"].toBool(), alarm);
        };
        check("500", 500, false);
        check("2200", 2200, false);
        check("2201", 2201, true);
        check("499", 499, true);
        check("0", 0, true);
        check("invalid", -1, false);
        check("-10", -1, false);

        f.put(board + "pwm2_enable", "2");
        check("0", 0, false);
        check("150", 150, true);
        f.put(channel + "_target", "1000");
        check("0", 0, true);
        f.put(channel + "_target", "0");
        check("0", 0, false);
        f.put(channel + "_min_alarm", "1");
        check("0", 0, true);
        f.put(channel + "_min_alarm", "0");
        f.put(channel + "_max_alarm", "1");
        check("900", 900, true);
        f.put(channel + "_max_alarm", "0");
        f.put(channel + "_enable", "0");
        check("1100", -1, false);
        f.put(channel + "_enable", "1");
        f.put(channel + "_min", "2600");
        check("2300", 2300, false); // Unusable inverted range
        f.put(channel + "_min", "65535");
        f.put(channel + "_max", "100000");
        check("300", 300, false);
        const auto fan = find(f.sensors.fans(), "hwmon0/fan2");
        QCOMPARE(fan["min"].toInt(), 0);
        QCOMPARE(fan["max"].toInt(), 0);
    }

    void storageAndAlarms() {
        Fixture f;
        const auto disk = f.chip(1, "nvme");
        f.put(disk + "device/model", "WD_BLACK SN770 1TB       \n");
        f.put(disk + "device/serial", "PRIVATE");
        f.put(disk + "temp1_label", "Composite");
        f.put(disk + "temp1_input", "83850");
        f.put(disk + "temp1_min", "-40150");
        f.put(disk + "temp1_max", "83850");
        f.put(disk + "temp1_crit", "87850");
        f.put(disk + "temp2_label", "Sensor 1");
        f.put(disk + "temp2_input", "79850");
        f.put(disk + "temp2_min", "-273150");
        f.put(disk + "temp2_max", "65261850");
        f.put(disk + "temp2_crit", "0");
        const auto rows = f.sensors.sample();
        QCOMPARE(rows.size(), 2);
        auto diskRow = find(rows, "hwmon1/temp1");
        QCOMPARE(diskRow["device"].toString(), "WD_BLACK SN770 1TB");
        QCOMPARE(diskRow["max"].toDouble(), 83.85);
        QCOMPARE(diskRow["crit"].toDouble(), 87.85);
        QCOMPARE(diskRow["lowWarn"].toDouble(), -40.15);
        QVERIFY(!diskRow.contains("lowCrit"));
        QVERIFY(!diskRow["low"].toBool());
        QCOMPARE(diskRow["source"].toString(), "driver");
        QCOMPARE(diskRow["level"].toInt(), 1);
        const auto extra = find(rows, "hwmon1/temp2");
        QCOMPARE(extra["max"].toDouble(), 80);
        QCOMPARE(extra["source"].toString(), "estimate");
        QCOMPARE(extra["level"].toInt(), 0);
        QVERIFY(!extra.contains("lowWarn"));
        QVERIFY(!extra.contains("lowCrit"));

        f.put(disk + "temp1_input", "46000");
        f.put(disk + "temp1_alarm", "2");
        diskRow = find(f.sensors.sample(), "hwmon1/temp1");
        QCOMPARE(diskRow["level"].toInt(), 1);
        QVERIFY(diskRow["alarm"].toBool());
        f.put(disk + "temp1_crit_alarm", "1");
        QCOMPARE(find(f.sensors.sample(), "hwmon1/temp1")["level"].toInt(), 2);

        f.put(disk + "device/power/runtime_status", "unsupported");
        f.put(disk + "device/device/power/runtime_status", "suspended");
        QVERIFY(f.sensors.sample().isEmpty());
    }

    void lowTemperatureBoundaries() {
        Fixture f;
        const auto channel = f.chip(0, "nvme") + "temp1";
        f.put(channel + "_min", "0");
        f.put(channel + "_lcrit", "-40150");
        f.put(channel + "_max", "83850");
        f.put(channel + "_crit", "87850");
        const auto check = [&](int milli, int level, bool low) {
            f.put(channel + "_input", QByteArray::number(milli));
            const auto row = find(f.sensors.sample(), "hwmon0/temp1");
            QVERIFY(row.contains("lowWarn"));
            QCOMPARE(row["lowWarn"].toDouble(), 0.0);
            QCOMPARE(row["lowCrit"].toDouble(), -40.15);
            QCOMPARE(row["level"].toInt(), level);
            QCOMPARE(row["low"].toBool(), low);
            QVERIFY(!row["alarm"].toBool());
        };
        check(1, 0, false);
        check(0, 1, true);
        check(-40149, 1, true);
        check(-40150, 2, true);
        check(-43000, 2, true);
        check(83850, 1, false);
        check(87850, 2, false);
    }

    void independentLowLimitsAndDriverAlarms() {
        Fixture f;
        const auto path = f.chip(0, "k10temp");
        f.put(path + "temp1_input", "12000");
        f.put(path + "temp1_lcrit", "5000");
        f.put(path + "temp2_input", "4000");
        f.put(path + "temp2_min", "5000");
        f.put(path + "temp2_lcrit", "12000"); // Inverted alarm range
        f.put(path + "temp3_input", "12000");
        f.put(path + "temp3_min", "oops");
        f.put(path + "temp3_lcrit", "-128000");
        f.put(path + "temp4_input", "22000");
        f.put(path + "temp4_min", "98000");
        f.put(path + "temp4_lcrit", "65535000");
        const auto rows = f.sensors.sample();
        QCOMPARE(rows.size(), 4);
        auto row = find(rows, "hwmon0/temp1");
        QVERIFY(!row.contains("lowWarn"));
        QCOMPARE(row["lowCrit"].toDouble(), 5);
        QCOMPARE(row["level"].toInt(), 0);
        const auto second = find(rows, "hwmon0/temp2");
        QCOMPARE(second["level"].toInt(), 1);
        QVERIFY(second["low"].toBool());
        QVERIFY(!second.contains("lowCrit"));
        for (const auto &id : {"hwmon0/temp3", "hwmon0/temp4"}) {
            const auto invalid = find(rows, id);
            QVERIFY(!invalid.contains("lowWarn"));
            QVERIFY(!invalid.contains("lowCrit"));
            QCOMPARE(invalid["level"].toInt(), 0);
        }

        f.put(path + "temp1_alarm", "1");
        f.put(path + "temp1_min_alarm", "2");
        row = find(f.sensors.sample(), "hwmon0/temp1");
        QCOMPARE(row["level"].toInt(), 1);
        QVERIFY(row["low"].toBool());
        QVERIFY(row["alarm"].toBool());
        f.put(path + "temp1_lcrit_alarm", "1");
        f.put(path + "temp1_input", "90000");
        row = find(f.sensors.sample(), "hwmon0/temp1");
        QCOMPARE(row["level"].toInt(), 2);
        QVERIFY(row["low"].toBool());
        f.put(path + "temp1_input", "invalid");
        row = find(f.sensors.sample(), "hwmon0/temp1");
        QVERIFY(!row.contains("value"));
        QVERIFY(row["alarm"].toBool());
        QCOMPARE(row["level"].toInt(), 2);
        f.put(path + "temp1_input", "90000");
        f.put(path + "temp1_crit", "90000");
        f.put(path + "temp1_lcrit_alarm", "0");
        row = find(f.sensors.sample(), "hwmon0/temp1");
        QCOMPARE(row["level"].toInt(), 2);
        QVERIFY(!row["low"].toBool());
    }

    void absentLabelsAndHotplug() {
        Fixture f;
        const auto disk = f.chip(3, "nvme");
        f.put(disk + "temp1_input", "70000");
        f.put(disk + "temp2_input", "70000");
        const auto gpu = f.chip(4, "amdgpu");
        f.put(gpu + "device/product_name", "First GPU");
        f.put(gpu + "temp2_input", "91000");
        f.put(gpu + "temp3_input", "96000");
        const auto rows = f.sensors.sample();
        QCOMPARE(find(rows, "hwmon3/temp1")["label"].toString(), "Composite");
        QCOMPARE(find(rows, "hwmon3/temp1")["level"].toInt(), 1);
        QCOMPARE(find(rows, "hwmon3/temp2")["label"].toString(), "Sensor 1");
        QCOMPARE(find(rows, "hwmon3/temp2")["level"].toInt(), 0);
        QCOMPARE(find(rows, "hwmon4/temp2")["label"].toString(), "junction");
        QCOMPARE(find(rows, "hwmon4/temp2")["level"].toInt(), 0);
        QCOMPARE(find(rows, "hwmon4/temp3")["label"].toString(), "mem");
        QCOMPARE(find(rows, "hwmon4/temp3")["level"].toInt(), 1);

        QVERIFY(QDir(f.root.filePath(gpu)).removeRecursively());
        QCOMPARE(f.sensors.sample().size(), 2);
        f.chip(4, "amdgpu");
        f.put(gpu + "device/product_name", "Replacement GPU");
        f.put(gpu + "temp1_input", "63000");
        const auto replacement = find(f.sensors.sample(), "hwmon4/temp1");
        QCOMPARE(replacement["device"].toString(), "Replacement GPU");
        QCOMPARE(replacement["label"].toString(), "edge");
    }

    void cpuPackageAndCoreOrder() {
        Fixture f;
        const auto intel = f.chip(0, "coretemp");
        f.put(intel + "temp1_input", "71000");
        f.put(intel + "temp1_label", "Package id 0");
        f.put(intel + "temp2_input", "69000");
        f.put(intel + "temp2_label", "Core 0");
        f.put(intel + "temp10_input", "68000");
        f.put(intel + "temp10_label", "Core 8");
        f.zone(5, "x86_pkg_temp", "71000");
        const auto rows = f.sensors.sample();
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows.at(0).toMap()["label"].toString(), "Package id 0");
        QCOMPARE(rows.at(1).toMap()["label"].toString(), "Core 0");
        QCOMPARE(rows.at(2).toMap()["label"].toString(), "Core 8");
    }

    void thermalMirrorsAndTripPoints() {
        Fixture f;
        const auto acpi = f.zone(0, "acpitz", "17000");
        f.put(acpi + "trip_point_0_type", "critical");
        f.put(acpi + "trip_point_0_temp", "21000");
        f.put(acpi + "trip_point_1_type", "hot");
        f.put(acpi + "trip_point_1_temp", "20000");
        const auto mirror = f.chip(0, "acpitz");
        f.put(mirror + "temp1_input", "17000");
        QVERIFY(QFile::link(f.root.filePath(acpi), f.root.filePath(mirror + "device")));

        const auto soc = f.zone(1, "cpu-thermal", "81000");
        f.put(soc + "trip_point_0_type", "active");
        f.put(soc + "trip_point_0_temp", "48000");
        f.put(soc + "trip_point_1_type", "passive");
        f.put(soc + "trip_point_1_temp", "80000");
        f.put(soc + "trip_point_2_type", "hot");
        f.put(soc + "trip_point_2_temp", "90000");
        f.put(soc + "trip_point_3_type", "critical");
        f.put(soc + "trip_point_3_temp", "100000");

        const auto rows = f.sensors.sample();
        QCOMPARE(rows.size(), 2);
        QCOMPARE(find(rows, "thermal_zone0")["source"].toString(), "unknown");
        QCOMPARE(find(rows, "thermal_zone0")["max"].toDouble(), 0);
        QCOMPARE(find(rows, "thermal_zone1")["level"].toInt(), 1);
        QCOMPARE(find(rows, "thermal_zone1")["max"].toDouble(), 80);
        QCOMPARE(find(rows, "thermal_zone1")["crit"].toDouble(), 100);

        f.put(soc + "mode", "disabled");
        QCOMPARE(f.sensors.sample().size(), 1);
    }

    void boardAndDrivetemp() {
        Fixture f;
        const auto board = f.chip(2, "gigabyte_wmi");
        f.put("sys/class/dmi/id/board_name", "B650M GAMING PLUS WIFI");
        f.put(board + "temp6_input", "57000");
        f.put(board + "fan2_input", "931");
        f.put(board + "fan2_label", "SYS_FAN");
        const auto disk = f.chip(3, "drivetemp");
        f.put(disk + "device/block/sda/stat", "123 0 123 32");
        f.put(disk + "temp1_input", "38000");
        const auto rows = f.sensors.sample();
        QCOMPARE(rows.size(), 1);
        const auto channel = rows.first().toMap();
        QCOMPARE(channel["device"].toString(), "Gigabyte B650M GAMING PLUS WIFI");
        QCOMPARE(channel["label"].toString(), "Sensor 6");
        QCOMPARE(channel["type"].toString(), "board");
        QCOMPARE(channel["source"].toString(), "unknown");
        QCOMPARE(f.sensors.fans().first().toMap()["rpm"].toInt(), 931);
        QCOMPARE(f.sensors.fans().first().toMap()["label"].toString(), "SYS_FAN");
        f.put(disk + "device/block/sda/stat", "124 0 126 33");
        QCOMPARE(f.sensors.sample().size(), 2);
        QCOMPARE(f.sensors.sample().size(), 1);
    }
};

QTEST_GUILESS_MAIN(SensorsTests)
#include "sensors_tests.moc"
