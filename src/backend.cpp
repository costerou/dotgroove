#include "backend.h"
#include "metrics.h"
#include "processes.h"
#include "sensors.h"

#include <QEventLoopLocker>
#include <QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <memory>

namespace {
struct Collectors {
    Metrics metrics;
    Processes processes;
    Sensors sensors;
};

double percent(const QVariantMap &metrics, const QString &key) {
    const auto used = metrics.value(key + "Used", -1).toDouble();
    const auto total = metrics.value(key + "Total", -1).toDouble();
    return total > 0 && used >= 0 ? 100. * used / total : -1.;
}

// Prefer the CPU package, dedicated GPU junction, and SSD composite over
// the dozens of individual channels. Alarms always take precedence.
int priority(const QVariantMap &s, const QString &gpu) {
    const auto type = s.value("type").toString();
    const auto label = s.value("label").toString().toLower();
    if (type == "cpu")
        return label == "tdie" ? 0 : label == "tctl" || label.startsWith("package") ? 1 : 2;
    if (type == "gpu") {
        const int offset = gpu == s.value("device").toString() ? 0 : 5;
        return offset + (label == "junction" ? 3 : label == "edge" ? 4 : 5);
    }
    if (type == "storage")
        return label == "composite" ? 11 : 12;
    return 13;
}
}

QVariant ProcessTable::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= count() || role != Qt::UserRole)
        return {};
    return m_rows.at(index.row());
}

void ProcessTable::replace(const QVariantList &processes) {
    m_unfiltered = processes;
    rebuild();
}

void ProcessTable::setFilter(const QString &text) {
    const QString next = text.trimmed();
    if (m_filter == next)
        return;
    m_filter = next;
    rebuild();
    emit filterChanged();
}

void ProcessTable::orderBy(const QString &key) {
    static const QStringList keys{"name", "user", "pid", "cpu", "memory", "threads", "readRate", "writeRate", "state"};
    if (!keys.contains(key))
        return;
    m_descending = m_key == key ? !m_descending : !(key == "name" || key == "user" || key == "pid" || key == "state");
    m_key = key;
    rebuild();
    emit sortChanged();
}

void ProcessTable::rebuild() {
    QList<QVariantMap> next;
    next.reserve(m_unfiltered.size());
    for (const auto &record : std::as_const(m_unfiltered)) {
        const auto p = record.toMap();
        if (m_filter.isEmpty() || p.value("name").toString().contains(m_filter, Qt::CaseInsensitive)
            || p.value("pid").toString().contains(m_filter)
            || p.value("user").toString().contains(m_filter, Qt::CaseInsensitive))
            next.append(p);
    }
    const bool stringKey = m_key == "name" || m_key == "user" || m_key == "state";
    std::sort(next.begin(), next.end(), [&](const QVariantMap &a, const QVariantMap &b) {
        const auto x = a.value(m_key), y = b.value(m_key);
        int cmp;
        if (stringKey)
            cmp = QString::compare(x.toString(), y.toString(), Qt::CaseInsensitive);
        else {
            const double xx = x.toDouble(), yy = y.toDouble();
            if ((xx < 0) != (yy < 0))
                return xx >= 0; // Unknown readings belong at the end in either direction.
            cmp = (xx > yy) - (xx < yy);
        }
        if (!cmp)
            return a.value("pid").toInt() < b.value("pid").toInt();
        return m_descending ? cmp > 0 : cmp < 0;
    });
    const int before = count(), after = next.size();
    if (before < after)
        beginInsertRows({}, before, after - 1);
    else if (before > after)
        beginRemoveRows({}, after, before - 1);
    m_rows = std::move(next);
    if (before < after)
        endInsertRows();
    else if (before > after)
        endRemoveRows();
    if (before != after)
        emit countChanged();
    if (const int same = qMin(before, after); same > 0)
        emit dataChanged(index(0), index(same - 1), {Qt::UserRole});
}

Backend::Reader Backend::systemReader() {
    auto collectors = std::make_shared<Collectors>();
    return [collectors] {
        Snapshot result;
        result.metrics = collectors->metrics.sample();
        result.sensors = collectors->sensors.sample();
        result.fans = collectors->sensors.fans();
        result.processes = collectors->processes.sample();
        return result;
    };
}

