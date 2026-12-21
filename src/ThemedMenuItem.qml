import QtQuick
import QtQuick.Controls

MenuItem {
    id: root
    property string hint: ""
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
        rightPadding: hintText.visible ? hintText.implicitWidth + 18 : 6
        elide: Text.ElideRight

        Text {
            id: hintText
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            visible: root.hint.length > 0
            text: root.hint
            textFormat: Text.PlainText
            font: root.font
            color: root.highlighted ? theme.onTintMuted : theme.mutedText
        }
    }

    background: Rectangle {
        color: root.highlighted ? Qt.alpha(theme.accent, 0.22) : "transparent"
        radius: Math.min(theme.radius, 6)
    }
}
