import QtQuick
import QtQuick.Controls

MenuItem {
    id: root
    implicitHeight: visible ? 34 : 0
    height: visible ? implicitHeight : 0
    font.pixelSize: 14

    contentItem: Text {
        // Bookmark menus show page titles.
        textFormat: Text.PlainText
        text: root.text
        font: root.font
        color: !root.enabled ? theme.mutedText : (root.highlighted ? theme.onTintStrong : theme.textStrong)
        verticalAlignment: Text.AlignVCenter
        leftPadding: 6
        rightPadding: 6
        elide: Text.ElideRight
    }

    background: Rectangle {
        color: root.highlighted ? Qt.alpha(theme.accent, 0.22) : "transparent"
        radius: Math.min(theme.radius, 6)
    }
}
