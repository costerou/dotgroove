#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QFutureWatcher>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

// Keep the list's scroll position on refresh. A model reset would jump to
// the first process every second, even while the user is reading a row.
class ProcessTable : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString sortKey READ sortKey NOTIFY sortChanged)
    Q_PROPERTY(bool descending READ descending NOTIFY sortChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    using QAbstractListModel::QAbstractListModel;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "reading"}}; }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    int count() const { return m_rows.size(); }
    QString sortKey() const { return m_key; }
    QString filter() const { return m_filter; }
    bool descending() const { return m_descending; }
    void replace(const QVariantList &processes);
    void setFilter(const QString &text);
    Q_INVOKABLE void orderBy(const QString &key);

signals:
    void sortChanged();
    void filterChanged();
    void countChanged();

private:
    void rebuild();
    QList<QVariantMap> m_rows;
    QVariantList m_unfiltered;
    QString m_key = "cpu";
    bool m_descending = true;
    QString m_filter;
};

struct Snapshot {
    QVariantMap metrics;
    QVariantList sensors;
    QVariantList fans;
    QVariantList processes;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap metrics READ metrics NOTIFY updated)
    Q_PROPERTY(QVariantMap history READ history NOTIFY updated)
    Q_PROPERTY(QVariantList sensors READ sensors NOTIFY updated)
    Q_PROPERTY(QVariantList summary READ summary NOTIFY updated)
    Q_PROPERTY(QVariantList fans READ fans NOTIFY updated)
    Q_PROPERTY(ProcessTable *processes READ processes CONSTANT)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY updated)
    Q_PROPERTY(QDateTime asOf READ asOf NOTIFY updated)
    Q_PROPERTY(int alertCount READ alertCount NOTIFY updated)
    Q_PROPERTY(int highestLevel READ highestLevel NOTIFY updated)
    Q_PROPERTY(int alertPage READ alertPage NOTIFY updated)
public:
    using Reader = std::function<Snapshot()>;
    explicit Backend(Reader source = {}, QObject *parent = nullptr);
    QVariantMap metrics() const { return m_metrics; }
    QVariantMap history() const { return m_history; }
    QVariantList sensors() const { return m_sensors; }
    QVariantList summary() const { return m_summary; }
    QVariantList fans() const { return m_fans; }
    ProcessTable *processes() { return &m_processes; }
    bool paused() const { return m_paused; }
    bool ready() const { return m_asOf.isValid(); }
    QDateTime asOf() const { return m_asOf; }
    int alertCount() const { return m_alerts; }
    int highestLevel() const { return m_highest; }
    int alertPage() const { return m_alertPage; }
    void setPaused(bool paused);
    void setExposed(bool visible);
    void accept(const Snapshot &sample);
    static Reader systemReader();
    static int capacityLevel(double percent);

signals:
    void updated();
    void pausedChanged();

private:
    void sample();
    void syncTimer();
    void updateSensors(const QVariantList &sensors);
    void appendHistory();
    Reader m_reader;
    QTimer m_timer;
    QFutureWatcher<Snapshot> m_worker;
    bool m_exposed = false;
    bool m_paused = false;
    bool m_restart = false;
    QVariantMap m_metrics, m_history;
    QVariantList m_sensors, m_summary, m_fans;
    ProcessTable m_processes;
    int m_alerts = 0, m_highest = 0, m_alertPage = 1;
    QDateTime m_asOf;
};
