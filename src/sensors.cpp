#include "sensors.h"
#include "gpumodel.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <optional>
#include <utility>

namespace {

QString read(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readLine(4096)).trimmed() : QString();
}

bool asserted(const QString &path) {
    return read(path).toInt() != 0;
}

QString cpuModel(const QString &root) {
    QFile file(root + "/proc/cpuinfo");
    if (file.open(QIODevice::ReadOnly)) {
        while (true) {
            const auto line = file.readLine();
            if (line.isEmpty())
                break;
            if (line.startsWith("model name")) {
                QString model = QString::fromUtf8(line).section(':', 1).simplified();
                if (!model.isEmpty())
                    return model.remove(QRegularExpression(R"( \d+-Core Processor$)"));
            }
        }
    }
    return "CPU";
}

bool suspended(const QString &path) {
    // A class device may delegate power management to its PCI/USB parent.
    for (const auto &suffix : {"/power/runtime_status", "/device/power/runtime_status",
                               "/device/device/power/runtime_status", "/device/device/../power/runtime_status"}) {
        const QString state = read(path + suffix);
        if (state == "suspended" || state == "suspending" || state == "resuming")
            return true;
    }
    return false;
}

// Reading drivetemp sends a SMART command, which can spin up an idle disk
// even if its SATA controller is active. Only sample after ordinary disk I/O.
bool driveActive(const QString &path, const QHash<QString, QString> &lastStats, QHash<QString, QString> &stats) {
    const QDir blocks(path + "/device/block");
    for (const auto &disk : blocks.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString current = read(blocks.filePath(disk + "/stat"));
        const QString previous = lastStats.value(disk);
        stats.insert(disk, current);
        if (!current.isEmpty() && !previous.isEmpty() && current != previous)
            return true;
    }
    return false;
}

QString channelLabel(const QString &chip, const QString &prefix, int number, bool isFan) {
    const QString label = read(prefix + "_label");
    if (!label.isEmpty())
        return label;
    if (isFan)
        return QString("Fan %1").arg(number);
    // Only use positional names when the kernel driver defines their meaning.
    if (chip == "amdgpu" && number >= 1 && number <= 3) {
        static const QStringList names{"edge", "junction", "mem"};
        return names[number - 1];
    }
    if (chip == "nvme" && number >= 1)
        return number == 1 ? "Composite" : QString("Sensor %1").arg(number - 1);
    return QString("Sensor %1").arg(number);
}

QString componentType(const QString &chip) {
    if (chip == "coretemp" || chip == "k10temp" || chip == "k8temp" || chip == "zenpower" ||
        chip == "x86_pkg_temp" || chip.startsWith("cpu"))
        return "cpu";
    if (chip == "amdgpu" || chip == "radeon" || chip == "nouveau" || chip == "nvidia" ||
        chip == "i915" || chip == "xe" || chip.startsWith("gpu"))
        return "gpu";
    if (chip == "nvme" || chip == "drivetemp")
        return "storage";
    if (chip == "acpitz" || chip == "gigabyte_wmi" || chip == "prom21_xhci" || chip.startsWith("asus") ||
        chip.startsWith("nct") || chip.startsWith("it87") || chip.startsWith("pch_"))
        return "board";
    return "other";
}

QString componentName(const QString &chip, const QString &path, const QString &root) {
    if (chip == "nvme" || chip == "drivetemp") {
        const QString model = read(path + "/device/model");
        return model.isEmpty() ? (chip == "nvme" ? "NVMe" : "ATA") : model;
    }
    if (chip == "gigabyte_wmi") {
        const QString board = read(root + "/sys/class/dmi/id/board_name");
        return board.isEmpty() ? "Gigabyte WMI" : "Gigabyte " + board;
    }
    if (chip == "prom21_xhci")
        return "AMD Promontory 21";
    if (chip.startsWith("r8169_"))
        return "Realtek Ethernet";
    if (chip.startsWith("mt7921_"))
        return "MediaTek Wi-Fi";
    if (chip == "acpitz")
        return "ACPI";
    const QString label = read(path + "/label");
    return label.isEmpty() ? chip : label;
}

