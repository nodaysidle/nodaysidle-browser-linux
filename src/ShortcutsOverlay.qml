import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// F1 / Ctrl+?: keyboard shortcuts and local !bangs cheatsheet.
// Closed by Escape (via the window's single Escape cascade), F1/Ctrl+?, or clicking outside.
Popup {
    id: root
    property int cornerRadius: 8

    modal: true
    focus: true
    padding: 0
    width: Math.min(1040, (parent ? parent.width : 1040) - 32)
    height: Math.min(580, (parent ? parent.height : 580) - 48)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.35)
    }

    function openOverlay() {
        open();
        flick.contentY = 0;
        closeBtn.forceActiveFocus();
    }

    readonly property var sections: [
        {
            title: "Navigation & address bar",
            rows: [
                { keys: "Ctrl+L / Alt+D / F6", desc: "Focus address bar" },
                { keys: "Alt+Enter", desc: "Open typed URL or search in new tab" },
                { keys: "Alt+Left / Alt+Right", desc: "Back / Forward" },
                { keys: "Ctrl+R / F5", desc: "Reload page" },
                { keys: "Ctrl+Shift+R", desc: "Hard reload (bypass cache)" },
                { keys: "Ctrl+Shift+C", desc: "Copy clean URL (tracking stripped)" },
                { keys: "Ctrl+U", desc: "View page source" },
                { keys: "F12 / Ctrl+Shift+I", desc: "Toggle DevTools" },
                { keys: "Ctrl+Alt+D", desc: "Toggle dark mode for this host" },
                { keys: "Ctrl+J", desc: "Search downloads" },
                { keys: "Ctrl+P", desc: "Save page as PDF" },
                { keys: "F11", desc: "Toggle window fullscreen" }
            ]
        },
        {
            title: "Tabs & windows",
            rows: [
                { keys: "Ctrl+T", desc: "New tab" },
                { keys: "Ctrl+W", desc: "Close current tab" },
                { keys: "Ctrl+Shift+T", desc: "Reopen closed tab" },
                { keys: "Ctrl+Alt+O", desc: "Pop out or return a live tab" },
                { keys: "Ctrl+Alt+P", desc: "Pin or unpin tab" },
                { keys: "Ctrl+Shift+PgUp / PgDown", desc: "Move tab left or right" },
                { keys: "Ctrl+K", desc: "Find open and recently closed tabs" },
                { keys: "Ctrl+Tab / Shift", desc: "Next / previous tab" },
                { keys: "Alt+1 .. Alt+8", desc: "Jump to tab 1–8" },
                { keys: "Alt+9", desc: "Jump to last tab" },
                { keys: "Ctrl+N", desc: "New browser window" },
                { keys: "Ctrl+Shift+N", desc: "Open private window" },
                { keys: "Ctrl+Q", desc: "Quit browser" }
            ]
        },
        {
            title: "Link hints & page",
            rows: [
                { keys: "Alt+F", desc: "Click or focus element with hints" },
                { keys: "Alt+Shift+F", desc: "Open link in new tab with hints" },
                { keys: "Alt+Y", desc: "Copy clean link URL with hints" },
                { keys: "Ctrl+F", desc: "Find in page (Ctrl+G / F3 next)" },
                { keys: "Ctrl+Shift+G / Shift+F3", desc: "Previous match in page" },
                { keys: "Ctrl++ / Ctrl+- / 0", desc: "Zoom in / out / reset (per-site)" },
                { keys: "Esc", desc: "Close topmost popup, hints, find, or panel" }
            ]
        },
        {
            title: "Panels, privacy & bookmarks",
            rows: [
                { keys: "F10", desc: "Browser menu and import" },
                { keys: "Ctrl+Shift+P", desc: "Site protections and cookies" },
                { keys: "Ctrl+,", desc: "Settings (search, privacy, GPC, tracking)" },
                { keys: "Ctrl+Shift+K", desc: "Saved passwords & browser import" },
                { keys: "Ctrl+H", desc: "Browsing history" },
                { keys: "Ctrl+D", desc: "Bookmark or remove current page" },
                { keys: "Ctrl+B", desc: "Toggle bookmarks bar" },
                { keys: "Ctrl+Shift+A", desc: "Scam check (TypeSafe)" },
                { keys: "Ctrl+Shift+E", desc: "Ask this page (DeepSeek)" },
                { keys: "F1 / Ctrl+?", desc: "Toggle this shortcuts guide" }
            ]
        }
    ]

    readonly property var bangs: [
        { tag: "!aw", name: "Arch Wiki" },
        { tag: "!aur", name: "AUR" },
        { tag: "!pkg", name: "Arch Packages" },
        { tag: "!gh", name: "GitHub" },
        { tag: "!r", name: "Reddit" },
        { tag: "!x", name: "X" },
        { tag: "!drive", name: "Google Drive" },
        { tag: "!mail", name: "Gmail" },
        { tag: "!yt", name: "YouTube" },
        { tag: "!w", name: "Wikipedia" },
        { tag: "!ddg", name: "DuckDuckGo" },
        { tag: "!g", name: "Google" },
        { tag: "!b", name: "Brave" },
        { tag: "!sp", name: "Startpage" },
        { tag: "!k", name: "Kagi" },
        { tag: "!mdn", name: "MDN" },
        { tag: "!so", name: "Stack Overflow" },
        { tag: "!crates", name: "crates.io" },
        { tag: "!npm", name: "npm" },
        { tag: "!pypi", name: "PyPI" }
    ]

    background: Rectangle {
        color: theme.surface
        border.color: theme.line
        radius: root.cornerRadius
    }

    contentItem: Item {
        Accessible.role: Accessible.Dialog
        Accessible.name: "Keyboard shortcuts"

        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_F1
                || ((event.modifiers & Qt.ControlModifier)
                    && (event.key === Qt.Key_Question
                        || (event.key === Qt.Key_Slash && (event.modifiers & Qt.ShiftModifier))))) {
                root.close();
                event.accepted = true;
            } else if (event.key === Qt.Key_Down) {
                flick.contentY = Math.min(Math.max(0, flick.contentHeight - flick.height), flick.contentY + 48);
                event.accepted = true;
            } else if (event.key === Qt.Key_Up) {
                flick.contentY = Math.max(0, flick.contentY - 48);
                event.accepted = true;
            } else if (event.key === Qt.Key_PageDown) {
                flick.contentY = Math.min(Math.max(0, flick.contentHeight - flick.height), flick.contentY + flick.height * 0.8);
                event.accepted = true;
            } else if (event.key === Qt.Key_PageUp) {
                flick.contentY = Math.max(0, flick.contentY - flick.height * 0.8);
                event.accepted = true;
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: "Keyboard shortcuts"
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: theme.textStrong
                    Layout.fillWidth: true
                }

                Text {
                    text: "F1 or Esc to close"
                    visible: root.width >= 420
                    font.pixelSize: 14
                    color: theme.mutedText
                }

                IconButton {
                    id: closeBtn
                    icon: "close"
                    buttonSize: 24
                    accessibleName: "Close keyboard shortcuts"
                    cornerRadius: Math.min(root.cornerRadius, 6)
                    onClicked: root.close()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.line
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                PanelScroller {
                    id: flick
                    anchors.fill: parent
                    content: bodyCol
                }

                ColumnLayout {
                    id: bodyCol
                    parent: flick.contentItem
                    width: Math.max(0, flick.width - 10)
                    spacing: 14

                    GridLayout {
                        Layout.fillWidth: true
                        columns: root.width >= 920 ? 2 : 1
                        uniformCellWidths: true
                        columnSpacing: 20
                        rowSpacing: 14

                        Repeater {
                            model: root.sections

                            ColumnLayout {
                                id: secCol
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignTop
                                spacing: 5

                                Text {
                                    Layout.fillWidth: true
                                    text: secCol.modelData.title
                                    color: theme.mutedText
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    font.capitalization: Font.AllUppercase
                                    Accessible.role: Accessible.Heading
                                    Accessible.name: text
                                }

                                Repeater {
                                    model: secCol.modelData.rows

                                    GridLayout {
                                        id: scRow
                                        required property var modelData
                                        Layout.fillWidth: true
                                        columns: root.width < 420 ? 1 : 2
                                        columnSpacing: 8
                                        rowSpacing: 3

                                        Rectangle {
                                            Layout.preferredHeight: 24
                                            Layout.preferredWidth: keyText.implicitWidth + 10
                                            radius: Math.min(root.cornerRadius, 4)
                                            color: theme.chrome
                                            border.color: theme.inputBorder
                                            border.width: 1

                                            Text {
                                                id: keyText
                                                anchors.centerIn: parent
                                                text: scRow.modelData.keys
                                                textFormat: Text.PlainText
                                                color: theme.textStrong
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: scRow.modelData.desc
                                            textFormat: Text.PlainText
                                            color: theme.text
                                            font.pixelSize: 14
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: theme.line
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            text: "Local !bangs (address bar)"
                            color: theme.mutedText
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            font.capitalization: Font.AllUppercase
                            Accessible.role: Accessible.Heading
                            Accessible.name: text
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "Type a prefix and query in the address bar (for example !aw hyprland) for instant local search without a redirect hop. Press Alt+Enter to open in a new tab."
                            color: theme.mutedText
                            font.pixelSize: 14
                            wrapMode: Text.WordWrap
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: root.bangs

                                Rectangle {
                                    id: bangChip
                                    required property var modelData
                                    height: 22
                                    width: bangRow.implicitWidth + 12
                                    radius: Math.min(root.cornerRadius, 4)
                                    color: theme.chrome
                                    border.color: theme.line
                                    border.width: 1

                                    Row {
                                        id: bangRow
                                        anchors.centerIn: parent
                                        spacing: 5

                                        Text {
                                            text: bangChip.modelData.tag
                                            textFormat: Text.PlainText
                                            color: theme.linkText
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                        }
                                        Text {
                                            text: bangChip.modelData.name
                                            textFormat: Text.PlainText
                                            color: theme.text
                                            font.pixelSize: 14
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
