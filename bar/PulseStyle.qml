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
    readonly property int textSize: values ? values.textSize : 16
    // A one-pixel trim, including the contents. Snap down to the pixel grid
    // instead of scaling a rendered layer and softening the text or glyphs.
    readonly property int stripHeight: textSize + 29
    readonly property int labelSize: Math.max(13, fit(textSize))
    readonly property int iconSize: fit(Math.max(16, Math.min(18, textSize)))
    function fit(px) { return Math.floor(px * stripHeight / (stripHeight + 1)) }
    readonly property var colors: values ? values.palette : ({
        bg: Commons.Color.background, surface: Commons.Color.background,
        selection: Commons.Color.background, line: Commons.Color.muted,
        fg: Commons.Color.foreground, soft: Commons.Color.foreground,
        bright: Commons.Color.foreground, lit: Commons.Color.accent, accent: Commons.Color.accent
    })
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

    function refresh() { if (debounce) debounce.restart() }
    Component.onCompleted: query.running = true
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
