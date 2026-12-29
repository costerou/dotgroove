#pragma once

#include <QEventLoopLocker>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QTimer>
#include <optional>

// Omarchy owns the bar configuration. Follow its selection even when another
// app or the command line changes it while this window is open.
class DesktopBar : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)

public:
    explicit DesktopBar(QObject *parent = nullptr);
    bool installed() const { return m_installed; }
    bool active() const;
    bool busy() const { return m_job.has_value(); }
    bool failed() const { return m_failed; }
    Q_INVOKABLE void toggle();

signals:
    void changed();

private:
    void refresh();
    void finish(bool success);

    const QString m_config;
    bool m_installed = false;
    QString m_selected;
    bool m_readable = false;
    bool m_requested = false;
    bool m_failed = false;
    QFileSystemWatcher m_files;
    QTimer m_refresh, m_timeout;
    QProcess m_command;
    std::optional<QEventLoopLocker> m_job;
};
