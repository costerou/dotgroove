#include "processes.h"

#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <array>
#include <cerrno>
#include <fcntl.h>
#include <limits>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace {

// stat and io fit into a page. We only need the beginning of status, up to
// Uid, which precedes the potentially very long supplementary group list.
QByteArray readRecord(int directory, const char *name) {
    const int fd = ::openat(directory, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return {};
    const auto guard = qScopeGuard([fd] { ::close(fd); });
    char buffer[4096];
    ssize_t size;
    do {
        size = ::read(fd, buffer, sizeof(buffer));
    } while (size < 0 && errno == EINTR);
    return size > 0 ? QByteArray(buffer, size) : QByteArray();
}

QByteArrayView take(QByteArrayView &input, char delimiter) {
    const auto end = input.indexOf(delimiter);
    const auto field = end < 0 ? input : input.first(end);
    input = end < 0 ? QByteArrayView() : input.sliced(end + 1);
    return field;
}

QByteArrayView valueOf(QByteArrayView input, QByteArrayView key) {
    while (!input.isEmpty()) {
        const auto line = take(input, '\n');
        if (line.startsWith(key))
            return line.sliced(key.size()).trimmed();
    }
    return {};
}

qint64 number(QByteArrayView field) {
    bool valid;
    const qint64 value = field.toLongLong(&valid);
    return valid && value >= 0 ? value : -1;
}

// Keep the field numbers from proc_pid_stat(5). The command can contain
// spaces, newlines and ')' itself, so only the last ')' ends the name.
using Stat = std::array<QByteArrayView, 25>;

bool parseStat(QByteArrayView input, int pid, Stat &fields) {
    if (take(input, ' ').toInt() != pid || !input.startsWith('('))
        return false;
    const auto end = input.lastIndexOf(')');
    if (end < 1 || !input.sliced(end + 1).startsWith(' '))
        return false;
    fields[2] = input.sliced(1, end - 1);
    input = input.sliced(end + 2).trimmed();
    for (int i = 3; i <= 24; ++i)
        fields[i] = take(input, ' ');
    return fields[3].size() == 1 && !fields[22].isEmpty();
}

// Reading passwd directly avoids a potentially blocking network NSS lookup
// per unknown UID. Refresh once per scan so local account changes show up.
QHash<uint, QString> localUsers(const QString &path) {
    QHash<uint, QString> users;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return users;
    while (!file.atEnd()) {
        const auto entry = file.readLine().split(':');
        if (entry.size() < 3 || entry[0].isEmpty())
            continue;
        bool valid;
        const auto uid = entry[2].toUInt(&valid);
        if (valid && !users.contains(uid))
            users.insert(uid, QString::fromUtf8(entry[0]));
    }
    return users;
}

QString processUser(int directory, const QHash<uint, QString> &users) {
    const auto status = readRecord(directory, "status");
    // The four IDs are real, effective, saved and filesystem.
    const auto ids = valueOf(status, "Uid:").toByteArray().simplified().split(' ');
    bool valid;
    uint uid = ids.value(1).toUInt(&valid);
    if (!valid) {
        struct stat info;
        if (::fstat(directory, &info) != 0)
            return {};
        uid = info.st_uid;
    }
    const auto found = users.constFind(uid);
    return found == users.cend() ? QString::number(uid) : found.value();
}

double rate(qint64 current, qint64 previous, double seconds) {
    return previous >= 0 && current >= previous && seconds > 0 ? (current - previous) / seconds : -1.0;
}

} // namespace

Processes::Processes() : Processes("/proc", "/etc/passwd", ::sysconf(_SC_CLK_TCK), ::sysconf(_SC_PAGESIZE)) {}

Processes::Processes(QString procRoot, QString passwdPath, long ticksPerSecond, long pageSize)
    : m_procRoot(std::move(procRoot)), m_passwdPath(std::move(passwdPath)),
      m_ticksPerSecond(ticksPerSecond), m_pageSize(pageSize) {}

QVariantList Processes::sampleAt(Clock::time_point now) {
    const double seconds = std::chrono::duration<double>(now - m_lastSample).count();
    const auto users = localUsers(m_passwdPath);
    const QDir proc(m_procRoot);
    const auto entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Unsorted);
    QHash<int, Counters> current;
    QVariantList rows;
    current.reserve(entries.size());
    rows.reserve(entries.size());

    for (const auto &entry : entries) {
        const int pid = entry.toInt();
        if (pid <= 0 || entry != QString::number(pid))
            continue;
        // Hold the directory open so a PID recycled during this scan can't
        // supply another task's status or I/O counters alongside this stat.
        const int directory = ::open(QFile::encodeName(proc.filePath(entry)),
                                     O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (directory < 0)
            continue;
        const auto guard = qScopeGuard([directory] { ::close(directory); });

        const auto record = readRecord(directory, "stat");
        Stat fields;
        if (!parseStat(record, pid, fields))
            continue;
        const qint64 start = number(fields[22]);
        if (start < 0)
            continue;

        const auto io = readRecord(directory, "io");
        const Counters counters{start, number(fields[14]), number(fields[15]),
                                number(valueOf(io, "read_bytes:")), number(valueOf(io, "write_bytes:"))};
        current.insert(pid, counters);

        double cpu = -1, readRate = -1, writeRate = -1;
        const auto prev = m_previous.constFind(pid);
        if (prev != m_previous.cend() && prev->start == start) {
            const double user = rate(counters.userTicks, prev->userTicks, seconds);
            const double system = rate(counters.systemTicks, prev->systemTicks, seconds);
            if (m_ticksPerSecond > 0 && user >= 0 && system >= 0)
                cpu = (user + system) * 100.0 / m_ticksPerSecond;
            readRate = rate(counters.readBytes, prev->readBytes, seconds);
            writeRate = rate(counters.writeBytes, prev->writeBytes, seconds);
        }

        const auto pages = number(fields[24]);
        const qint64 rss = m_pageSize > 0 && pages >= 0 && pages <= std::numeric_limits<qint64>::max() / m_pageSize
                               ? pages * m_pageSize : -1;
        auto name = QString::fromUtf8(fields[2]);
        name.replace('\n', ' ').replace('\r', ' ').replace('\t', ' ');
        rows.append(QVariantMap{{"name", name},
                                {"pid", pid},
                                {"startTime", start}, // Clock ticks since boot (stat field 22).
                                {"cpu", cpu},
                                {"memory", rss},
                                {"state", QString::fromLatin1(fields[3])},
                                {"user", processUser(directory, users)},
                                {"threads", number(fields[20])},
                                {"readRate", readRate},
                                {"writeRate", writeRate}});
    }

    m_lastSample = now;
    m_previous = std::move(current);
    return rows;
}
