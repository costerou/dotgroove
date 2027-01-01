import QtQuick
import qs.Commons as Commons

// The generated host still passes its old sizing inputs. Let native widgets,
// Spaces and the tray use Style.bar's shared optical metrics unmodified.
Item {
    id: icons
    required property int size
    required property bool horizontal

    // The host template currently wires urgent to the layout decoration.
    // Scope the native indicator role to this bar, including vertical bars.
    Binding {
        target: icons.parent
        property: "urgent"
        value: Commons.Color.bar.active
    }
}