// Reject disabled limits, impossible firmware trips and unconfigured NVMe
// thresholds (e.g. 0xffff kelvin). Never substitute *_crit_hyst for *_max.
double upperLimit(const QString &path) {
    const int milli = read(path).toInt();
    return milli >= 30000 && milli <= 125000 ? milli / 1000.0 : 0;
}

// Zero and negative values are valid lower limits. Missing or malformed
// attributes and the disabled NVMe threshold (0 kelvin) must stay absent.
std::optional<double> readTemperature(const QString &path) {
    bool ok = false;
    const int milli = read(path).toInt(&ok);
    if (!ok || milli < -50000 || milli > 150000)
        return std::nullopt;
    return milli / 1000.0;
}

struct Limits {
    double warning = 0;
    double critical = 0;
    std::optional<double> lowWarn;
    std::optional<double> lowCrit;
    int highAlarm = 0;
    int lowAlarm = 0;
    bool fault = false;
    bool alarm = false;
};

Limits hwmonLimits(const QString &prefix) {
    Limits result;
    result.warning = upperLimit(prefix + "_max");
    result.critical = upperLimit(prefix + "_crit");
    if (!result.critical)
        result.critical = upperLimit(prefix + "_emergency");

    // Lower thresholds must be plausible for a PC and leave a normal range.
    const auto lowerLimit = [&](const QString &suffix) -> std::optional<double> {
        auto value = readTemperature(prefix + suffix);
        if (!value || *value > 50 || (result.warning && *value >= result.warning)
            || (result.critical && *value >= result.critical))
            return std::nullopt;
        return value;
    };
    result.lowWarn = lowerLimit("_min");
    result.lowCrit = lowerLimit("_lcrit");
    if (result.lowWarn && result.lowCrit && *result.lowCrit > *result.lowWarn)
        result.lowCrit.reset();

    if (asserted(prefix + "_crit_alarm") || asserted(prefix + "_emergency_alarm"))
        result.highAlarm = 2;
    else if (asserted(prefix + "_max_alarm"))
        result.highAlarm = 1;
    if (asserted(prefix + "_lcrit_alarm"))
        result.lowAlarm = 2;
    else if (asserted(prefix + "_min_alarm"))
        result.lowAlarm = 1;
    result.fault = asserted(prefix + "_fault");
    result.alarm = result.fault || result.lowAlarm || result.highAlarm || asserted(prefix + "_alarm");
    return result;
}

Limits thermalLimits(const QDir &zone) {
    Limits result;
    for (const auto &file : zone.entryList({"trip_point_*_type"}, QDir::Files)) {
        const QString type = read(zone.filePath(file));
        if (type != "critical" && type != "hot" && type != "passive")
            continue;
        const double trip = upperLimit(zone.filePath(file.chopped(4) + "temp"));
        double &threshold = type == "critical" ? result.critical : result.warning;
        if (trip && (!threshold || trip < threshold))
            threshold = trip;
    }
    return result;
}

// Application warning policy only. Unknown channels have no guessed limit,
// and an estimate alone can never produce a critical state.
double advisory(const QString &type, const QString &chip, const QString &label) {
    if (type == "cpu")
        return 85;
    if (type == "gpu")
        return label == "junction" || label == "mem" ? 95 : 85;
    if (chip == "nvme")
        return label == "Composite" ? 70 : 80;
    if (chip == "drivetemp")
        return 55;
    return 0;
}

