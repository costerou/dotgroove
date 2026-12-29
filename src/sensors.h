#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QVariantList>

// Use one instance per sampling worker. Tests can supply their own /proc and
// /sys trees under root. Sampling is read-only and tolerates hotplug.
class Sensors {
public:
    explicit Sensors(const QString &root = {}) : m_root(root) {}

    // One map per readable or alarmed channel. id is the kernel channel name, device the
    // component name, label the channel label and driver the chip name.
    // type is cpu, gpu, storage, board or other. value, max (warning) and crit
    // are Celsius, with 0 denoting an unavailable limit. maxSource and
    // critSource are driver, model, estimate or unknown. source is critSource
    // when available, else maxSource. level is 0 normal, 1 warning or 2 critical.
    // lowWarn and lowCrit are optional driver limits, including 0 or negative
    // Celsius. low marks an active cold warning or critical event. alarm flags
    // a driver alarm or fault. A faulted or unreadable channel omits value.
    QVariantList sample();

    // Same identifiers as sample(), with rpm (-1 if unavailable), min/max
    // (RPM, 0 if unavailable), fault and alarm. alarm includes readings outside
    // the driver range, except a deliberate zero-RPM stop. No further I/O.
    QVariantList fans() const { return m_fans; }

private:
    QString m_root;
    QString m_cpu;
    QHash<QString, QString> m_gpuNames;
    QHash<QString, QString> m_driveStats;
    QElapsedTimer m_lastSample;
    QVariantList m_fans;
};
