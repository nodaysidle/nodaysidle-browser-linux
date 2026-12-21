import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import "safetext.js" as SafeText

// The parent tab keeps ownership. Only the page's visual parent changes.
Window {
    id: popout
    property var page: null
    readonly property alias surface: holder
    signal returnRequested()
    width: 900
    height: 680
    color: theme.background
    title: page ? page.title + " | nodaysidle" : "nodaysidle"
    onClosing: returnRequested()
    Shortcut {
        sequences: ["Ctrl+W", "Ctrl+Alt+O"]
        enabled: popout.activeFocusItem !== null
        onActivated: popout.returnRequested()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 6
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: popout.page ? SafeText.cleanLabel(popout.page.url.toString()) : ""
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: theme.textStrong
            }
            IconButton {
                label: "Return to tab"
                active: true
                onClicked: popout.returnRequested()
            }
        }
        Item {
            id: holder
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
}
