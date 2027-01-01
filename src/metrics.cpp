#include "metrics.h"
#include "gpumodel.h"

#include <QDir>
#include <QFile>
#include <algorithm>
#include <cmath>
#include <limits>
#include <sys/statvfs.h>
#include <utility>

namespace {

QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray{};
}

qint64 number(const QByteArray &text) {
    bool ok;
    const qint64 value = text.toLongLong(&ok);
    return ok && value >= 0 ? value : -1;
}

double decimal(const QByteArray &text) {
    bool ok;
    const double value = text.toDouble(&ok);
    return ok && std::isfinite(value) && value >= 0 ? value : -1;
}

double temperature(const QString &path) {
    const qint64 milli = number(readFile(path));
    return milli >= 0 && milli <= 150000 ? milli / 1000.0 : -1;
}

double cpuTemperature(const QString &root) {
    const QDir hwmon(root + "/sys/class/hwmon");
    double hottest = -1;
    for (const QString &id : hwmon.entryList({"hwmon*"}, QDir::Dirs)) {
        const QString path = hwmon.filePath(id) + '/';
        const QByteArray chip = readFile(path + "name");
        if (chip != "k10temp" && chip != "zenpower" && chip != "coretemp" && chip != "cpu_thermal")
            continue;
        // AMD exposes Tdie as a separate sensor on parts with a Tctl offset.
        const bool die = readFile(path + "temp2_label") == "Tdie";
        double value = die ? temperature(path + "temp2_input") : -1;
        if (value < 0)
            value = temperature(path + "temp1_input");
        hottest = std::max(hottest, value);
    }
    if (hottest >= 0)
        return hottest;

    const QDir thermal(root + "/sys/class/thermal");
    for (const QString &id : thermal.entryList({"thermal_zone*"}, QDir::Dirs)) {
        const QString path = thermal.filePath(id) + '/';
        const QByteArray type = readFile(path + "type");
        if (type == "x86_pkg_temp" || type == "cpu-thermal" || type == "cpu_thermal")
            hottest = std::max(hottest, temperature(path + "temp"));
    }
    return hottest;
}

void readMemory(const QString &root, QVariantMap &out) {
    QHash<QByteArray, qint64> values;
    for (const QByteArray &line : readFile(root + "/proc/meminfo").split('\n')) {
        const auto fields = line.simplified().split(' ');
        if (fields.size() != 3 || fields[2] != "kB")
            continue;
        const qint64 kib = number(fields[1]);
        if (kib >= 0 && kib <= std::numeric_limits<qint64>::max() / 1024)
            values.insert(fields[0], kib * 1024);
    }
    const qint64 total = values.value("MemTotal:", -1);
    const qint64 available = values.value("MemAvailable:", -1);
    const qint64 swap = values.value("SwapTotal:", -1);
    const qint64 free = values.value("SwapFree:", -1);
    out["memoryTotal"] = total;
    out["memoryUsed"] = available >= 0 && available <= total ? total - available : -1;
    out["swapTotal"] = swap;
    out["swapUsed"] = free >= 0 && free <= swap ? swap - free : -1;
}

void readStorage(const QString &root, QVariantMap &out) {
    struct statvfs fs {};
    qint64 total = -1;
    qint64 used = -1;
    if (statvfs(QFile::encodeName(root + '/').constData(), &fs) == 0 && fs.f_frsize &&
        fs.f_blocks <= std::numeric_limits<qint64>::max() / fs.f_frsize && fs.f_bfree <= fs.f_blocks) {
        total = fs.f_blocks * fs.f_frsize;
        used = (fs.f_blocks - fs.f_bfree) * fs.f_frsize;
    }
    out["diskTotal"] = total;
    out["diskUsed"] = used;
}

} // namespace

