#pragma once

#include <QHash>
#include <QMap>
#include <QVariantMap>
#include <chrono>

// Keep one instance per sampling worker so each delta has a single baseline.
// The optional root lets tests supply a private procfs and sysfs tree.
class Metrics {
public:
    using Clock = std::chrono::steady_clock;

    explicit Metrics(const QString &root = {}) : m_root(root) {}

    // Sizes are bytes, rates are bytes/s, cpuMHz is MHz and gpuPower is watts.
    // Temperatures are degrees Celsius. Missing numeric readings are -1.
    // interfaces and drives contain named rows with cumulative byte counters
    // and interval rates. A new device has counters but no rates yet.
    QVariantMap sample() { return sampleAt(Clock::now()); }
    // Bar-only reads avoid process tables, GPU model lookups and unrelated sensors.
    double barTemperature() const;
    int barGpuLoad() const;
    QVariantMap sampleAt(Clock::time_point now);

private:
    struct Ticks {
        qint64 busy = 0;
        qint64 idle = 0;
    };
    struct Traffic {
        qint64 received;
        qint64 sent;
        QString state;
    };
    // Stable ordering keeps each device on the same row across refreshes.
    using Counters = QMap<QString, Traffic>;

    void readCpu(QVariantMap &out);
    void readGpu(QVariantMap &out);
    void readRates(QVariantMap &out, double seconds);

    QString m_root;
    QHash<QByteArray, Ticks> m_ticks;
    Counters m_network;
    Counters m_disks;
    Clock::time_point m_lastSample{};
    QHash<QString, QString> m_gpuNames;
};
