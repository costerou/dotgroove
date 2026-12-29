import QtQuick

Item {
    id: art
    property string kind: "pulse"
    property color ink: appearance.palette.lit
    property color track: appearance.palette.track
    property int variant: appearance.layout
    property real value: 0
    property var samples: []
    property real scaleMax: 100
    property real dotSize: 2

    function series() {
        if (kind !== "plot" || !samples)
            return ""
        const scale = Math.max(1, scaleMax)
        return Array.from(samples, n => n < 0 ? -1 : Math.min(100, Math.round(n / scale * 100))).join(",")
    }

    implicitWidth: 16
    implicitHeight: 16
    Accessible.ignored: true
    Image {
        anchors.fill: parent
        smooth: false
        mipmap: false
        cache: art.kind !== "plot" && art.kind !== "meter" && art.kind !== "gauge"
        sourceSize.width: Math.max(8, Math.round(art.width / art.dotSize))
        sourceSize.height: Math.max(6, Math.round(art.height / art.dotSize))
        source: "image://pixel/" + art.kind + "/" + art.variant + "/" + art.ink.toString().slice(-6)
                + "/" + art.track.toString().slice(-6) + "/" + Math.round(art.value) + "/" + art.series()
    }
}
