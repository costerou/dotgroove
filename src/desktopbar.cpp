#include "desktopbar.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {
const QString pluginId = QStringLiteral("io.github.costerou.dotgroove");

QJsonDocument readJson(const QString &path) {
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.read(4 * 1024 * 1024));
}
} // namespace

DesktopBar::DesktopBar(QObject *parent)
    : QObject(parent), m_config(QDir::homePath() + "/.config/omarchy") {
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(75);
    connect(&m_files, &QFileSystemWatcher::directoryChanged, this, [this] { m_refresh.start(); });
    connect(&m_files, &QFileSystemWatcher::fileChanged, this, [this] { m_refresh.start(); });
    connect(&m_refresh, &QTimer::timeout, this, &DesktopBar::refresh);

    m_timeout.setSingleShot(true);
    m_timeout.setInterval(15000);
    connect(&m_timeout, &QTimer::timeout, &m_command, &QProcess::kill);
    connect(&m_command, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });
    connect(&m_command, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        finish(code == 0 && status == QProcess::NormalExit);
    });
    refresh();
}

bool DesktopBar::active() const {
    return m_selected == pluginId;
}

void DesktopBar::refresh() {
    const QString config = m_config + "/shell.json";
    const QString plugins = m_config + "/plugins";
    const QString plugin = plugins + "/" + pluginId;
    const QString manifest = plugin + "/manifest.json";
    const auto data = readJson(manifest).object();
    const auto relative = data.value("entryPoints").toObject().value("bar").toString();
    static const QRegularExpression barPath(R"(^(?:bar/|ui-[0-9a-f]{16}/)?Bar\.qml$)");
    const bool knownEntry = barPath.match(relative).hasMatch();
    const QString entry = plugin + "/" + (knownEntry ? relative : QStringLiteral("Bar.qml"));

    // Re-arm on both files and their parents. Omarchy replaces shell.json
    // atomically and a plugin update can replace the entire directory.
    const auto old = m_files.files() + m_files.directories();
    if (!old.isEmpty())
        m_files.removePaths(old);
    QString ancestor = m_config;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList paths{ancestor, m_config, config, plugins, plugin, manifest, QFileInfo(entry).absolutePath(), entry};
    if (QFileInfo(config).isSymLink())
        paths << QFileInfo(QFileInfo(config).symLinkTarget()).absolutePath();
    paths.removeDuplicates();
    for (const auto &path : paths)
        if (QFileInfo::exists(path))
            m_files.addPath(path);

    const QFileInfo bar(entry);
    const bool installed = data.value("schemaVersion").toInt() == 1 && data.value("id") == pluginId
        && data.value("kinds").toArray().contains("bar")
        && knownEntry
        && bar.isFile() && bar.isReadable();
    const auto shell = readJson(config);
    const auto selected = shell.object().value("bar").toObject().value("id").toString();
    m_readable = shell.isObject() || !QFileInfo::exists(config);
    if (installed != m_installed || selected != m_selected) {
        m_installed = installed;
        m_selected = selected;
        m_failed = false;
        emit changed();
    }
}

void DesktopBar::toggle() {
    if (busy())
        return;
    // Respect the action shown on screen if a system change arrived just
    // before the click and the file watcher's debounce is still pending.
    m_requested = !active();
    refresh();
    if (!m_readable || (m_requested && !m_installed)) {
        m_failed = true;
        emit changed();
        return;
    }
    if (active() == m_requested)
        return;

    m_failed = false;
    m_job.emplace();
    emit changed();
    m_timeout.start();
    m_command.start("omarchy", m_requested ? QStringList{"bar", "use", pluginId}
                                           : QStringList{"bar", "reset"});
}

void DesktopBar::finish(bool success) {
    m_timeout.stop();
    refresh();
    const bool applied = m_requested ? active() && installed() : m_selected.isEmpty() || m_selected == "omarchy.bar";
    m_failed = !success || !m_readable || !applied;
    m_job.reset();
    emit changed();
}
