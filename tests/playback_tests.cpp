#include "playback.h"

#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>
#include <cmath>
#include <limits>

class PlaybackTests : public QObject {
    Q_OBJECT

    static Playback::Frame tone(double hz, double amplitude) {
        Playback::Frame frame;
        for (size_t i = 0; i < frame.size(); ++i)
            frame[i] = float(amplitude * std::sin(6.283185307179586 * hz * i / 24000));
        return frame;
    }

private slots:
    void idleWithoutAudioService() {
        // Never connect a test to the user's actual audio session.
        QTemporaryDir runtime;
        QVERIFY(runtime.isValid());
        const auto previous = qgetenv("XDG_RUNTIME_DIR");
        const auto restore = qScopeGuard([&] {
            if (previous.isNull())
                qunsetenv("XDG_RUNTIME_DIR");
            else
                qputenv("XDG_RUNTIME_DIR", previous);
        });
        QVERIFY(qputenv("XDG_RUNTIME_DIR", runtime.path().toLocal8Bit()));
        Playback playback;
        QSignalSpy levels(&playback, &Playback::levelsChanged);
        QSignalSpy enabled(&playback, &Playback::enabledChanged);
        const QVariantList silent(16, 0.);
        QVERIFY(!playback.enabled());
        QCOMPARE(playback.levels(), silent);
        playback.setEnabled(true);
        playback.setEnabled(true);
        QVERIFY(playback.enabled());
        QCOMPARE(playback.levels(), silent);
        QCOMPARE(enabled.count(), 1);
        QVERIFY(levels.isEmpty());

        Playback::Levels active{};
        active[5] = .45;
        playback.publish(active);
        playback.publish(active);
        QCOMPARE(levels.count(), 1);
        QCOMPARE(playback.levels().at(5).toDouble(), .45);
        QSignalSpy suspended(&playback, &Playback::suspendedChanged);
        QVERIFY(playback.m_session);
        playback.setSuspended(true);
        playback.setSuspended(true);
        QVERIFY(playback.enabled());
        QVERIFY(playback.suspended());
        QVERIFY(!playback.m_session);
        QCOMPARE(playback.levels(), silent);
        QCOMPARE(levels.count(), 2);
        QCOMPARE(enabled.count(), 1);
        QCOMPARE(suspended.count(), 1);

        playback.setSuspended(false);
        QVERIFY(playback.m_session);
        QCOMPARE(playback.levels(), silent);
        playback.publish(active);
        playback.setEnabled(false);
        playback.setEnabled(false);
        QVERIFY(!playback.enabled());
        QCOMPARE(playback.levels(), silent);
        QCOMPARE(enabled.count(), 2);
        QCOMPARE(levels.count(), 4);

        playback.setSuspended(true);
        playback.setEnabled(true);
        QVERIFY(!playback.m_session);
        playback.setEnabled(false);
        playback.setSuspended(false);
        QVERIFY(!playback.m_session);
        QCOMPARE(suspended.count(), 4);
        QCOMPARE(levels.count(), 4);
    }

    void orderedBands() {
        constexpr double frequencies[] = {35, 59, 82, 129, 176, 258, 375, 516, 750, 1055, 1500, 2100,
                                          3000, 4200, 6000, 8400};
        for (size_t i = 0; i < std::size(frequencies); ++i) {
            const auto output = Playback::analyze(tone(frequencies[i], .25), {});
            QCOMPARE(std::max_element(output.begin(), output.end()) - output.begin(), qsizetype(i));
            QVERIFY(output[i] > .3 && output[i] < 1);
        }
    }

    void silenceNoiseAndInvalidSamples() {
        Playback::Frame silence{};
        const Playback::Levels zero{};
        QVERIFY(Playback::analyze(silence, zero) == zero);
        QVERIFY(Playback::analyze(tone(1234, .0007), zero) == zero);
        silence[0] = std::numeric_limits<float>::infinity();
        silence[721] = std::numeric_limits<float>::quiet_NaN();
        QVERIFY(Playback::analyze(silence, zero) == zero);
        const auto clipped = Playback::analyze(tone(700, 10000), zero);
        for (const auto value : clipped)
            QVERIFY(value >= 0 && value <= 1);
    }

    void simultaneousBandsAndSmoothDecay() {
        auto frame = tone(117, .22);
        const auto high = tone(5100, .08);
        for (size_t i = 0; i < frame.size(); ++i)
            frame[i] += high[i];
        const auto attack = Playback::analyze(frame, {});
        QVERIFY(attack[3] > attack[14] && attack[14] > .1);
        QCOMPARE(attack[9], 0.);
        const auto next = Playback::analyze(frame, attack);
        QVERIFY(next[3] > attack[3]);
        auto decay = Playback::analyze({}, next);
        QVERIFY(decay[3] < next[3] && decay[3] > 0);
        for (int i = 0; i < 20; ++i)
            decay = Playback::analyze({}, decay);
        QVERIFY(decay == Playback::Levels{});
    }
};

QTEST_GUILESS_MAIN(PlaybackTests)
#include "playback_tests.moc"
