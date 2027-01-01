#pragma once

#include "theme.h"
#include <QMap>
#include <QVariantList>

// The window and desktop bar read the same preferences without changing Omarchy's theme.
class Appearance : public QObject {
    Q_OBJECT
    Q_PROPERTY(int pattern READ pattern WRITE setPattern NOTIFY changed)
    Q_PROPERTY(bool visualizer READ visualizer WRITE setVisualizer NOTIFY changed)
    Q_PROPERTY(int layout READ layout WRITE setLayout NOTIFY changed)
    Q_PROPERTY(QString selected READ selected WRITE setSelected NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QVariantList choices READ choices NOTIFY choicesChanged)
    Q_PROPERTY(QVariantMap palette READ palette NOTIFY changed)
    Q_PROPERTY(int textSize READ textSize NOTIFY changed)
    Q_PROPERTY(QString menuFont READ menuFont CONSTANT)
    Q_PROPERTY(bool saveFailed READ saveFailed NOTIFY changed)
public:
    struct Paths {
        QString installation, config, current, settings;
        static Paths desktop();
    };
    explicit Appearance(Theme &desktop, Paths paths = Paths::desktop(), QObject *parent = nullptr);
    int pattern() const { return m_pattern; }
    void setPattern(int pattern);
    bool visualizer() const { return m_visualizer; }
    void setVisualizer(bool value);
    int layout() const { return m_layout; }
    QString selected() const { return m_selected; }
    QString name() const;
    QVariantList choices();
    QVariantMap palette() const { return m_palette; }
    int textSize() const;
    QString menuFont() const;
    bool saveFailed() const { return m_saveFailed; }
    void setLayout(int index);
    void setSelected(const QString &id);
    Q_INVOKABLE void adjustText(int delta);
    static QVariantMap readableColors(const QVariantMap &colors, int layout);

signals:
    void changed();
    void choicesChanged();

private:
    void refresh(bool notify = true);
    void apply();
    void save();
    Paths m_paths;
    Theme &m_desktop;
    int m_pattern = 0;
    bool m_visualizer = true;
    int m_layout = 1;
    int m_baseSize = 16;
    int m_textDelta = 0;
    QString m_selected;
    QString m_desktopName;
    bool m_discoverThemes = false;
    QVariantList m_choices;
    QMap<QString, QVariantMap> m_available;
    QVariantMap m_palette;
    bool m_saveFailed = false;
    QFileSystemWatcher m_files;
    QTimer m_refresh;
};
