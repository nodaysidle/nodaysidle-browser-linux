import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Ctrl+K: find an open tab by its title or address and go to it. Every word typed has to
// appear in the title or the address; tabs whose title starts with the first word come first,
// the rest keep their order on the strip. Enter goes, Ctrl+W or Shift+Delete closes the
// highlighted tab and keeps the list open, Escape (handled by the window) closes it.
Popup {
    id: root

    required property ListModel tabs
    required property int currentIndex
    property int cornerRadius: 8

    signal activate(int index)
    signal closeTab(int index)

    property var matches: []
    property int selected: 0

    modal: false
    focus: true
    padding: 6
    width: Math.min(520, (parent ? parent.width : 520) - 24)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: 56
    closePolicy: Popup.CloseOnPressOutside

    function openSwitcher() {
        query.text = "";
        refresh();
        // With nothing typed the active tab is highlighted, so Down picks its neighbour.
        selected = Math.max(0, matches.findIndex(m => m.index === currentIndex));
        open();
        query.forceActiveFocus();
        list.positionViewAtIndex(selected, ListView.Contain);
    }

    function refresh() {
        const words = query.text.toLowerCase().split(/\s+/).filter(w => w.length > 0);
        const first = [];
        const rest = [];
        for (let i = 0; i < tabs.count; ++i) {
            const tab = tabs.get(i);
            const title = (tab.title || "").toLowerCase();
            const url = (tab.url || "").toLowerCase();
            if (!words.every(w => title.includes(w) || url.includes(w)))
                continue;
            const row = { index: i, title: tab.title || tab.url, url: tab.url, icon: tab.icon || "",
                          audible: tab.audible === true, muted: tab.muted === true };
            (words.length > 0 && title.startsWith(words[0]) ? first : rest).push(row);
        }
        matches = first.concat(rest);
        selected = Math.min(selected, Math.max(0, matches.length - 1));
    }

    function move(step) {
        if (matches.length === 0)
            return;
        selected = (selected + step + matches.length) % matches.length;
        list.positionViewAtIndex(selected, ListView.Contain);
    }

    function go(row) {
        if (row < 0 || row >= matches.length)
            return;
        const target = matches[row].index;
        close();
        activate(target);
    }

    function closeSelected() {
        if (selected < 0 || selected >= matches.length)
            return;
        closeTab(matches[selected].index);
        // Indices after the closed tab moved down by one: build the list again from the model.
        refresh();
    }

    Connections {
        target: root.tabs
        enabled: root.visible
        function onCountChanged() { root.refresh(); }
    }

    background: Rectangle {
        color: theme.surface
        border.color: theme.line
        radius: root.cornerRadius
    }

    contentItem: ColumnLayout {
        spacing: 6

        TextField {
            id: query
            Layout.fillWidth: true
            placeholderText: "Find an open tab"
            placeholderTextColor: theme.mutedText
            color: theme.textStrong
            selectedTextColor: theme.accentForeground
            selectionColor: theme.accent
            font.pixelSize: 13
            Accessible.name: "Find an open tab by title or address"
            background: Rectangle {
                color: theme.background
                border.color: query.activeFocus ? theme.focusRing : theme.inputBorder
                border.width: query.activeFocus ? 2 : 1
                radius: Math.min(root.cornerRadius, 6)
            }
            onTextChanged: {
                root.selected = 0;
                root.refresh();
            }
            Keys.onPressed: function(event) {
                if (event.key === Qt.Key_Down || (event.key === Qt.Key_Tab && !(event.modifiers & Qt.ShiftModifier))) {
                    root.move(1);
                    event.accepted = true;
                } else if (event.key === Qt.Key_Up || event.key === Qt.Key_Backtab) {
                    root.move(-1);
                    event.accepted = true;
                } else if (event.key === Qt.Key_PageDown) {
                    root.move(Math.min(8, root.matches.length - 1 - root.selected));
                    event.accepted = true;
                } else if (event.key === Qt.Key_PageUp) {
                    root.move(-Math.min(8, root.selected));
                    event.accepted = true;
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    root.go(root.selected);
                    event.accepted = true;
                } else if (event.key === Qt.Key_Delete && (event.modifiers & Qt.ShiftModifier)) {
                    root.closeSelected();
                    event.accepted = true;
                }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 9 * 40)
            clip: true
            model: root.matches
            currentIndex: root.selected
            boundsBehavior: Flickable.StopAtBounds
            Accessible.role: Accessible.List
            Accessible.name: "Open tabs"

            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 40
                radius: Math.min(root.cornerRadius, 6)
                readonly property bool picked: index === root.selected
                readonly property bool tinted: picked || rowMouse.containsMouse
                color: picked ? Qt.alpha(theme.accent, 0.22) : (rowMouse.containsMouse ? Qt.alpha(theme.accent, 0.12) : "transparent")
                Accessible.role: Accessible.ListItem
                Accessible.name: modelData.title + ", " + modelData.url
                Accessible.selected: picked

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.go(row.index)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 8

                    Image {
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        source: row.modelData.icon
                        visible: row.modelData.icon.length > 0
                        sourceSize: Qt.size(16, 16)
                        asynchronous: true
                    }

                    Column {
                        Layout.fillWidth: true
                        Text {
                            width: parent.width
                            text: row.modelData.title
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: row.tinted ? theme.onTintStrong : theme.textStrong
                            font.pixelSize: 12
                            font.bold: row.modelData.index === root.currentIndex
                        }
                        Text {
                            width: parent.width
                            text: (row.modelData.muted ? "Muted · " : (row.modelData.audible ? "Playing · " : ""))
                                  + row.modelData.url
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            color: row.tinted ? theme.onTintMuted : theme.mutedText
                            font.pixelSize: 11
                        }
                    }

                    IconButton {
                        icon: "close"
                        buttonSize: 24
                        visible: rowMouse.containsMouse || row.picked
                        accessibleName: "Close tab " + row.modelData.title
                        cornerRadius: Math.min(root.cornerRadius, 6)
                        onClicked: {
                            root.selected = row.index;
                            root.closeSelected();
                        }
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.matches.length === 0
            text: "No open tab matches"
            color: theme.mutedText
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
            bottomPadding: 6
        }
    }
}
