import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons as Commons

// One per shell, shared by all screens. The small CLI runs on changes only.
// Keeping the last good result avoids flashes when a theme is installed.
Item {
    id: style
    readonly property string home: Quickshell.env("HOME")
    readonly property string program: home + "/.local/bin/omapulse"
    readonly property string current: home + "/.local/state/omarchy/current"
    readonly property string config: home + "/.config/omarchy"
    readonly property int mode: values ? values.layout : 1
    // All layouts share the host's space and exposure checks. Only Vector
    // shows a metric without an explicit selection.
    readonly property string metric: {
        if (!helperAvailable) return "off"
        try {
            const choice = JSON.parse(telemetry.text || "{}").metric
            if (["cpu", "memory", "gpu", "temperature", "off"].includes(choice)) return choice
        } catch (error) {}
        return style.mode === 2 ? "cpu" : "off"
    }
    Commons.WatchedFile {
        id: telemetry
        path: (Quickshell.env("XDG_CONFIG_HOME") || style.home + "/.config") + "/omapulse/telemetry.json"
    }
    readonly property int textSize: values ? values.textSize : Commons.Style.font.heading
    // The CLI already includes the shell base size and the local text offset.
    // Scale the surrounding space separately, without scaling text twice.
    readonly property int labelSize: Math.max(Commons.Style.font.body, textSize - 1)
    readonly property int activityWidth: labelSize * 5 + 24
    readonly property int iconSize: Math.max(Commons.Style.bar.iconSize, labelSize)
    readonly property int stripHeight: Math.max(textSize, iconSize) + Commons.Style.space(29)

    // Keep the two sampler inputs independent of its result. Omarchy chooses
    // barForeground from these colors, with mist for busy wallpaper and its
    // own transition back to theme text while the console covers the bar.
    Binding {
        target: style.parent
        property: "themeContrastForeground"
        value: style.colors.bg
    }
    readonly property bool clearBar: !!parent && parent.transparent
    readonly property color ink: clearBar ? parent.barForeground : colors.fg
    readonly property var palette: values ? values.palette : ({
        bg: Commons.Color.bar.background, surface: Commons.Color.bar.background,
        selection: Commons.Color.bar.background, line: Commons.Color.muted,
        fg: Commons.Color.bar.text, soft: Commons.Color.bar.text,
        bright: Commons.Color.bar.text, lit: Commons.Color.accent, accent: Commons.Color.accent
    })
    readonly property QtObject colors: QtObject {
        readonly property color bg: style.palette.bg
        readonly property color fg: style.palette.fg
        readonly property bool light: !!style.palette.light
        readonly property color accent: style.palette.accent
        readonly property color active: Commons.Color.bar.active
        readonly property color surface: style.palette.surface
        readonly property color selection: style.palette.selection
        readonly property color line: style.palette.line
        readonly property color soft: style.clearBar ? style.ink : style.palette.soft
        readonly property color bright: style.clearBar ? style.ink : style.palette.bright
        readonly property color lit: style.clearBar ? style.ink : style.palette.lit
        readonly property color sun: style.clearBar ? style.ink : style.palette.sun || bright

        // A dark wash on a light wallpaper can undo the sampler's choice
        // of dark ink (and vice versa). Tint toward the opposite endpoint.
        readonly property color plate: style.clearBar && style.contrast(style.ink, fg) > style.contrast(style.ink, bg)
                                      ? fg : bg
    }
    function contrast(a, b) {
        const x = Commons.Util.luminance(a) + .05, y = Commons.Util.luminance(b) + .05
        return Math.max(x, y) / Math.min(x, y)
    }
    property var values: null
    property bool listening: false
    property var bands: []
    Process {
        id: spectrum
        command: [style.program, "--visualizer"]
        running: style.listening && !!style.values && style.values.visualizer === true
        stdout: SplitParser {
            onRead: function(data) {
                if (data.length > 1024) return
                try {
                    const frame = JSON.parse(data)
                    if (Array.isArray(frame) && frame.length === 16
                        && frame.every(v => Number.isFinite(v) && v >= 0 && v <= 1))
                        style.bands = frame
                } catch (e) { style.bands = [] }
            }
        }
        onExited: style.bands = []
    }
    readonly property string pinned: {
        try {
            const name = JSON.parse(settings.text || "{}").theme
            return typeof name === "string" && /^[a-zA-Z0-9_-]+$/.test(name) ? name : ""
        } catch (e) {
            return ""
        }
    }
    Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }
    function message(key) { return strings.t(key) }
    readonly property int pattern: values && Number.isInteger(values.pattern) ? values.pattern : 0
    function openMonitor(screenName) {
        if (!helperAvailable) return
        const args = [program, "--dropdown"]
        if (screenName) args.push(screenName)
        Commons.Util.execArgv(args)
    }

    Commons.WatchedFile {
        id: settings
        path: (Quickshell.env("XDG_CONFIG_HOME") || style.home + "/.config") + "/omapulse/settings.json"
        onTextChanged: style.refresh()
    }
    component Watch: Commons.WatchedFile {
        onTextChanged: style.refresh()
    }
    Watch { path: style.current + "/theme.generation" }
    Watch { path: style.current + "/theme/colors.toml" }
    Watch { path: style.current + "/theme/shell.toml" }
    Watch { path: style.config + "/shell.toml" }
    Watch { path: style.pinned ? style.config + "/themes/" + style.pinned + "/colors.toml" : "" }
    Watch {
        path: style.pinned ? (Quickshell.env("OMARCHY_PATH") || "/usr/share/omarchy")
                            + "/themes/" + style.pinned + "/colors.toml" : ""
    }

    // Omarchy installs the Git tree directly. Keep a working, theme-native
    // bar when the optional System Monitor companion has not been built.
    property bool helperAvailable: false
    Process {
        command: ["test", "-x", style.program]
        running: true
        onExited: function(code) {
            style.helperAvailable = code === 0
            if (style.helperAvailable) query.running = true
        }
    }
    function refresh() { if (helperAvailable && debounce) debounce.restart() }
    Timer {
        id: debounce
        interval: 100
        onTriggered: {
            if (query.running) restart()
            else query.running = true
        }
    }
    Process {
        id: query
        command: [style.program, "--bar-style"]
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const result = JSON.parse(text)
                    if (![0, 1, 2].includes(result.layout) || !Number.isInteger(result.textSize)
                            || result.textSize < 13 || result.textSize > 21
                            || !["bg", "surface", "selection", "line", "fg", "soft", "bright", "lit", "accent"]
                                .every(k => /^#[0-9a-f]{6}$/i.test(result.palette[k])))
                        throw Error("invalid values")
                    style.values = result
                } catch (error) {
                    console.warn("System Monitor could not read bar colors", error)
                }
            }
        }
    }
}
