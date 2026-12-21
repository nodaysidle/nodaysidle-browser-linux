import QtQuick
import QtQuick.Controls

// The single button primitive: a 16 px glyph or a short label, a visible focus ring,
// a screen-reader name, and Enter/Space activation. Every toolbar and bar button uses it,
// so the keyboard reaches the same things the mouse does.
Rectangle {
    id: root
    property string icon: "back"
    property string label: ""
    property string accessibleName: ""
    // What pressing it will do, when the name alone does not say (read after the name).
    property string accessibleDescription: ""
    property bool active: false
    property bool bordered: false
    property bool stealFocusOnClick: false
    property int cornerRadius: 4
    property int buttonSize: 28
    signal clicked()
    // An active or pressed button sits on an accent tint, which needs its own ink.
    readonly property color inkColor: area.pressed && enabled ? theme.onTintStrong
                                                              : (active ? theme.onTintLink : theme.textStrong)

    // Implicit, so a layout that sizes the button does not cut the binding: a label that
    // changes later ("Send" to "Stop", the zoom level) still resizes it.
    implicitWidth: label.length > 0 ? labelText.implicitWidth + 24 : buttonSize
    implicitHeight: buttonSize
    radius: cornerRadius
    color: area.pressed && root.enabled
           ? Qt.alpha(theme.accent, 0.34)
           : (active ? Qt.alpha(theme.accent, 0.22)
                     : (area.containsMouse && root.enabled
                        ? (bordered ? theme.chrome : theme.surface)
                        : (bordered ? Qt.alpha(theme.chrome, 0.45) : "transparent")))
    border.width: 1
    border.color: activeFocus
                  ? theme.focusRing
                  : (active ? theme.linkText
                            : (bordered ? (area.containsMouse && root.enabled ? theme.inputBorder : theme.line) : "transparent"))

    activeFocusOnTab: root.enabled
    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName.length > 0 ? root.accessibleName : (root.label.length > 0 ? root.label : root.icon)
    Accessible.description: root.accessibleDescription
    Accessible.onPressAction: if (root.enabled) root.clicked()

    Keys.onPressed: function(event) {
        if (root.enabled && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)) {
            // Accepted first: clicked() may destroy this button's row.
            event.accepted = true;
            root.clicked();
        }
    }

    Loader {
        anchors.centerIn: parent
        width: 16
        height: 16
        active: root.label.length === 0
        sourceComponent: Component {
            Canvas {
                anchors.fill: parent
                property color ink: root.inkColor
                property string glyph: root.icon
                onInkChanged: requestPaint()
                onGlyphChanged: requestPaint()
                onPaint: {
                    var c = getContext("2d");
                    c.reset();
                    c.strokeStyle = ink;
                    c.lineWidth = 1.7;
                    c.lineCap = "round";
                    c.lineJoin = "round";
                    c.beginPath();
                    switch (glyph) {
                    case "menu":
                        for (let y of [4, 8, 12]) {
                            c.moveTo(2, y); c.lineTo(14, y);
                        }
                        break;
                    case "back":
                        c.moveTo(10, 3); c.lineTo(5, 8); c.lineTo(10, 13);
                        break;
                    case "forward":
                        c.moveTo(6, 3); c.lineTo(11, 8); c.lineTo(6, 13);
                        break;
                    case "reload":
                        c.arc(8, 8, 5, -0.25 * Math.PI, 1.25 * Math.PI);
                        c.moveTo(11.6, 1.6); c.lineTo(11.54, 4.46); c.lineTo(8.7, 4.4);
                        break;
                    case "stop":
                        c.moveTo(4, 4); c.lineTo(12, 12); c.moveTo(12, 4); c.lineTo(4, 12);
                        break;
                    case "home":
                        c.moveTo(2, 8); c.lineTo(8, 2.5); c.lineTo(14, 8);
                        c.moveTo(4, 7); c.lineTo(4, 13.5); c.lineTo(12, 13.5); c.lineTo(12, 7);
                        break;
                    case "key":
                        c.arc(4.5, 11.5, 3.2, 0, Math.PI * 2);
                        c.moveTo(7, 9); c.lineTo(14, 2); c.moveTo(11.5, 4.5); c.lineTo(13.5, 6.5);
                        break;
                    case "shield":
                        c.moveTo(8, 2.2);
                        c.lineTo(13, 4);
                        c.lineTo(13, 8);
                        c.bezierCurveTo(13, 11.2, 10.9, 13.2, 8, 14);
                        c.bezierCurveTo(5.1, 13.2, 3, 11.2, 3, 8);
                        c.lineTo(3, 4);
                        c.closePath();
                        break;
                    case "chat":
                        c.moveTo(2.5, 4.5);
                        c.quadraticCurveTo(2.5, 2.5, 4.5, 2.5);
                        c.lineTo(11.5, 2.5);
                        c.quadraticCurveTo(13.5, 2.5, 13.5, 4.5);
                        c.lineTo(13.5, 9);
                        c.quadraticCurveTo(13.5, 11, 11.5, 11);
                        c.lineTo(7, 11);
                        c.lineTo(4, 13.5);
                        c.lineTo(4.5, 11);
                        c.quadraticCurveTo(2.5, 11, 2.5, 9);
                        c.closePath();
                        break;
                    case "plus":
                        c.moveTo(8, 3); c.lineTo(8, 13); c.moveTo(3, 8); c.lineTo(13, 8);
                        break;
                    case "close":
                        c.moveTo(4.5, 4.5); c.lineTo(11.5, 11.5); c.moveTo(11.5, 4.5); c.lineTo(4.5, 11.5);
                        break;
                    case "up":
                        c.moveTo(4, 10); c.lineTo(8, 6); c.lineTo(12, 10);
                        break;
                    case "down":
                        c.moveTo(4, 6); c.lineTo(8, 10); c.lineTo(12, 6);
                        break;
                    case "volume":
                        c.moveTo(2.5, 6); c.lineTo(5.5, 6); c.lineTo(9, 3); c.lineTo(9, 13); c.lineTo(5.5, 10); c.lineTo(2.5, 10); c.closePath();
                        c.moveTo(11.3, 5.5); c.quadraticCurveTo(13.2, 8, 11.3, 10.5);
                        break;
                    case "muted":
                        c.moveTo(2.5, 6); c.lineTo(5.5, 6); c.lineTo(9, 3); c.lineTo(9, 13); c.lineTo(5.5, 10); c.lineTo(2.5, 10); c.closePath();
                        c.moveTo(11, 6); c.lineTo(14, 10); c.moveTo(14, 6); c.lineTo(11, 10);
                        break;
                    case "sliders":
                        // Three rails, each with its knob in a different place.
                        c.moveTo(2.5, 4); c.lineTo(8.2, 4); c.moveTo(11.8, 4); c.lineTo(13.5, 4);
                        c.moveTo(10, 5.8); c.arc(10, 4, 1.8, 0.5 * Math.PI, 2.5 * Math.PI);
                        c.moveTo(2.5, 8); c.lineTo(3.7, 8); c.moveTo(7.3, 8); c.lineTo(13.5, 8);
                        c.moveTo(5.5, 9.8); c.arc(5.5, 8, 1.8, 0.5 * Math.PI, 2.5 * Math.PI);
                        c.moveTo(2.5, 12); c.lineTo(7.2, 12); c.moveTo(10.8, 12); c.lineTo(13.5, 12);
                        c.moveTo(9, 13.8); c.arc(9, 12, 1.8, 0.5 * Math.PI, 2.5 * Math.PI);
                        break;
                    case "copy":
                        c.moveTo(6, 5); c.lineTo(12.5, 5); c.lineTo(12.5, 13); c.lineTo(6, 13); c.closePath();
                        c.moveTo(10, 5); c.lineTo(10, 3); c.lineTo(3.5, 3); c.lineTo(3.5, 11); c.lineTo(6, 11);
                        break;
                    }
                    c.stroke();
                }
            }
        }
    }

    Text {
        id: labelText
        anchors.centerIn: parent
        visible: root.label.length > 0
        // Some labels are saved usernames.
        textFormat: Text.PlainText
        text: root.label
        font.pixelSize: 14
        font.weight: Font.DemiBold
        color: root.inkColor
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            if (!root.enabled)
                return;
            if (root.stealFocusOnClick)
                root.forceActiveFocus();
            root.clicked();
        }
    }

    ToolTip.visible: area.containsMouse && root.accessibleName.length > 0
    ToolTip.delay: 600
    ToolTip.text: root.accessibleName
    // All tooltips share one item, and some names carry a saved username or a site.
    Component.onCompleted: {
        const tipText = ToolTip.toolTip.contentItem as Text;
        if (tipText)
            tipText.textFormat = Text.PlainText;
    }
}
