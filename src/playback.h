#pragma once

#include <QObject>
#include <QVariantList>
#include <array>
#include <memory>

// A local output spectrum. The disabled state has no audio connection or timer.
class Playback : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QVariantList levels READ levels NOTIFY levelsChanged)

public:
    explicit Playback(QObject *parent = nullptr);
    ~Playback() override;
    bool enabled() const { return bool(m_session); }
    void setEnabled(bool enabled);
    QVariantList levels() const;

signals:
    void enabledChanged();
    void levelsChanged();

private:
    friend class PlaybackTests;
    class Session;
    using Frame = std::array<float, 2048>;
    using Levels = std::array<double, 16>;
    static Levels analyze(const Frame &samples, const Levels &previous);
    void publish(const Levels &levels);
    std::unique_ptr<Session> m_session;
    Levels m_levels{};
};
