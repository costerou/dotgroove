#include "appearance.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace {
QByteArray contents(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(65536) : QByteArray();
}

QString displayName(QString id) {
    QStringList words = id.split('-', Qt::SkipEmptyParts);
    for (auto &word : words)
        word[0] = word.at(0).toUpper();
    return words.join(' ');
}

// Omarchy hides themes reserved for a different device tree.
bool available(const QString &path) {
    if (!QFileInfo::exists(path + "/hardware"))
        return true;
    QByteArray devices = contents("/proc/device-tree/compatible");
    if (devices.isEmpty())
        devices = contents("/sys/firmware/devicetree/base/compatible");
    const auto names = devices.toLower().split('\0');
    for (const auto &id : contents(path + "/hardware").toLower().split('\n'))
        if (!id.trimmed().isEmpty() && names.contains(id.trimmed()))
            return true;
    return false;
}

int shellSize(const QString &path, int defaultSize) {
    const auto lines = contents(path).split('\n');
    static const QRegularExpression entry(R"(^base-size\s*=\s*([0-9]+))");
    bool font = false;
    for (const auto &s : lines) {
        const auto line = s.split('#').first().trimmed();
        if (line.startsWith('['))
            font = line == "[font]";
        if (font) {
            const auto match = entry.match(QString::fromUtf8(line));
            if (match.hasMatch())
                return match.captured(1).toInt();
        }
    }
    return defaultSize;
}

QColor mix(QColor a, QColor b, double amount) {
    auto blend = [amount](int a, int b) { return qRound(a + amount * (b - a)); };
    return QColor(blend(a.red(), b.red()), blend(a.green(), b.green()), blend(a.blue(), b.blue()));
}

double luminance(QColor color) {
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * linear(color.redF()) + .7152 * linear(color.greenF()) + .0722 * linear(color.blueF());
}

double contrast(QColor a, QColor b) {
    double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + .05) / (std::min(x, y) + .05);
}
} // namespace

Appearance::Paths Appearance::Paths::desktop() {
    const QString home = QDir::homePath();
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    // A preview can try layouts and palettes without changing the user's choice.
    const auto settings = qEnvironmentVariableIsEmpty("OMARCHY_LOOK_SCREENSHOT")
        ? config + "/omapulse/settings.json" : QString();
    return {qEnvironmentVariable("OMARCHY_PATH", "/usr/share/omarchy"), home + "/.config/omarchy",
            home + "/.local/state/omarchy/current", settings};
}

Appearance::Appearance(Theme &desktop, Paths paths, QObject *parent)
    : QObject(parent), m_paths(std::move(paths)), m_desktop(desktop) {
    if (!m_paths.settings.isEmpty()) {
        const auto prefs = QJsonDocument::fromJson(contents(m_paths.settings)).object();
        const int pattern = prefs.value("pattern").toInt();
        m_pattern = pattern >= 0 && pattern < 5 ? pattern : 0;
        m_visualizer = prefs.value("visualizer").toBool(true);
        const int layout = prefs.value("layout").toInt(1);
        if (layout >= 0 && layout <= 2)
            m_layout = layout;
        m_textDelta = qBound(-8, prefs.value("textDelta").toInt(), 8);
        m_selected = prefs.value("theme").toString();
    }
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(100);
    connect(&m_files, &QFileSystemWatcher::directoryChanged, this, [this] { m_refresh.start(); });
    connect(&m_files, &QFileSystemWatcher::fileChanged, this, [this] { m_refresh.start(); });
    connect(&m_refresh, &QTimer::timeout, this, [this] { refresh(); });
    connect(&m_desktop, &Theme::changed, this, &Appearance::apply);
    refresh();
}

// The bar never opens the picker. Resolve only its pin, if any, until
// someone actually needs the list and its live directory watches.
QVariantList Appearance::choices() {
    if (!m_discoverThemes) {
        m_discoverThemes = true;
        refresh(false);
    }
    return m_choices;
}

void Appearance::refresh(bool notify) {
    const QString user = m_paths.config + "/themes", stock = m_paths.installation + "/themes";
    QStringList watch{m_paths.config, m_paths.current, m_paths.config + "/shell.toml",
                      m_paths.current + "/theme", m_paths.current + "/theme/shell.toml", m_paths.current + "/theme.name"};
    m_desktopName = displayName(QString::fromUtf8(contents(m_paths.current + "/theme.name")).trimmed());
    // Keep the monitor readable at a glance on a tiled desktop.
    m_baseSize = qBound(13, 4 + shellSize(m_paths.config + "/shell.toml",
                                            shellSize(m_paths.current + "/theme/shell.toml", 12)), 21);

    m_available.clear();
    for (const auto &root : {stock, user}) {
        QStringList ids;
        if (m_discoverThemes) {
            watch << root;
            ids = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        } else if (!m_selected.isEmpty() && !m_selected.startsWith('.') && !m_selected.contains('/')) {
            watch << root;
            ids << m_selected;
        }
        for (const auto &id : ids) {
            const QString dir = root + "/" + id;
            if (root == stock && !available(dir))
                continue;
            const auto path = dir + "/colors.toml";
            watch << dir << path;
            const auto colors = Theme::readThemeColors(path).colors;
            if (colors.isEmpty())
                continue;
            auto values = m_available.value(id);
            for (auto it = colors.cbegin(); it != colors.cend(); ++it)
                values.insert(it.key(), it.value());
            if (values.contains("background") && values.contains("foreground"))
                m_available.insert(id, values);
        }
    }
    QVariantList choices;
    for (auto it = m_available.cbegin(); it != m_available.cend(); ++it) {
        const auto &p = it.value();
        choices.append(QVariantMap{{"id", it.key()}, {"name", displayName(it.key())},
                       {"swatches", QVariantList{p.value("background"), p.value("accent", p.value("foreground")),
                                                p.value("yellow", p.value("foreground")), p.value("cyan", p.value("foreground"))}}});
    }
    const bool listChanged = m_choices != choices;
    m_choices = choices;
    if (!m_available.contains(m_selected))
        m_selected.clear();
    const auto previous = m_files.files() + m_files.directories();
    if (!previous.isEmpty())
        m_files.removePaths(previous);
    watch.removeDuplicates();
    watch.removeIf([](const QString &path) { return !QFileInfo::exists(path); });
    if (!watch.isEmpty())
        m_files.addPaths(watch);
    if (notify) {
        if (listChanged)
            emit choicesChanged();
        apply();
    }
}

