#include "playback.h"

#include <QFileInfo>
#include <QTimer>
#include <pulse/pulseaudio.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <complex>
#include <cstring>

namespace {
constexpr int rate = 24000;
constexpr double pi = 3.14159265358979323846;
constexpr pa_usec_t interval = 40000; // One update per 40 ms audio fragment during playback.
}

// Hann-windowed radix-2 FFT. A bin spans about 11.7 Hz. Use peak amplitude
// rather than summing bins, so the wider treble bands don't amplify noise.
Playback::Levels Playback::analyze(const Frame &samples, const Levels &previous) {
    // Some applications keep playing digital silence. Once the release
    // envelope settles there is no spectrum to compute.
    if (previous == Levels{} && std::all_of(samples.begin(), samples.end(), [](float v) { return v == 0; }))
        return {};
    constexpr int n = std::tuple_size_v<Frame>;
    static const Frame window = [] {
        Frame result{};
        for (int i = 0; i < n; ++i)
            result[i] = float((1.0 - std::cos(2 * pi * i / n)) * 2 / n);
        return result;
    }();
    std::array<std::complex<double>, n> bins;
    for (int i = 0, j = 0; i < n; ++i) {
        bins[j] = std::isfinite(samples[i]) ? std::clamp(samples[i], -1.f, 1.f) * window[i] : 0;
        int bit = n / 2;
        while (bit && (j & bit)) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
    }
    for (int size = 2; size <= n; size *= 2) {
        const auto step = std::polar(1.0, -2 * pi / size);
        for (int start = 0; start < n; start += size) {
            std::complex<double> phase = 1;
            for (int i = start; i < start + size / 2; ++i) {
                const auto odd = phase * bins[i + size / 2];
                bins[i + size / 2] = bins[i] - odd;
                bins[i] += odd;
                phase *= step;
            }
        }
    }

    // Half-octave bands from sub-bass to 10 kHz. A soft knee above the
    // -54 dBFS floor keeps quiet passages and background hiss understated.
    constexpr int edges[] = {2, 4, 6, 9, 13, 18, 26, 37, 52, 74, 105, 149, 211, 299, 423, 598, 856};
    Levels result{};
    for (size_t i = 0; i < result.size(); ++i) {
        double power = 0;
        for (int k = edges[i]; k < edges[i + 1]; ++k)
            power = std::max(power, std::norm(bins[k]));
        const double db = 10 * std::log10(std::max(power, 1e-6));
        const double gain = std::clamp((db + 54) / 48, 0., 1.);
        const double target = gain * gain;
        // Catch short attacks, then release across several overlapping windows.
        const double level = previous[i] + (target - previous[i]) * (target > previous[i] ? .75 : .24);
        result[i] = level < .005 ? 0. : std::round(level * 1024) / 1024;
    }
    return result;
}

