// Stick to binary units for storage, RSS, and transfer rates. Unknown data
// must look different from a genuine zero throughout the window.
function valid(v) {
    return typeof v === "number" && isFinite(v) && v >= 0
}

function number(n, digits = 0) {
    return valid(n) ? n.toLocaleString(Qt.locale(), "f", digits) : "—"
}

function percent(n) {
    return valid(n) ? number(n) + "%" : "—"
}

function bytes(n, rate = false) {
    if (!valid(n))
        return "—"
    const units = ["B", "KiB", "MiB", "GiB", "TiB", "PiB"]
    let i = 0
    while (n >= 1024 && i < units.length - 1) {
        n /= 1024
        ++i
    }
    return number(n, i && n < 100 ? 1 : 0) + " " + units[i] + (rate ? "/s" : "")
}

function capacity(used, total) {
    return valid(used) && valid(total) && total > 0 ? bytes(used) + " / " + bytes(total) : "—"
}

function temperature(v) {
    if (typeof v !== "number" || !isFinite(v))
        return "—"
    return v.toLocaleString(Qt.locale(), "f", 1) + "°C"
}

function limit(n) {
    return n > 0 ? threshold(n) : "—"
}

function threshold(n) {
    return typeof n === "number" && isFinite(n) ?
           n.toLocaleString(Qt.locale(), "f", Number.isInteger(n) ? 0 : 2) + "°C" : "—"
}

function uptime(n) {
    if (!valid(n))
        return "—"
    const d = Math.floor(n / 86400)
    const h = Math.floor(n / 3600) % 24
    const m = Math.floor(n / 60) % 60
    return d ? qsTr("%1d %2h %3m").arg(d).arg(h).arg(m) : qsTr("%1h %2m").arg(h).arg(m)
}

function peak(data) {
    return data && data.length ? Math.max(-1, ...data) : -1
}

function levelColor(p, level, base) {
    return level >= 2 ? p.critical : level === 1 ? p.warning : base
}

function levelBackground(p, level, base) {
    return level >= 2 ? p.criticalBg : level === 1 ? p.warningBg : base
}

function state(s) {
    if (s.fault)
        return qsTr("Fault")
    if (s.level === 2)
        return qsTr("Critical")
    if (s.level === 1)
        return s.low ? qsTr("Low") : s.alarm ? qsTr("Alarm") : qsTr("High")
    return s.max || s.crit || s.lowWarn !== undefined || s.lowCrit !== undefined ? qsTr("Normal") : qsTr("No limit")
}

function statusText(s) {
    return (s.level ? (s.low ? "▼ " : "▲ ") : "") + state(s)
}

function source(name) {
    switch (name) {
    case "driver": return qsTr("Driver")
    case "model": return qsTr("Manufacturer")
    case "estimate": return qsTr("Estimate")
    default: return qsTr("Unavailable")
    }
}

function sensorName(s) {
    switch (s.label) {
    case "Tdie":
    case "Tctl": return qsTr("CPU package")
    case "edge": return qsTr("GPU edge")
    case "junction": return qsTr("GPU junction")
    case "mem": return qsTr("GPU memory")
    case "Composite": return qsTr("SSD composite")
    }
    if (s.label.startsWith("Sensor "))
        return qsTr("Sensor %1").arg(s.label.slice(7))
    if (s.label.startsWith("Fan "))
        return qsTr("Fan %1").arg(s.label.slice(4))
    if (s.label.startsWith("Zone "))
        return qsTr("Zone %1").arg(s.label.slice(5))
    return s.label
}

function cpuName(s) {
    return (s || "CPU").replace(/^\s*(AMD |Intel\(R\) )/, "").replace(/ \d+-Core Processor$/, "")
}

function gpuName(s) {
    return (s || "GPU").replace(/^AMD Radeon (?=RX )/, "").replace(/^NVIDIA /, "")
}
