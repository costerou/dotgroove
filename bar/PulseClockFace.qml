import QtQuick
import qs.Commons

// Keep Omarchy's date, time and locale, including 12-hour clocks. Only
// separate an unambiguous date/time pair. Leave custom literals intact.
BarTime {
    required property var pulse
    required property var clock
    readonly property var parts: /^([dMy][dMy ,./-]*) ([hH]{1,2}:mm(?::ss)?(?: AP| ap)?)$/.exec(clock.activeFormat)
    mode: pulse.mode
    textSize: pulse.labelSize
    colors: pulse.colors
    family: clock.bar ? clock.bar.fontFamily : Style.font.family
    foreground: pulse.ink
    iconHeight: Math.max(Style.bar.iconCanvas, pulse.iconSize)
    day: parts ? clock.displayDate.toLocaleString(clock.formatLocale,
                    parts[1] === "dddd" && mode !== 0 ? "ddd" : parts[1]) : ""
    time: parts ? clock.displayDate.toLocaleString(clock.formatLocale, parts[2]) : clock.displayText
}
