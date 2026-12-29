#pragma once

#include <QHash>
#include <QString>
#include <QVariantList>
#include <chrono>

// One instance per sampling worker. Rates require two consecutive snapshots
// of the same process. Unavailable measurements are reported as -1.
class Processes {
public:
    using Clock = std::chrono::steady_clock;

    Processes();
    Processes(QString procRoot, QString passwdPath, long ticksPerSecond, long pageSize);

    QVariantList sample() { return sampleAt(Clock::now()); }
    QVariantList sampleAt(Clock::time_point now);

private:
    struct Counters {
        qint64 start;
        qint64 userTicks;
        qint64 systemTicks;
        qint64 readBytes;
        qint64 writeBytes;
    };

    QString m_procRoot;
    QString m_passwdPath;
    long m_ticksPerSecond;
    long m_pageSize;
    Clock::time_point m_lastSample{};
    QHash<int, Counters> m_previous;
};
