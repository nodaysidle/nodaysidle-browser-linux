import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The browser's settings, opened with Ctrl+, or the toolbar's sliders button. Every choice is
// saved at once in settings.json (0600) and applies to open pages.
Rectangle {
    id: root
    property int cornerRadius: 4
    // The custom search address was refused: the reason, shown under the field.
    property string customError: ""

    signal closeRequested()

    color: theme.surface
    border.color: theme.line
    Accessible.role: Accessible.Pane
    Accessible.name: "Settings"

    function open() {
        customError = "";
        customField.text = prefs.customSearch;
        listUpdater.refresh();
        // The chosen engine takes the keyboard, as in any radio group (the custom field when the
        // custom address is in use); arrows move the choice and Tab walks on.
        let target = customField;
        const engines = prefs.searchEngines;
        for (let i = 0; i < engines.length; ++i) {
            if (engines[i].id === prefs.searchEngine) {
                const item = engineRepeater.itemAt(i);
                if (item)
                    target = item;
                break;
            }
        }
        // From the top, so the heading shows, then only as far down as the focused control
        // needs (the custom search field sits at the bottom of a short window). Before the
        // panel's first layout the scroller waits for its height (PanelScroller.reveal).
        scroller.contentY = 0;
        target.forceActiveFocus();
        scroller.reveal(target);
    }

    function openFilters() {
        open();
        const first = filterRows.itemAt(0);
        const target = first && first.enabled ? first : filterFolder;
        target.forceActiveFocus();
        scroller.reveal(target);
    }

    function handleEscape() {
        closeRequested();
    }

    function useCustom() {
        if (prefs.setCustomSearch(customField.text)) {
            customError = "";
            customField.text = prefs.customSearch;
        } else {
            customError = "Use an https address with %s once, where the search words go, for example https://example.com/search?q=%s";
        }
    }

    // One row that is on or off: Space, Enter or a click toggles it, and assistive tech reads it
    // as a check box with its state.
    component ToggleRow: Rectangle {
        id: toggle
        property string title: ""
        property string detail: ""
        property bool checked: false
        signal toggled(bool on)

        Layout.fillWidth: true
        implicitHeight: toggleText.implicitHeight + 10
        Layout.minimumHeight: implicitHeight
        radius: root.cornerRadius
        color: toggleArea.containsMouse ? Qt.alpha(theme.text, 0.06) : "transparent"
        border.color: activeFocus ? theme.focusRing : "transparent"
        border.width: activeFocus ? 2 : 0
        // A row that cannot be changed (a private window) is dimmed and skipped by Tab.
        activeFocusOnTab: enabled
        opacity: enabled ? 1 : 0.5

        Accessible.role: Accessible.CheckBox
        Accessible.name: title
        Accessible.description: detail
        Accessible.checkable: true
        Accessible.checked: checked
        Accessible.onPressAction: if (toggle.enabled) toggle.toggled(!toggle.checked)
        Accessible.onToggleAction: if (toggle.enabled) toggle.toggled(!toggle.checked)
        Keys.onPressed: function(event) {
            if (toggle.enabled && (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
                event.accepted = true;
                toggle.toggled(!toggle.checked);
            }
        }

        ColumnLayout {
            id: toggleText
            anchors.left: parent.left
            anchors.right: knob.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 8
            anchors.rightMargin: 10
            spacing: 2

            Text {
                Layout.fillWidth: true
                text: toggle.title
                color: theme.textStrong
                font.pixelSize: 14
                wrapMode: Text.WordWrap
            }

            Text {
                Layout.fillWidth: true
                visible: toggle.detail.length > 0
                text: toggle.detail
                color: theme.mutedText
                font.pixelSize: 14
                wrapMode: Text.WordWrap
            }
        }

        // The switch: a track with a knob at the right when on.
        Rectangle {
            id: knob
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 30
            height: 16
            radius: 8
            color: toggle.checked ? theme.accent : theme.chrome
            border.color: toggle.checked ? theme.accent : theme.inputBorder

            Rectangle {
                width: 12
                height: 12
                radius: 6
                anchors.verticalCenter: parent.verticalCenter
                x: toggle.checked ? parent.width - width - 2 : 2
                color: toggle.checked ? theme.accentForeground : theme.mutedText
            }
        }

        MouseArea {
            id: toggleArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: toggle.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: if (toggle.enabled) toggle.toggled(!toggle.checked)
        }
    }

    component SectionTitle: Text {
        Layout.fillWidth: true
        Layout.topMargin: 4
        color: theme.mutedText
        font.pixelSize: 14
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }

    // In a short window the content scrolls as a whole.
    PanelScroller {
        id: scroller
        anchors.fill: parent
        anchors.topMargin: 14
        anchors.bottomMargin: 14
        anchors.leftMargin: 14
        anchors.rightMargin: 4
        content: panelContent
    }

    ColumnLayout {
        id: panelContent
        parent: scroller.contentItem
        width: Math.max(0, scroller.width - 10)
        height: scroller.contentHeight
        spacing: 3

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: "Settings"
                font.pixelSize: 14
                font.weight: Font.DemiBold
                color: theme.textStrong
                Layout.fillWidth: true
            }

            IconButton {
                icon: "close"
                buttonSize: 24
                accessibleName: "Close settings"
                cornerRadius: root.cornerRadius
                onClicked: root.closeRequested()
            }
        }

        SectionTitle { text: "Search engine" }

        Text {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            text: "Used for words typed in the address bar or on the start page."
            color: theme.mutedText
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }

        Repeater {
            id: engineRepeater
            model: prefs.searchEngines

            delegate: Rectangle {
                id: engineRow
                required property int index
                required property var modelData
                readonly property bool chosen: prefs.searchEngine === modelData.id

                Layout.fillWidth: true
                implicitHeight: 28
                radius: root.cornerRadius
                color: engineArea.containsMouse ? Qt.alpha(theme.text, 0.06) : "transparent"
                border.color: activeFocus ? theme.focusRing : "transparent"
                border.width: activeFocus ? 2 : 0
                activeFocusOnTab: true

                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.name
                Accessible.checkable: true
                Accessible.checked: chosen
                Accessible.onPressAction: prefs.searchEngine = engineRow.modelData.id
                Accessible.onToggleAction: prefs.searchEngine = engineRow.modelData.id
                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        event.accepted = true;
                        prefs.searchEngine = engineRow.modelData.id;
                    } else if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                        event.accepted = true;
                        const count = engineRepeater.count;
                        const next = (engineRow.index + (event.key === Qt.Key_Down ? 1 : count - 1)) % count;
                        const item = engineRepeater.itemAt(next);
                        if (item) {
                            item.forceActiveFocus();
                            prefs.searchEngine = prefs.searchEngines[next].id;
                        }
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8

                    Rectangle {
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                        radius: 7
                        color: "transparent"
                        border.color: engineRow.chosen ? theme.accent : theme.inputBorder
                        border.width: engineRow.chosen ? 4 : 1
                    }

                    Text {
                        Layout.fillWidth: true
                        text: engineRow.modelData.name
                        color: theme.textStrong
                        font.pixelSize: 14
                    }
                }

                MouseArea {
                    id: engineArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: prefs.searchEngine = engineRow.modelData.id
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            TextField {
                id: customField
                Layout.fillWidth: true
                Accessible.name: "Custom search address, with %s for the search words"
                Accessible.description: root.customError
                placeholderText: "Custom: https://…?q=%s"
                placeholderTextColor: theme.mutedText
                color: theme.textStrong
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                font.pixelSize: 14
                selectByMouse: true
                background: Rectangle {
                    radius: root.cornerRadius
                    color: theme.chrome
                    border.color: customField.activeFocus ? theme.focusRing
                                  : (prefs.searchEngine === "custom" ? theme.accent : theme.inputBorder)
                }
                onAccepted: root.useCustom()
                onTextEdited: root.customError = ""
            }

            IconButton {
                label: prefs.searchEngine === "custom" && customField.text === prefs.customSearch ? "In use" : "Use"
                accessibleName: active ? "Custom search address in use" : "Use the custom search address"
                active: prefs.searchEngine === "custom" && customField.text === prefs.customSearch
                bordered: true
                cornerRadius: root.cornerRadius
                onClicked: root.useCustom()
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            visible: root.customError.length > 0
            text: root.customError
            textFormat: Text.PlainText
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
            color: theme.red
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }

        SectionTitle { text: "Privacy and security" }

        ToggleRow {
            title: "HTTPS-only"
            detail: "Load pages over https. Local names and IP addresses stay on http, and a site without https asks before loading over http."
            checked: prefs.httpsOnly
            onToggled: function(on) { prefs.httpsOnly = on; }
        }

        ToggleRow {
            title: "Keep WebRTC off the local network"
            detail: "Calls and other real-time pages connect only through your main network route and learn no local address, not even a masked one. Turn off if a call between two computers on the same network fails."
            checked: prefs.webrtcPublicOnly
            onToggled: function(on) { prefs.webrtcPublicOnly = on; }
        }

        ToggleRow {
            title: "Block autoplay"
            detail: "Video and sound, muted video too, wait until you click or press a key on the page. Applies at once, to open pages as well."
            checked: prefs.blockAutoplay
            onToggled: function(on) { prefs.blockAutoplay = on; }
        }

        ToggleRow {
            title: "Strip tracking parameters"
            detail: "Remove utm, fbclid, gclid and similar tags from links"
            checked: prefs.stripTrackingParams
            onToggled: function(on) { prefs.stripTrackingParams = on; }
        }

        ToggleRow {
            title: "Global Privacy Control"
            detail: "Send the Sec-GPC header to ask sites not to sell your data"
            checked: prefs.sendGpc
            onToggled: function(on) { prefs.sendGpc = on; }
        }

        SectionTitle { text: "Ad and tracker blocking" }

        Text {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            text: adBlocker.listFiles > 0
                  ? adBlocker.listFiles + (adBlocker.listFiles === 1 ? " filter list, " : " filter lists, ")
                    + adBlocker.listDomains.toLocaleString(Qt.locale(), "f", 0) + " domains"
                    + (adBlocker.networkRules > 0 ? ", " + adBlocker.networkRules.toLocaleString(Qt.locale(), "f", 0) + " network rules" : "")
                    + (adBlocker.cosmeticRules > 0 ? ", " + adBlocker.cosmeticRules.toLocaleString(Qt.locale(), "f", 0) + " hiding rules" : "")
                    + (adBlocker.skippedRules > 0 ? " (" + adBlocker.skippedRules.toLocaleString(Qt.locale(), "f", 0) + " skipped)" : "")
                    + ", plus the built-in list."
                  : "Built-in list only. Tick a list below, or put hosts files or Adblock Plus lists in the filter list folder, to block more."
            textFormat: Text.PlainText
            color: theme.mutedText
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }

        IconButton {
            id: filterFolder
            Layout.fillWidth: true
            label: "Open filter list folder"
            accessibleName: "Open the folder the ad blocker reads filter lists from"
            bordered: true
            cornerRadius: root.cornerRadius
            onClicked: backend.openPath(adBlocker.listsDirectory)
        }

        SectionTitle { text: "Filter list updates" }

        Text {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            text: listUpdater.available
                  ? "Nothing is downloaded until you tick a list or press Update lists now. Downloads use https only and send no cookies. A list that fails to download is left as it was."
                  : "Private window: lists are not downloaded or changed here."
            textFormat: Text.PlainText
            color: theme.mutedText
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }

        Repeater {
            id: filterRows
            model: listUpdater.namedIds

            delegate: ToggleRow {
                id: listRow
                required property string modelData
                readonly property var info: listUpdater.lists.find(function(row) { return row.id === listRow.modelData; }) || ({})

                title: info.name || modelData
                detail: info.status || ""
                checked: info.checked === true
                enabled: listUpdater.available
                onToggled: function(on) { listUpdater.setChecked(listRow.modelData, on); }
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.minimumHeight: implicitHeight
            text: "Your own lists: one https address per line in sources.txt in the filter list folder."
            textFormat: Text.PlainText
            color: theme.mutedText
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: listUpdater.lists.filter(function(row) { return !row.named; })

            delegate: Text {
                required property var modelData
                Layout.fillWidth: true
                Layout.minimumHeight: implicitHeight
                leftPadding: 8
                text: modelData.name + ": " + modelData.status
                textFormat: Text.PlainText
                color: modelData.state === "failed" ? theme.red : theme.textStrong
                font.pixelSize: 14
                wrapMode: Text.WrapAnywhere
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            leftPadding: 8
            visible: listUpdater.lists.every(function(row) { return row.named; }) || listUpdater.sourcesNote.length > 0
            text: listUpdater.sourcesNote.length > 0 ? listUpdater.sourcesNote : "No addresses of your own yet."
            textFormat: Text.PlainText
            color: theme.mutedText
            font.pixelSize: 14
            wrapMode: Text.WordWrap
        }

        IconButton {
            Layout.fillWidth: true
            label: listUpdater.busy ? "Updating lists" : "Update lists now"
            accessibleName: listUpdater.busy ? "Updating lists, please wait" : "Download the ticked lists and your own lists again"
            enabled: listUpdater.available && !listUpdater.busy
            opacity: enabled ? 1 : 0.5
            bordered: true
            cornerRadius: root.cornerRadius
            onClicked: listUpdater.updateNow()
        }

        Text {
            Layout.fillWidth: true
            Layout.topMargin: 6
            Layout.minimumHeight: implicitHeight
            bottomPadding: 2
            text: prefs.privateSession ? "Private window: changes last until it closes, and settings.json is not changed" : "Saved in " + prefs.path
            textFormat: Text.PlainText
            color: theme.mutedText
            font.pixelSize: 14
            // A path is cut in the middle; the private-window note wraps instead.
            elide: prefs.privateSession ? Text.ElideNone : Text.ElideMiddle
            wrapMode: prefs.privateSession ? Text.WordWrap : Text.NoWrap
        }

        Item { Layout.fillHeight: true }
    }
}