QString Appearance::menuFont() const {
    const auto custom = qEnvironmentVariable("OMARCHY_MENU_FONT").trimmed();
    return custom.isEmpty() ? QStringLiteral("monospace") : custom;
}
QString Appearance::name() const {
    return m_selected.isEmpty() ? m_desktopName : displayName(m_selected);
}
int Appearance::textSize() const {
    return qBound(13, m_baseSize + m_textDelta, 21);
}

// Preserve each palette's hue. Only lift or darken ink as far as the least
// contrasting surface requires. The alert color also has to work on monochrome themes.
QVariantMap Appearance::readableColors(const QVariantMap &colors, int layout) {
    const auto color = [&](const QString &key, QColor fallback) {
        const auto c = colors.value(key).value<QColor>();
        return c.isValid() ? c : fallback;
    };
    const auto bg = color("background", Theme::fallbackColor("background"));
    const auto fg = color("foreground", Theme::fallbackColor("foreground"));
    const bool light = luminance(bg) > .179;
    const QColor target(light ? Qt::black : Qt::white);
    const auto raw = color("accent", fg);
    const auto surface = mix(bg, fg, .055);
    const auto selection = mix(bg, raw, .115);
    QList<QColor> backgrounds{bg, surface, selection};
    auto ink = [&](QColor c, double required = 4.6) {
        for (int i = 0; i <= 32; ++i) {
            const auto candidate = mix(c, target, i / 32.);
            if (std::all_of(backgrounds.cbegin(), backgrounds.cend(), [&](const QColor &surfaceColor) {
                return contrast(surfaceColor, candidate) >= required;
            }))
                return candidate;
        }
        return target;
    };
    const auto accent = ink(raw);
    const auto named = [&](const QString &key) {
        return ink(color("bright_" + key, color(key, raw)));
    };
    const auto gold = named("yellow"), mint = named("cyan");
    const auto lit = layout == 2 ? mint : layout == 1 ? gold : accent;
    // Match Omarchy's urgent and warning roles, even for themes that
    // intentionally use muted or monochrome hues. Tint before testing ink
    // so alert labels are checked against their actual row backgrounds.
    const auto urgent = color("red", color("bright_red", Theme::fallbackColor("red")));
    const auto caution = color("yellow", color("bright_yellow", color("orange", Theme::fallbackColor("yellow"))));
    const auto criticalBg = mix(bg, urgent, .10), warningBg = mix(bg, caution, .10);
    backgrounds << criticalBg << warningBg;
    const auto red = ink(urgent), warning = ink(caution);
    const auto bright = ink(color("bright_foreground", fg), 7.);
    return {{"bg", bg}, {"surface", surface}, {"selection", selection},
            {"fg", ink(fg)}, {"bright", bright}, {"soft", ink(mix(bg, fg, .75))},
            {"line", mix(bg, fg, .245)}, {"track", mix(bg, fg, .22)},
            {"accent", accent}, {"gold", gold}, {"mint", mint}, {"green", named("green")},
            {"lit", lit}, {"sun", mix(lit, bright, .48)}, {"light", light},
            {"critical", red}, {"warning", warning}, {"criticalBg", criticalBg}, {"warningBg", warningBg}};
}

void Appearance::apply() {
    m_palette = readableColors(m_selected.isEmpty() ? m_desktop.colors() : m_available.value(m_selected), m_layout);
    emit changed();
}

void Appearance::save() {
    if (!m_paths.settings.isEmpty()) {
        QSaveFile file(m_paths.settings);
        file.setDirectWriteFallback(false);
        const auto data = QJsonDocument(QJsonObject{{"theme", m_selected}, {"layout", m_layout},
                                                   {"textDelta", m_textDelta}, {"visualizer", m_visualizer},
                                                   {"pattern", m_pattern}}).toJson();
        m_saveFailed = !QDir().mkpath(QFileInfo(m_paths.settings).absolutePath())
                    || !file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit();
    }
    apply();
}
void Appearance::setPattern(int index) {
    if (index < 0 || index >= 5 || index == m_pattern)
        return;
    m_pattern = index;
    save();
}
void Appearance::setVisualizer(bool value) {
    if (m_visualizer == value)
        return;
    m_visualizer = value;
    save();
}
void Appearance::setLayout(int index) {
    if (index < 0 || index > 2 || index == m_layout)
        return;
    m_layout = index;
    save();
}
void Appearance::setSelected(const QString &id) {
    if (id == m_selected)
        return;
    if (!id.isEmpty()) {
        choices();
        if (!m_available.contains(id))
            return;
    }
    m_selected = id;
    save();
}
void Appearance::adjustText(int delta) {
    const int next = delta == 0 ? m_baseSize : qBound(13, textSize() + delta, 21);
    if (m_textDelta != next - m_baseSize) {
        m_textDelta = next - m_baseSize;
        save();
    }
}