Backend::Backend(Reader source, QObject *parent)
    : QObject(parent), m_reader(source ? std::move(source) : systemReader()) {
    m_timer.setInterval(1000);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Backend::sample);
    connect(&m_worker, &QFutureWatcher<Snapshot>::finished, this, [this] {
        if (!m_timer.isActive())
            return;
        if (m_restart) {
            m_restart = false;
            sample();
            return;
        }
        accept(m_worker.result());
    });
}

void Backend::setExposed(bool visible) {
    if (visible == m_exposed)
        return;
    m_exposed = visible;
    syncTimer();
}
void Backend::setPaused(bool paused) {
    if (paused == m_paused)
        return;
    m_paused = paused;
    syncTimer();
    emit pausedChanged();
}
void Backend::syncTimer() {
    if (m_paused || !m_exposed) {
        m_timer.stop();
        m_restart = false;
        return;
    }
    m_timer.start();
    m_restart = m_worker.isRunning();
    if (!m_restart)
        sample();
}
void Backend::sample() {
    if (m_worker.isRunning())
        return;
    // Keep all procfs and driver I/O off the render thread. The task owns
    // its collectors, so a window can close safely during a slow device read.
    m_worker.setFuture(QtConcurrent::run([read = m_reader, lock = std::make_shared<QEventLoopLocker>()] {
        return read();
    }));
}

int Backend::capacityLevel(double usage) {
    return usage >= 97 ? 2 : usage >= 90 ? 1 : 0;
}

void Backend::accept(const Snapshot &sample) {
    const auto now = QDateTime::currentDateTime();
    if (m_asOf.isValid() && m_asOf.msecsTo(now) > 2500)
        m_history.clear();
    m_asOf = now;
    m_metrics = sample.metrics;
    m_metrics["processCount"] = sample.processes.size();
    m_alerts = m_highest = 0;
    m_alertPage = 1;
    for (const QString &key : {QStringLiteral("memory"), QStringLiteral("gpu"), QStringLiteral("disk"), QStringLiteral("swap")}) {
        const double usage = percent(m_metrics, key);
        const QString title = key == "gpu" ? "vram" : key;
        m_metrics[title + "Percent"] = usage;
        const int level = capacityLevel(usage);
        m_metrics[title + "Level"] = level;
        if (level) {
            ++m_alerts;
            m_alertPage = 3;
            m_highest = qMax(level, m_highest);
        }
    }
    m_fans = sample.fans;
    for (const auto &fan : std::as_const(m_fans)) {
        if (fan.toMap().value("alarm").toBool()) {
            ++m_alerts;
            if (m_highest <= 1)
                m_alertPage = 1;
            m_highest = qMax(m_highest, 1);
        }
    }
    updateSensors(sample.sensors);
    appendHistory();
    m_processes.replace(sample.processes);
    emit updated();
}

void Backend::updateSensors(const QVariantList &sensors) {
    m_sensors = sensors;
    const QString gpu = m_metrics.value("gpuName").toString();
    std::stable_sort(m_sensors.begin(), m_sensors.end(), [&](const QVariant &a, const QVariant &b) {
        const auto x = a.toMap(), y = b.toMap();
        const int l = x.value("level").toInt(), r = y.value("level").toInt();
        return l == r ? priority(x, gpu) < priority(y, gpu) : l > r;
    });
    m_summary.clear();
    QStringList seen;
    for (const auto &value : std::as_const(m_sensors)) {
        const auto row = value.toMap();
        const auto type = row.value("type").toString();
        const int level = row.value("level").toInt();
        if (level) {
            ++m_alerts;
            if (level >= m_highest)
                m_alertPage = 1;
            m_highest = qMax(m_highest, level);
        }
        if (m_summary.size() < 3 && (level || !seen.contains(type))) {
            m_summary.append(value);
            seen.append(type);
        }
    }
}

void Backend::appendHistory() {
    static const QStringList fields{"cpu", "gpu", "memoryPercent", "rxRate", "txRate", "readRate", "writeRate"};
    for (const auto &key : fields) {
        auto series = m_history.value(key).toList();
        series.append(m_metrics.value(key, -1));
        if (series.size() > 60)
            series.removeFirst();
        m_history.insert(key, series);
    }
}