void Metrics::readCpu(QVariantMap &out) {
    QString name;
    double mhz = 0;
    int clocks = 0;
    for (const QByteArray &line : readFile(m_root + "/proc/cpuinfo").split('\n')) {
        const auto colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const auto key = QByteArrayView(line).first(colon).trimmed();
        if (key == "model name" && name.isEmpty())
            name = QString::fromUtf8(line.mid(colon + 1).simplified());
        if (key == "cpu MHz") {
            const double frequency = decimal(line.mid(colon + 1));
            if (frequency > 0)
                mhz += (frequency - mhz) / ++clocks;
        }
    }
    out["cpuName"] = name;
    out["cpuMHz"] = clocks ? mhz : -1;
    out["cpuTemp"] = cpuTemperature(m_root);

    QHash<QByteArray, Ticks> current;
    QVariantList cores;
    out["cpu"] = -1;
    for (const QByteArray &line : readFile(m_root + "/proc/stat").split('\n')) {
        if (!line.startsWith("cpu"))
            continue;
        const auto fields = line.simplified().split(' ');
        const QByteArray &id = fields.first();
        if (id != "cpu" && number(id.mid(3)) < 0)
            continue;

        // The guest counters are already included in user and nice.
        Ticks ticks;
        bool valid = fields.size() >= 5;
        for (int i = 1; valid && i <= 8 && i < fields.size(); ++i) {
            const qint64 value = number(fields[i]);
            valid = value >= 0 && value <= std::numeric_limits<qint64>::max() / 8;
            if (valid)
                (i == 4 || i == 5 ? ticks.idle : ticks.busy) += value;
        }
        double percent = -1;
        if (valid) {
            current.insert(id, ticks);
            const auto previous = m_ticks.constFind(id);
            if (previous != m_ticks.cend()) {
                const qint64 busy = ticks.busy - previous->busy;
                const qint64 idle = ticks.idle - previous->idle;
                if (busy >= 0 && idle >= 0 && busy + idle > 0)
                    percent = 100.0 * busy / (busy + idle);
            }
        }
        if (id == "cpu")
            out["cpu"] = percent;
        else
            cores.append(percent);
    }
    m_ticks = std::move(current);
    out["cores"] = cores;
}

void Metrics::readRates(QVariantMap &out, double seconds) {
    // Compare only devices present at both ends of this interval. A newly
    // connected interface may already have years of traffic on its counters.
    auto rates = [&](Counters &previous, const Counters &current, const QString &in, const QString &outgoing) {
        const QString inRate = in + "Rate", outRate = outgoing + "Rate";
        const QString inBytes = in + "Bytes", outBytes = outgoing + "Bytes";
        QVariantList devices;
        double received = 0;
        double sent = 0;
        bool valid = false;
        for (auto it = current.cbegin(); it != current.cend(); ++it) {
            const auto old = previous.constFind(it.key());
            double rx = -1, tx = -1;
            if (seconds > 0 && old != previous.cend() && it->received >= old->received && it->sent >= old->sent) {
                rx = (it->received - old->received) / seconds;
                tx = (it->sent - old->sent) / seconds;
                received += rx;
                sent += tx;
                valid = true;
            }
            QVariantMap row{{"name", it.key()}, {inRate, rx}, {outRate, tx},
                            {inBytes, it->received}, {outBytes, it->sent}};
            if (!it->state.isEmpty())
                row["state"] = it->state;
            devices.append(row);
        }
        out[inRate] = valid ? received : -1;
        out[outRate] = valid ? sent : -1;
        previous = current;
        return devices;
    };

    Counters network;
    for (const QByteArray &line : readFile(m_root + "/proc/net/dev").split('\n')) {
        const auto colon = line.lastIndexOf(':');
        if (colon <= 0)
            continue;
        const QString id = QString::fromUtf8(line.left(colon).trimmed());
        if (id.isEmpty() || id == "lo" || id.contains('/') || id == "." || id == "..")
            continue;
        const auto fields = line.mid(colon + 1).simplified().split(' ');
        const qint64 rx = number(fields.value(0));
        const qint64 tx = number(fields.value(8));
        if (rx < 0 || tx < 0)
            continue;
        const auto state = readFile(m_root + "/sys/class/net/" + id + "/operstate");
        network.insert(id, {rx, tx, state == "up" || state == "down" ? QString::fromLatin1(state) : QString{}});
    }
    out["interfaces"] = rates(m_network, network, "rx", "tx");

    // /sys/block lists whole disks. Requiring a device excludes software
    // layers such as dm-crypt, RAID, loop and zram. Linux uses 512-byte sectors.
    Counters disks;
    const QDir block(m_root + "/sys/block");
    for (const QString &id : block.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString path = block.filePath(id) + '/';
        const QDir slaves(path + "slaves");
        if (!QFile::exists(path + "device") || !slaves.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty())
            continue;
        const auto fields = readFile(path + "stat").simplified().split(' ');
        const qint64 read = number(fields.value(2));
        const qint64 written = number(fields.value(6));
        constexpr qint64 maxSectors = std::numeric_limits<qint64>::max() / 512;
        if (read >= 0 && written >= 0 && read <= maxSectors && written <= maxSectors)
            disks.insert(id, {read * 512, written * 512, {}});
    }
    out["drives"] = rates(m_disks, disks, "read", "write");
}

