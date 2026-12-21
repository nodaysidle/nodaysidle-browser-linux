import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtWebEngine
import "safetext.js" as SafeText

// The shelf takes at most one row. Completed items stay searchable in this
// window until explicitly removed, even after the shelf is dismissed.
Item {
    id: root
    required property var entries
    signal dismiss(var item)
    signal returnFocus()
    readonly property bool opened: manager.visible
    readonly property var latest: {
        // Pending consent takes precedence over an already completed transfer.
        for (let i = entries.length - 1; i >= 0; --i) {
            if (entries[i].req && entries[i].req.state === WebEngineDownloadRequest.DownloadRequested)
                return entries[i];
        }
        return entries.length ? entries[entries.length - 1] : null;
    }
    property var hiddenRequest: null
    readonly property bool hasShelf: !!latest && !!latest.req && latest.req !== hiddenRequest
    readonly property var results: search(entries, query.text)
    implicitHeight: 40
    onEntriesChanged: hiddenRequest = null

    function search(rows, input) {
        const term = input.trim().toLowerCase();
        return rows.filter(item => item.req && (!term
            || SafeText.displayFileName(item.req.downloadFileName).toLowerCase().includes(term)
            || SafeText.cleanLabel(item.origin).toLowerCase().includes(term))).reverse();
    }

    function toggle() {
        if (opened) {
            manager.close();
            return;
        }
        query.clear();
        manager.open();
        query.forceActiveFocus();
    }

    RowLayout {
        anchors.fill: parent
        spacing: 4
        Repeater {
            model: root.hasShelf ? [root.latest] : []
            DownloadRow {
                Layout.fillWidth: true
                onDismissed: {
                    if (done)
                        root.hiddenRequest = req;
                    else
                        root.dismiss(modelData);
                }
            }
        }
        IconButton {
            label: "All (" + root.entries.length + ")"
            accessibleName: "All downloads (Ctrl+J)"
            onClicked: root.toggle()
        }
    }

    Popup {
        id: manager
        parent: Overlay.overlay
        focus: true
        padding: 14
        width: Math.min(780, parent ? parent.width - 24 : 780)
        height: Math.min(430, parent ? parent.height - 70 : 430)
        x: parent ? (parent.width - width) / 2 : 0
        y: 54
        onClosed: root.returnFocus()
        background: Rectangle {
            color: theme.chrome
            border.color: theme.line
            radius: Math.min(theme.radius, 10)
        }

        contentItem: ColumnLayout {
            spacing: 10
            RowLayout {
                Text {
                    Layout.fillWidth: true
                    color: theme.textStrong
                    text: "Downloads"
                    font.pixelSize: 17
                }
                IconButton {
                    label: "Open folder"
                    onClicked: backend.openPath(backend.downloadDir())
                }
                IconButton {
                    icon: "close"
                    accessibleName: "Close downloads"
                    onClicked: manager.close()
                }
            }
            TextField {
                id: query
                Layout.fillWidth: true
                placeholderText: "Search files or sites in this window"
                Accessible.name: placeholderText
                color: theme.textStrong
                placeholderTextColor: theme.mutedText
                background: Rectangle {
                    color: theme.surface
                    border.color: query.activeFocus ? theme.focusRing : theme.line
                    radius: Math.min(theme.radius, 6)
                }
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: manager.visible ? root.results : []
                clip: true
                spacing: 4
                ScrollBar.vertical: ScrollBar {}
                delegate: DownloadRow {
                    width: ListView.view.width - 10
                    managed: true
                    onDismissed: root.dismiss(modelData)
                }
                Text {
                    anchors.centerIn: parent
                    visible: !root.results.length
                    text: root.entries.length ? "No matching downloads" : "No downloads in this window"
                    color: theme.mutedText
                }
            }
        }
    }
}