QVariantMap temperature(QVariantMap row, std::optional<double> value, Limits limits) {
    const QString type = row["type"].toString();
    QString critSource = limits.critical ? "driver" : "unknown";
    // AMD's maximum operating temperature (Tjmax) for this exact CPU:
    // https://www.amd.com/en/products/processors/desktops/ryzen/9000-series/amd-ryzen-7-9700x.html
    if (!limits.critical && type == "cpu" && row["device"] == "AMD Ryzen 7 9700X") {
        limits.critical = 95;
        critSource = "model";
    }
    QString maxSource = "driver";
    if (!limits.warning || (limits.critical && limits.warning >= limits.critical)) {
        limits.warning = limits.critical ? limits.critical - 10
                                         : advisory(type, row["driver"].toString(), row["label"].toString());
        maxSource = limits.warning ? "estimate" : "unknown";
    }

    // General alarms do not encode a direction. Keep the strongest event,
    // preferring the current reading if both directional alarms are latched.
    int high = 0, low = 0;
    if (value) {
        row["value"] = *value;
        if (limits.critical && *value >= limits.critical)
            high = 2;
        else if (limits.warning && *value >= limits.warning)
            high = 1;
        if (limits.lowCrit && *value <= *limits.lowCrit)
            low = 2;
        else if (limits.lowWarn && *value <= *limits.lowWarn)
            low = 1;
    }
    const int highLevel = std::max(high, limits.highAlarm);
    const int lowLevel = std::max(low, limits.lowAlarm);
    if (limits.lowWarn)
        row["lowWarn"] = *limits.lowWarn;
    if (limits.lowCrit)
        row["lowCrit"] = *limits.lowCrit;
    row["low"] = lowLevel > highLevel || (lowLevel == highLevel && low > high);
    row["max"] = limits.warning;
    row["crit"] = limits.critical;
    row["maxSource"] = maxSource;
    row["critSource"] = critSource;
    row["source"] = limits.critical ? critSource : maxSource;
    row["level"] = std::max({highLevel, lowLevel, int(limits.alarm)});
    row["alarm"] = limits.alarm;
    row["fault"] = limits.fault;
    return row;
}

int fanSpeed(const QString &path, int unavailable) {
    bool ok = false;
    const int value = read(path).toInt(&ok);
    return ok && value >= 0 && value < 100000 && value != 65535 ? value : unavailable;
}

QVariantMap fan(QVariantMap row, const QString &path, const QString &number) {
    const QString prefix = path + "/fan" + number;
    // AMDGPU uses fan_enable=0 for automatic control, with a valid tachometer.
    const bool amd = row["driver"] == "amdgpu";
    const bool enableOff = read(prefix + "_enable") == "0";
    const bool fault = asserted(prefix + "_fault");
    const int rpm = (!amd && enableOff) || fault ? -1 : fanSpeed(prefix + "_input", -1);
    int minimum = fanSpeed(prefix + "_min", 0);
    int maximum = fanSpeed(prefix + "_max", 0);
    if (maximum && minimum > maximum)
        minimum = maximum = 0;

    bool below = rpm >= 0 && rpm < minimum;
    if (below && rpm == 0) {
        const int target = fanSpeed(prefix + "_target", -1);
        const bool automatic = (amd && enableOff) || read(path + "/pwm" + number + "_enable").toInt() >= 2;
        if (target == 0 || (target < 0 && automatic))
            below = false;
    }
    row["rpm"] = rpm;
    row["min"] = minimum;
    row["max"] = maximum;
    row["fault"] = fault;
    row["alarm"] = fault || below || (maximum && rpm > maximum) || asserted(prefix + "_alarm")
                   || asserted(prefix + "_min_alarm") || asserted(prefix + "_max_alarm");
    return row;
}

} // namespace