namespace {
struct GpuSelection {
    QString device;
    qint64 total;
    int busy;
};

GpuSelection selectGpu(const QString &root) {
    const QDir drm(root + "/sys/class/drm");
    QString selected;
    qint64 total = -1;
    int busy = -1;
    for (const QString &id : drm.entryList({"card*"}, QDir::Dirs)) {
        if (number(id.mid(4).toLatin1()) < 0)
            continue;
        const QString device = drm.filePath(id) + "/device/";
        if (readFile(device + "power/runtime_status") == "suspended")
            continue;
        const qint64 vram = number(readFile(device + "mem_info_vram_total"));
        const qint64 value = number(readFile(device + "gpu_busy_percent"));
        const int load = value <= 100 ? int(value) : -1;
        // Prefer a dedicated GPU over an integrated one, then the busier card.
        if (selected.isEmpty() || vram > total || (vram == total && load > busy)) {
            selected = device;
            total = vram;
            busy = load;
        }
    }

    return {selected, total, busy};
}
} // namespace

double Metrics::barTemperature() const {
    return cpuTemperature(m_root);
}

int Metrics::barGpuLoad() const {
    return selectGpu(m_root).busy;
}

void Metrics::readGpu(QVariantMap &out) {
    const auto [selected, total, busy] = selectGpu(m_root);
    QString name;
    qint64 used = -1;
    double temp = -1;
    double power = -1;
    if (!selected.isEmpty()) {
        const QString key = QDir(selected).canonicalPath();
        if (!m_gpuNames.contains(key))
            m_gpuNames.insert(key, gpuModel(selected, m_root));
        name = m_gpuNames.value(key);

        used = number(readFile(selected + "mem_info_vram_used"));
        if (total >= 0 && used > total)
            used = -1;
        const QDir hwmon(selected + "hwmon");
        for (const QString &id : hwmon.entryList({"hwmon*"}, QDir::Dirs)) {
            const QString path = hwmon.filePath(id) + '/';
            temp = std::max(temp, temperature(path + "temp1_input"));
            qint64 microwatts = number(readFile(path + "power1_average"));
            if (microwatts < 0)
                microwatts = number(readFile(path + "power1_input"));
            if (microwatts >= 0)
                power = microwatts / 1000000.0;
        }
    }
    out["gpuName"] = name;
    out["gpuTotal"] = total;
    out["gpuUsed"] = used;
    out["gpu"] = busy;
    out["gpuTemp"] = temp;
    out["gpuPower"] = power;
}

QVariantMap Metrics::sampleAt(Clock::time_point now) {
    QVariantMap out;
    const auto loads = readFile(m_root + "/proc/loadavg").simplified().split(' ');
    out["load1"] = decimal(loads.value(0));
    out["load5"] = decimal(loads.value(1));
    out["load15"] = decimal(loads.value(2));

    out["uptime"] = decimal(readFile(m_root + "/proc/uptime").simplified().split(' ').first());
    readRates(out, std::chrono::duration<double>(now - m_lastSample).count());
    m_lastSample = now;
    readCpu(out);
    readMemory(m_root, out);
    readStorage(m_root, out);
    readGpu(out);
    return out;
}
