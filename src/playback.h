#pragma once

#include <QObject>
#include <QVariantList>
#include <array>
#include <memory>

// A local output spectrum. The disabled state has no audio connection or timer.
class Playback : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool suspended READ suspended WRITE setSuspended NOTIFY suspendedChanged)
    Q_PROPERTY(QVariantList levels READ levels NOTIFY levelsChanged)

public:
    explicit Playback(QObject *parent = nullptr);
    ~Playback() override;
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool suspended() const { return m_suspended; }
    void setSuspended(bool suspended);
    QVariantList levels() const;

signals:
    void enabledChanged();
    void suspendedChanged();
    void levelsChanged();

private:
    friend class PlaybackTests;
    class Session;
    using Frame = std::array<float, 2048>;
    using Levels = std::array<double, 16>;
    static Levels analyze(const Frame &samples, const Levels &previous);
    void updateSession();
    bool m_enabled = false;
    bool m_suspended = false;
    void publish(const Levels &levels);
    std::unique_ptr<Session> m_session;
    Levels m_levels{};
};