QVariantList Sensors::sample() {
    QVariantList temperatures;
    m_fans.clear();
    if (m_cpu.isEmpty())
        m_cpu = cpuModel(m_root);

    // Discard disappeared devices. Do not mistake I/O during a long pause
    // for evidence that a disk is still spinning after a resume.
    const auto lastGpuNames = std::exchange(m_gpuNames, {});
    if (m_lastSample.isValid() && m_lastSample.hasExpired(5000))
        m_driveStats.clear();
    m_lastSample.start();
    const auto lastDriveStats = std::exchange(m_driveStats, {});

    const QDir sensors(m_root + "/sys/class/hwmon");
    const QDir thermal(m_root + "/sys/class/thermal");
    const auto zones = thermal.entryInfoList({"thermal_zone[0-9]*"}, QDir::Dirs);
    QSet<QString> mirrors;
    for (const auto &zone : zones)
        mirrors.insert(zone.canonicalFilePath());

    bool hasPackage = false;
    static const QRegularExpression channel(R"(^((temp|fan)([0-9]+))_input$)");
    for (const auto &dir : sensors.entryInfoList({"hwmon[0-9]*"}, QDir::Dirs)) {
        const QString path = dir.filePath();
        const QString device = path + "/device";
        const QString physical = QFileInfo(device).canonicalFilePath();
        // Thermal's hwmon adapter may combine multiple same-type zones.
        // Read each zone directly to retain the individual trip points.
        if ((!physical.isEmpty() && mirrors.contains(physical)) || suspended(path))
            continue;
        const QString chip = read(path + "/name");
        if (chip.isEmpty() || (chip == "drivetemp" && !driveActive(path, lastDriveStats, m_driveStats)))
            continue;

        const QString type = componentType(chip);
        QString name;
        if (type == "cpu") {
            name = m_cpu;
        } else if (type == "gpu") {
            const QString key = physical.isEmpty() ? device : physical;
            name = lastGpuNames.value(key);
            if (name.isEmpty())
                name = gpuModel(device, m_root);
            if (name.isEmpty())
                name = chip + " " + dir.fileName();
            m_gpuNames.insert(key, name);
        } else {
            name = componentName(chip, path, m_root);
        }

        auto files = QDir(path).entryList({"temp*_input", "fan*_input"}, QDir::Files);
        // A plain alphabetical sort places temp10 before temp2.
        std::stable_sort(files.begin(), files.end(), [](const auto &a, const auto &b) { return a.size() < b.size(); });
        for (const auto &file : std::as_const(files)) {
            const auto match = channel.match(file);
            if (!match.hasMatch())
                continue;
            const bool isFan = match.captured(2) == "fan";
            const QString prefix = path + "/" + match.captured(1);
            const QString label = channelLabel(chip, prefix, match.captured(3).toInt(), isFan);
            QVariantMap row{{"id", dir.fileName() + "/" + match.captured(1)}, {"driver", chip},
                            {"device", name}, {"type", type}, {"label", label}};
            if (isFan) {
                m_fans.append(fan(std::move(row), path, match.captured(3)));
                continue;
            }
            if (read(prefix + "_enable") == "0")
                continue;
            const Limits limits = hwmonLimits(prefix);
            const auto value = limits.fault ? std::nullopt : readTemperature(prefix + "_input");
            if (!value && !limits.alarm)
                continue;
            if (value && chip == "coretemp" && label.startsWith("Package id"))
                hasPackage = true;
            temperatures.append(temperature(std::move(row), value, limits));
        }
    }

    for (const auto &info : zones) {
        const QString path = info.filePath();
        const QString chip = read(path + "/type");
        if (chip.isEmpty() || (chip == "x86_pkg_temp" && hasPackage) || suspended(path) ||
            read(path + "/mode") == "disabled")
            continue;
        const auto value = readTemperature(path + "/temp");
        if (!value)
            continue;
        const QString type = componentType(chip);
        const QString name = type == "cpu" ? m_cpu : componentName(chip, path, m_root);
        const QString label = "Zone " + info.fileName().section("thermal_zone", 1);
        const QVariantMap row{{"id", info.fileName()}, {"driver", chip}, {"device", name},
                              {"type", type}, {"label", label}};
        temperatures.append(temperature(row, value, thermalLimits(QDir(path))));
    }

    static const QStringList order{"cpu", "gpu", "storage", "board", "other"};
    std::stable_sort(temperatures.begin(), temperatures.end(), [](const QVariant &a, const QVariant &b) {
        return order.indexOf(a.toMap().value("type").toString()) < order.indexOf(b.toMap().value("type").toString());
    });
    return temperatures;
}