// The threaded PulseAudio loop owns all audio state. Only the 16 levels
// cross to Qt. Destroying the session discards its queued deliveries.
class Playback::Session : public QObject {
public:
    explicit Session(Playback &owner) : m_owner(owner) {
        m_retry.setSingleShot(true);
        connect(&m_retry, &QTimer::timeout, this, &Session::start);
        start();
    }
    ~Session() override { stop(); }

private:
    void start() {
        // An explicit local socket avoids remote servers, autospawn and
        // accidental connections to other sessions through PULSE_SERVER.
        const auto runtime = qgetenv("XDG_RUNTIME_DIR");
        const auto socket = runtime + "/pulse/native";
        if (!runtime.startsWith('/') || std::any_of(runtime.cbegin(), runtime.cend(), [](unsigned char c) {
                return std::isspace(c);
            }) || !QFileInfo::exists(QString::fromLocal8Bit(socket))) {
            m_retry.start(5000);
            return;
        }
        m_failed = false;
        m_loop = pa_threaded_mainloop_new();
        if (m_loop)
            m_context = pa_context_new(pa_threaded_mainloop_get_api(m_loop), "System Monitor visualizer");
        if (!m_context)
            return fail();
        pa_context_set_state_callback(m_context, contextState, this);
        if (pa_context_connect(m_context, ("unix:" + socket).constData(), PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0)
            return fail();
        m_started = pa_threaded_mainloop_start(m_loop) == 0;
        if (!m_started)
            fail();
    }

    void stop() {
        if (m_started)
            pa_threaded_mainloop_stop(m_loop);
        m_started = false;
        closeStream();
        if (m_context) {
            pa_context_set_state_callback(m_context, nullptr, nullptr);
            pa_context_disconnect(m_context);
            pa_context_unref(m_context);
            m_context = nullptr;
        }
        if (m_loop) {
            pa_threaded_mainloop_free(m_loop);
            m_loop = nullptr;
        }
        m_busy = m_pending = false;
    }

    void fail(bool routingChange = false) {
        if (m_failed)
            return;
        m_failed = true;
        // A headset unplug can terminate a fixed-route stream before the
        // new default is announced. Retry promptly, then back off on errors.
        const int delay = routingChange ? m_routeRetry : 5000;
        QMetaObject::invokeMethod(this, [this, delay] {
            stop();
            m_routeRetry = std::min(5000, 2 * delay);
            m_retry.start(delay);
            m_owner.publish({});
        }, Qt::QueuedConnection);
    }

    void submit(pa_operation *operation) {
        if (operation)
            pa_operation_unref(operation);
        else
            fail();
    }

    static void contextState(pa_context *context, void *data) {
        auto &self = *static_cast<Session *>(data);
        const auto state = pa_context_get_state(context);
        if (!PA_CONTEXT_IS_GOOD(state))
            return self.fail();
        if (state != PA_CONTEXT_READY)
            return;
        pa_context_set_subscribe_callback(context, [](pa_context *, pa_subscription_event_type_t, uint32_t, void *data) {
            static_cast<Session *>(data)->refresh();
        }, data);
        constexpr auto events = pa_subscription_mask_t(PA_SUBSCRIPTION_MASK_SERVER | PA_SUBSCRIPTION_MASK_SINK
                                                       | PA_SUBSCRIPTION_MASK_SINK_INPUT);
        self.submit(pa_context_subscribe(context, events, [](pa_context *, int success, void *data) {
            if (!success)
                static_cast<Session *>(data)->fail();
        }, data));
        self.refresh();
    }

    // Serialize discovery. A second notification invalidates the in-flight
    // result, so a rapid output change can't reinstate a stale monitor.
    void refresh() {
        if (m_busy) {
            m_pending = true;
            return;
        }
        m_busy = true;
        m_sink = PA_INVALID_INDEX;
        m_audible = false;
        submit(pa_context_get_server_info(m_context, [](pa_context *c, const pa_server_info *info, void *data) {
            auto &self = *static_cast<Session *>(data);
            if (!info || !info->default_sink_name || !*info->default_sink_name)
                return self.finish();
            self.submit(pa_context_get_sink_info_by_name(c, info->default_sink_name, sinkInfo, data));
        }, this));
    }

    static void sinkInfo(pa_context *context, const pa_sink_info *info, int end, void *data) {
        auto &self = *static_cast<Session *>(data);
        if (end) {
            if (end < 0 || self.m_sink == PA_INVALID_INDEX)
                return self.finish();
            // With PipeWire our own monitor can make the sink look RUNNING.
            // Require an independent, active playback stream on that sink.
            self.submit(pa_context_get_sink_input_info_list(context, inputInfo, data));
        } else if (info && info->state == PA_SINK_RUNNING && !info->mute && !pa_cvolume_is_muted(&info->volume)
                   && info->monitor_source != PA_INVALID_INDEX
                   && info->monitor_source_name && *info->monitor_source_name) {
            self.m_sink = info->index;
            self.m_candidate = info->monitor_source;
            self.m_candidateName = info->monitor_source_name;
        }
    }

    static void inputInfo(pa_context *, const pa_sink_input_info *info, int end, void *data) {
        auto &self = *static_cast<Session *>(data);
        if (end) {
            if (end < 0)
                self.m_audible = false;
            return self.finish();
        }
        if (info && info->sink == self.m_sink && !info->corked && !info->mute
            && (!info->has_volume || !pa_cvolume_is_muted(&info->volume))) {
            const char *role = info->proplist ? pa_proplist_gets(info->proplist, PA_PROP_MEDIA_ROLE) : nullptr;
            if (!role || (std::strcmp(role, "phone") && std::strcmp(role, "event")))
                self.m_audible = true;
        }
    }

    void finish() {
        m_busy = false;
        if (m_pending) {
            m_pending = false;
            return refresh();
        }
        if (m_audible && m_stream && m_candidate == m_monitor && m_candidateName == m_monitorName)
            return;
        closeStream();
        if (!m_audible)
            return;
        m_monitor = m_candidate;
        m_monitorName = m_candidateName;
        const pa_sample_spec spec{PA_SAMPLE_FLOAT32NE, rate, 1};
        m_stream = pa_stream_new(m_context, "Output spectrum", &spec, nullptr);
        if (!m_stream)
            return fail();
        pa_stream_set_state_callback(m_stream, streamState, this);
        // Start corked, verify the device, and forbid routing changes. Never
        // pass a null device or ask the server for its default input.
        constexpr auto flags = pa_stream_flags_t(PA_STREAM_START_CORKED | PA_STREAM_DONT_MOVE
                                                 | PA_STREAM_DONT_INHIBIT_AUTO_SUSPEND);
        constexpr uint32_t fragment = rate * sizeof(float) * interval / PA_USEC_PER_SEC;
        const pa_buffer_attr attrs{fragment * 4, UINT32_MAX, UINT32_MAX, UINT32_MAX, fragment};
        if (pa_stream_connect_record(m_stream, m_monitorName.constData(), &attrs, flags) < 0)
            fail(true);
    }

    bool correctMonitor() const {
        return pa_stream_get_device_index(m_stream) == m_monitor && m_monitorName == pa_stream_get_device_name(m_stream);
    }

    static void streamState(pa_stream *stream, void *data) {
        auto &self = *static_cast<Session *>(data);
        const auto state = pa_stream_get_state(stream);
        if (!PA_STREAM_IS_GOOD(state))
            return self.fail(true);
        if (state != PA_STREAM_READY)
            return;
        if (!self.correctMonitor())
            return self.fail();
        self.submit(pa_stream_cork(stream, 0, [](pa_stream *, int success, void *data) {
            if (!success)
                static_cast<Session *>(data)->fail(true);
        }, data));
        self.m_tick = pa_context_rttime_new(self.m_context, pa_rtclock_now() + interval, tick, data);
    }

    static void tick(pa_mainloop_api *, pa_time_event *event, const timeval *, void *data) {
        auto &self = *static_cast<Session *>(data);
        if (!self.correctMonitor())
            return self.fail();
        bool received = false;
        for (;;) {
            const void *buffer = nullptr;
            size_t bytes = 0;
            if (pa_stream_peek(self.m_stream, &buffer, &bytes) < 0)
                return self.fail();
            if (!bytes)
                break;
            auto &frame = self.m_frame;
            const size_t count = std::min(frame.size(), bytes / sizeof(float));
            const size_t retained = frame.size() - count;
            std::memmove(frame.data(), frame.data() + count, retained * sizeof(float));
            if (buffer)
                std::memcpy(frame.data() + retained, static_cast<const float *>(buffer) + bytes / sizeof(float) - count,
                            count * sizeof(float));
            else
                std::fill(frame.begin() + retained, frame.end(), 0);
            received = true;
            if (pa_stream_drop(self.m_stream) < 0)
                return self.fail();
        }
        if (received)
            self.m_routeRetry = 150;
        else
            self.m_frame.fill(0);
        self.deliver(analyze(self.m_frame, self.m_levels));
        pa_context_rttime_restart(self.m_context, event, pa_rtclock_now() + interval);
    }

    void deliver(const Levels &levels) {
        if (m_levels == levels)
            return;
        m_levels = levels;
        QMetaObject::invokeMethod(this, [this, levels] { m_owner.publish(levels); }, Qt::QueuedConnection);
    }

    void closeStream() {
        if (m_tick) {
            pa_threaded_mainloop_get_api(m_loop)->time_free(m_tick);
            m_tick = nullptr;
        }
        if (m_stream) {
            pa_stream_set_state_callback(m_stream, nullptr, nullptr);
            pa_stream_disconnect(m_stream);
            pa_stream_unref(m_stream);
            m_stream = nullptr;
        }
        m_frame.fill(0);
        deliver({});
    }

    Playback &m_owner;
    QTimer m_retry;
    int m_routeRetry = 150;
    pa_threaded_mainloop *m_loop = nullptr;
    pa_context *m_context = nullptr;
    pa_stream *m_stream = nullptr;
    pa_time_event *m_tick = nullptr;
    bool m_started = false, m_failed = false;
    bool m_busy = false, m_pending = false, m_audible = false;
    uint32_t m_sink = PA_INVALID_INDEX, m_candidate = PA_INVALID_INDEX, m_monitor = PA_INVALID_INDEX;
    QByteArray m_candidateName, m_monitorName;
    Frame m_frame{};
    Levels m_levels{};
};

Playback::Playback(QObject *parent) : QObject(parent) {}
Playback::~Playback() = default;

void Playback::setEnabled(bool enabled) {
    if (enabled == this->enabled())
        return;
    m_enabled = enabled;
    updateSession();
    emit enabledChanged();
}

void Playback::setSuspended(bool suspended) {
    if (suspended == m_suspended)
        return;
    m_suspended = suspended;
    updateSession();
    emit suspendedChanged();
}

void Playback::updateSession() {
    // Preserve the preference while releasing the stream, retry timer and
    // queued frames. A fresh session rediscovers the default output.
    if (m_enabled && !m_suspended)
        m_session = std::make_unique<Session>(*this);
    else {
        m_session.reset();
        publish({});
    }
}

QVariantList Playback::levels() const {
    QVariantList result;
    result.reserve(m_levels.size());
    for (double level : m_levels)
        result.append(level);
    return result;
}

void Playback::publish(const Levels &levels) {
    if (levels != m_levels) {
        m_levels = levels;
        emit levelsChanged();
    }
}
