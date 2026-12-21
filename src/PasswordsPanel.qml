import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Saved logins, plus importing from other browsers. Opened with Ctrl+Shift+K.
Rectangle {
    id: root
    property int cornerRadius: 4
    property var logins: []
    property var sources: []
    property var neverSites: []
    property bool neverExpanded: false
    property var revealed: ({})
    property string importResult: ""
    property bool importFailed: false
    // Deleting a login needs a second click on the same row (F18).
    property int confirmDelete: -1
    property bool addOpen: false
    property string addError: ""
    property bool addPassVisible: false

    signal closeRequested()

    color: theme.surface
    border.color: theme.line

    // Shown and typed passwords are not kept in memory once the panel is closed.
    onVisibleChanged: if (!visible) { confirmDelete = -1; revealed = ({}); clearAddForm(); addOpen = false; }

    function clearAddForm() {
        addSiteField.text = "";
        addUserField.text = "";
        addPassField.text = "";
        addError = "";
        addPassVisible = false;
    }

    function toggleAddForm() {
        if (backend.privateSession || !vault.available)
            return;
        if (addOpen) {
            clearAddForm();
            addOpen = false;
            search.forceActiveFocus();
        } else {
            clearAddForm();
            addOpen = true;
            addSiteField.forceActiveFocus();
        }
    }

    function saveAddedLogin() {
        if (backend.privateSession || !vault.available)
            return;
        var site = addSiteField.text.trim();
        var user = addUserField.text.trim();
        var pass = addPassField.text;
        if (site.length === 0) {
            addError = "Enter a site address (for example https://example.com).";
            addSiteField.forceActiveFocus();
            return;
        }
        if (!/^https?:\/\//i.test(site))
            site = "https://" + site;
        if (pass.length === 0) {
            addError = "Enter or generate a password.";
            addPassField.forceActiveFocus();
            return;
        }
        if (vault.upsertLogin(site, user, pass)) {
            clearAddForm();
            addOpen = false;
            backend.notice("Password saved");
            refresh();
            search.forceActiveFocus();
        } else {
            addError = vault.problem.length > 0 ? vault.problem : "Use a valid http or https site address.";
        }
    }

    Timer {
        id: confirmResetTimer
        interval: 4000
        onTriggered: root.confirmDelete = -1
    }

    function refresh() {
        logins = vault.list(search.text);
        neverSites = vault.neverList();
    }

    function open() {
        search.text = "";
        revealed = ({});
        importResult = "";
        confirmDelete = -1;
        clearAddForm();
        addOpen = false;
        sources = importer.sources();
        includeLogins.checked = false;
        refresh();
        search.forceActiveFocus();
    }

    function openImport() {
        open();
        const first = sourcesRepeater.itemAt(0);
        const target = includeLogins.visible && includeLogins.enabled ? includeLogins : (first || csvButton);
        target.forceActiveFocus();
        Qt.callLater(function() { scroller.reveal(target); });
    }

    function showResult(result) {
        importFailed = !result.ok;
        importResult = result.message;
        backend.notice(result.message);
        refresh();
    }

    function armOrDelete(id) {
        if (confirmDelete !== id) {
            confirmDelete = id;
            confirmResetTimer.restart();
        } else {
            confirmDelete = -1;
            confirmResetTimer.stop();
            if (revealed[id] !== undefined) {
                const next = Object.assign({}, revealed);
                delete next[id];
                revealed = next;
            }
            vault.remove(id);
        }
    }

    // Enter on a focused row shows or hides its password, like the hover action.
    function revealCurrent() {
        if (loginsList.currentIndex < 0 || loginsList.currentIndex >= logins.length)
            return;
        const id = logins[loginsList.currentIndex].id;
        const next = Object.assign({}, revealed);
        if (next[id] !== undefined)
            delete next[id];
        else
            next[id] = vault.reveal(id);
        revealed = next;
    }

    function copyCurrent() {
        if (loginsList.currentIndex < 0 || loginsList.currentIndex >= logins.length)
            return;
        const id = logins[loginsList.currentIndex].id;
        backend.copySecret(vault.reveal(id));
        backend.notice("Password copied; cleared from the clipboard in 30 s");
    }

    // Escape, sent on by the window's one Escape handler: a delete waiting for its second
    // press is cancelled first, and only the next Escape closes the panel.
    function handleEscape() {
        if (addOpen) {
            clearAddForm();
            addOpen = false;
            search.forceActiveFocus();
        } else if (confirmDelete !== -1) {
            confirmDelete = -1;
            confirmResetTimer.stop();
        } else {
            closeRequested();
        }
    }

    function deleteCurrent() {
        if (loginsList.currentIndex < 0 || loginsList.currentIndex >= logins.length)
            return;
        armOrDelete(logins[loginsList.currentIndex].id);
    }

    Connections {
        target: vault
        function onChanged() { root.refresh(); }
    }

    property bool importStartedHere: false

    // The import runs on a worker thread and reports back here, on the GUI thread.
    Connections {
        target: importer
        function onImportFinished(result) {
            if (!root.importStartedHere)
                return;
            root.importStartedHere = false;
            root.showResult(result);
        }
    }

    FileDialog {
        id: csvDialog
        title: "Import passwords from CSV"
        nameFilters: ["Passwords export (*.csv)", "All files (*)"]
        onAccepted: {
            root.importStartedHere = true;
            importer.importPasswordsCsv(selectedFile.toString());
        }
    }

    // In a short window the content scrolls as a whole, so the login list keeps a usable
    // height and the import section stays reachable.
    PanelScroller {
        id: scroller
        anchors.fill: parent
        anchors.margins: 14
        content: panelContent
    }

    ColumnLayout {
        id: panelContent
        parent: scroller.contentItem
        width: scroller.width
        height: scroller.contentHeight
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                text: "Passwords"
                font.pixelSize: 14
                font.weight: Font.DemiBold
                color: theme.textStrong
                Layout.fillWidth: true
            }

            IconButton {
                visible: vault.available && !backend.privateSession
                label: root.addOpen ? "Cancel" : "Add login"
                buttonSize: 24
                active: root.addOpen
                accessibleName: root.addOpen ? "Cancel adding a login" : "Add a saved login"
                cornerRadius: root.cornerRadius
                onClicked: root.toggleAddForm()
            }

            IconButton {
                icon: "close"
                buttonSize: 24
                accessibleName: "Close passwords"
                cornerRadius: root.cornerRadius
                onClicked: root.closeRequested()
            }
        }

        // Inline manual add-login form (disabled/hidden in private mode).
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: addFormCol.implicitHeight + 16
            visible: root.addOpen && vault.available && !backend.privateSession
            radius: root.cornerRadius
            color: theme.chrome
            border.color: theme.line

            ColumnLayout {
                id: addFormCol
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
                spacing: 6

                TextField {
                    id: addSiteField
                    Layout.fillWidth: true
                    Accessible.name: "Site URL"
                    placeholderText: "https://example.com"
                    placeholderTextColor: theme.mutedText
                    color: theme.textStrong
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 14
                    selectByMouse: true
                    background: Rectangle {
                        radius: root.cornerRadius
                        color: theme.surface
                        border.color: addSiteField.activeFocus ? theme.focusRing : theme.inputBorder
                    }
                    onTextEdited: root.addError = ""
                    onAccepted: addUserField.forceActiveFocus()
                }

                TextField {
                    id: addUserField
                    Layout.fillWidth: true
                    Accessible.name: "Username"
                    placeholderText: "Username or email"
                    placeholderTextColor: theme.mutedText
                    color: theme.textStrong
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 14
                    selectByMouse: true
                    background: Rectangle {
                        radius: root.cornerRadius
                        color: theme.surface
                        border.color: addUserField.activeFocus ? theme.focusRing : theme.inputBorder
                    }
                    onTextEdited: root.addError = ""
                    onAccepted: addPassField.forceActiveFocus()
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    TextField {
                        id: addPassField
                        Layout.fillWidth: true
                        Accessible.name: "Password"
                        placeholderText: "Password"
                        placeholderTextColor: theme.mutedText
                        color: theme.textStrong
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 14
                        selectByMouse: true
                        echoMode: root.addPassVisible ? TextInput.Normal : TextInput.Password
                        background: Rectangle {
                            radius: root.cornerRadius
                            color: theme.surface
                            border.color: addPassField.activeFocus ? theme.focusRing : theme.inputBorder
                        }
                        onTextEdited: root.addError = ""
                        onAccepted: root.saveAddedLogin()
                    }

                    IconButton {
                        label: root.addPassVisible ? "Hide" : "Show"
                        buttonSize: 26
                        accessibleName: root.addPassVisible ? "Hide password" : "Show password"
                        cornerRadius: root.cornerRadius
                        onClicked: root.addPassVisible = !root.addPassVisible
                    }

                    IconButton {
                        label: "Generate"
                        buttonSize: 26
                        accessibleName: "Generate a strong password"
                        cornerRadius: root.cornerRadius
                        onClicked: {
                            addPassField.text = vault.generatePassword(20);
                            root.addPassVisible = true;
                            root.addError = "";
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: root.addError.length > 0
                    text: root.addError
                    textFormat: Text.PlainText
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: text
                    color: theme.red
                    font.pixelSize: 14
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    Item { Layout.fillWidth: true }
                    IconButton {
                        label: "Save"
                        buttonSize: 26
                        active: true
                        accessibleName: "Save login"
                        cornerRadius: root.cornerRadius
                        onClicked: root.saveAddedLogin()
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: !vault.available
            wrapMode: Text.WordWrap
            text: vault.problem
            textFormat: Text.PlainText
            color: theme.red
            font.pixelSize: 14
        }

        Text {
            Layout.fillWidth: true
            visible: vault.available
            wrapMode: Text.WordWrap
            text: "Logins are saved on this computer, encrypted, and filled in when you return to a site."
            color: theme.mutedText
            font.pixelSize: 14
        }

        TextField {
            id: search
            Accessible.name: "Search saved passwords"
            Layout.fillWidth: true
            placeholderText: "Search passwords"
            placeholderTextColor: theme.mutedText
            color: theme.textStrong
            selectionColor: theme.accent
            selectedTextColor: theme.accentForeground
            font.pixelSize: 14
            selectByMouse: true
            background: Rectangle {
                radius: root.cornerRadius
                color: theme.chrome
                border.color: search.activeFocus ? theme.focusRing : theme.inputBorder
            }
            onTextChanged: root.refresh()
            Keys.onDownPressed: {
                if (root.logins.length > 0) {
                    loginsList.currentIndex = 0;
                    loginsList.forceActiveFocus();
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.logins.length === 0 && vault.available
            text: search.text.length > 0 ? "Nothing matches." : "No saved passwords yet. Sign in to a site and choose Save, or import below."
            wrapMode: Text.WordWrap
            color: theme.mutedText
            font.pixelSize: 14
        }

        ListView {
            id: loginsList
            Layout.fillWidth: true
            Layout.fillHeight: true
            // Two rows at least; below that the whole panel scrolls instead.
            Layout.minimumHeight: 98
            clip: true
            model: root.logins
            spacing: 2
            currentIndex: -1
            Accessible.role: Accessible.List
            Accessible.name: "Saved logins"
            Keys.onUpPressed: {
                if (currentIndex > 0) {
                    currentIndex--;
                } else {
                    currentIndex = -1;
                    search.forceActiveFocus();
                }
            }
            Keys.onDownPressed: if (currentIndex < root.logins.length - 1) currentIndex++
            Keys.onReturnPressed: root.revealCurrent()
            Keys.onEnterPressed: root.revealCurrent()
            Keys.onPressed: function(event) {
                if (event.key === Qt.Key_Space) {
                    root.revealCurrent();
                    event.accepted = true;
                } else if (event.key === Qt.Key_C) {
                    root.copyCurrent();
                    event.accepted = true;
                } else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
                    root.deleteCurrent();
                    event.accepted = true;
                }
            }

            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool shown: root.revealed[modelData.id] !== undefined
                width: ListView.view.width
                height: 48
                radius: Math.min(root.cornerRadius, 6)
                // Hovered or picked with the keyboard: tinted, with the inks made for a tint.
                readonly property bool tinted: rowHover.hovered || ListView.isCurrentItem
                color: tinted ? Qt.alpha(theme.accent, 0.12) : "transparent"

                HoverHandler {
                    id: rowHover
                    onHoveredChanged: {
                        if (!hovered && root.confirmDelete === row.modelData.id && !row.ListView.isCurrentItem)
                            root.confirmDelete = -1;
                    }
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: actions.left
                    anchors.leftMargin: 8
                    anchors.rightMargin: 6

                    Text {
                        width: parent.width
                        text: row.modelData.origin.replace(/^https?:\/\//, "")
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: row.tinted ? theme.onTintStrong : theme.textStrong
                        font.pixelSize: 14
                    }
                    Text {
                        width: parent.width
                        textFormat: Text.PlainText
                        text: row.shown ? row.modelData.username + "   " + root.revealed[row.modelData.id]
                                        : (row.modelData.username.length > 0 ? row.modelData.username : "no username")
                        elide: Text.ElideRight
                        color: row.shown ? (row.tinted ? theme.onTintLink : theme.linkText)
                                         : (row.tinted ? theme.onTintMuted : theme.mutedText)
                        font.pixelSize: 14
                    }
                }

                Row {
                    id: actions
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10
                    visible: row.tinted

                    Repeater {
                        model: [
                            { label: "Show", act: "toggle" },
                            { label: "Copy", act: "copy" },
                            { label: "Delete", act: "delete" }
                        ]

                        Text {
                            id: actButton
                            required property var modelData
                            // Worked out here rather than in the model, so Show/Hide does not rebuild the three.
                            readonly property string verb: modelData.act === "toggle" ? (row.shown ? "Hide" : "Show") : modelData.label
                            readonly property bool armed: modelData.act === "delete" && root.confirmDelete === row.modelData.id
                            function activate() {
                                const id = row.modelData.id;
                                if (modelData.act === "toggle") {
                                    const next = Object.assign({}, root.revealed);
                                    if (row.shown) delete next[id]; else next[id] = vault.reveal(id);
                                    root.revealed = next;
                                } else if (modelData.act === "copy") {
                                    backend.copySecret(vault.reveal(id));
                                    backend.notice("Password copied; cleared from the clipboard in 30 s");
                                } else {
                                    root.armOrDelete(id);
                                }
                            }
                            text: armed ? "Sure?" : verb
                            Accessible.role: Accessible.Button
                            Accessible.name: (armed ? "Confirm deleting" : verb) + " the password for " + row.modelData.origin.replace(/^https?:\/\//, "")
                            Accessible.onPressAction: activate()
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            // Only shown on a tinted row.
                            color: modelData.act === "delete" ? theme.onTintRed : theme.onTintLink

                            MouseArea {
                                // An 11 px word is about 13 px tall: grow the target to 25 px,
                                // and sideways up to half the gap to the next word.
                                anchors.fill: parent
                                anchors.topMargin: -6
                                anchors.bottomMargin: -6
                                anchors.leftMargin: -5
                                anchors.rightMargin: -5
                                cursorShape: Qt.PointingHandCursor
                                onClicked: actButton.activate()
                            }
                        }
                    }
                }
            }
        }

        // Collapsible list of origins marked "Never", so a user can undo that choice.
        ColumnLayout {
            Layout.fillWidth: true
            visible: vault.available && root.neverSites.length > 0
            spacing: 6

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.line }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 24
                radius: Math.min(root.cornerRadius, 6)
                color: neverToggleHover.containsMouse ? Qt.alpha(theme.accent, 0.12) : "transparent"
                border.color: activeFocus ? theme.focusRing : "transparent"
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: (root.neverExpanded ? "Hide" : "Show") + " never saved sites"
                Accessible.onPressAction: root.neverExpanded = !root.neverExpanded
                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                        root.neverExpanded = !root.neverExpanded;
                        event.accepted = true;
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 4
                    text: "Never saved (" + root.neverSites.length + ") " + (root.neverExpanded ? "▴" : "▾")
                    color: neverToggleHover.containsMouse ? theme.onTintMuted : theme.mutedText
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: neverToggleHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.neverExpanded = !root.neverExpanded
                }
            }

            Flickable {
                Layout.fillWidth: true
                Layout.preferredHeight: root.neverExpanded ? Math.min(96, neverCol.implicitHeight) : 0
                visible: root.neverExpanded
                clip: true
                contentWidth: width
                contentHeight: neverCol.implicitHeight

                Column {
                    id: neverCol
                    width: parent.width
                    spacing: 4

                    Repeater {
                        model: root.neverSites

                        RowLayout {
                            id: neverRow
                            required property string modelData
                            width: neverCol.width
                            spacing: 6

                            Text {
                                Layout.fillWidth: true
                                text: neverRow.modelData.replace(/^https?:\/\//, "")
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: theme.text
                                font.pixelSize: 14
                            }

                            IconButton {
                                label: "Remove"
                                buttonSize: 24
                                cornerRadius: root.cornerRadius
                                accessibleName: "Allow saving passwords again for " + neverRow.modelData.replace(/^https?:\/\//, "")
                                onClicked: vault.removeNever(neverRow.modelData)
                            }
                        }
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.line }

        Text {
            Layout.fillWidth: true
            text: "Import bookmarks and history"
            wrapMode: Text.WordWrap
            font.pixelSize: 14
            font.weight: Font.DemiBold
            color: theme.textStrong
        }

        CheckBox {
            id: includeLogins
            Layout.fillWidth: true
            visible: root.sources.some(s => s.includesLogins)
            enabled: vault.available && !importer.importing
            text: "Include saved passwords where supported"
            Accessible.name: text
            indicator: Rectangle {
                x: 4
                y: (parent.height - height) / 2
                implicitWidth: 16
                implicitHeight: 16
                radius: 3
                border.color: includeLogins.activeFocus ? theme.focusRing : theme.inputBorder
                border.width: includeLogins.activeFocus ? 2 : 1
                color: theme.chrome
                Rectangle {
                    anchors.centerIn: parent
                    width: 8
                    height: 8
                    visible: includeLogins.checked
                    color: theme.accent
                }
            }
            contentItem: Text {
                leftPadding: 24
                text: includeLogins.text
                color: includeLogins.enabled ? theme.textStrong : theme.mutedText
                font.pixelSize: 14
                wrapMode: Text.WordWrap
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.sources.length === 0
            text: "No other browser was found on this computer."
            wrapMode: Text.WordWrap
            color: theme.mutedText
            font.pixelSize: 14
        }

        Flickable {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(132, sourcesCol.implicitHeight)
            visible: root.sources.length > 0
            clip: true
            contentWidth: width
            contentHeight: sourcesCol.implicitHeight

            Column {
                id: sourcesCol
                width: parent.width
                spacing: 6

                Repeater {
                    id: sourcesRepeater
                    model: root.sources

                    Rectangle {
                        id: source
                        required property var modelData
                        width: sourcesCol.width
                        height: 30
                        radius: Math.min(root.cornerRadius, 6)
                        color: sourceHover.pressed && !importer.importing
                               ? Qt.alpha(theme.accent, 0.28)
                               : (sourceHover.containsMouse ? Qt.alpha(theme.accent, 0.18) : "transparent")
                        border.color: activeFocus ? theme.focusRing : theme.line
                        activeFocusOnTab: !importer.importing
                        Accessible.role: Accessible.Button
                        readonly property bool withPasswords: !!modelData.includesLogins && includeLogins.enabled && includeLogins.checked
                        function startImport() {
                            if (importer.importing)
                                return;
                            root.importStartedHere = true;
                            importer.importSource(modelData.id, withPasswords);
                        }
                        Accessible.name: (withPasswords ? "Import bookmarks, history and passwords from "
                                                        : "Import bookmarks and history from ") + modelData.label
                        Accessible.onPressAction: startImport()
                        Keys.onPressed: function(event) {
                            if (!importer.importing && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)) {
                                source.startImport();
                                event.accepted = true;
                            }
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.right: importWord.left
                            anchors.rightMargin: 8
                            elide: Text.ElideRight
                            text: source.modelData.label
                            textFormat: Text.PlainText
                            color: sourceHover.containsMouse ? theme.onTintStrong : theme.textStrong
                            font.pixelSize: 14
                        }
                        Text {
                            id: importWord
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            text: importer.importing ? "Importing…" : (source.withPasswords ? "With passwords" : "Import")
                            color: importer.importing ? (sourceHover.containsMouse ? theme.onTintMuted : theme.mutedText)
                                   : (sourceHover.pressed ? theme.onTintStrong
                                      : (sourceHover.containsMouse ? theme.onTintLink : theme.linkText))
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        MouseArea {
                            id: sourceHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: importer.importing ? Qt.ArrowCursor : Qt.PointingHandCursor
                            onClicked: source.startImport()
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            radius: Math.min(root.cornerRadius, 6)
            id: csvButton
            color: csvHover.pressed && !importer.importing
                   ? Qt.alpha(theme.accent, 0.28)
                   : (csvHover.containsMouse ? Qt.alpha(theme.accent, 0.18) : "transparent")
            border.color: activeFocus ? theme.focusRing : theme.line
            activeFocusOnTab: !importer.importing
            Accessible.role: Accessible.Button
            Accessible.name: "Import a passwords CSV file"
            Accessible.onPressAction: if (!importer.importing) csvDialog.open()
            Keys.onPressed: function(event) {
                if (!importer.importing && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)) {
                    csvDialog.open();
                    event.accepted = true;
                }
            }

            Text {
                anchors.centerIn: parent
                text: importer.importing ? "Importing…" : "Import passwords CSV"
                color: importer.importing ? (csvHover.containsMouse ? theme.onTintMuted : theme.mutedText)
                                          : (csvHover.containsMouse ? theme.onTintStrong : theme.textStrong)
                font.pixelSize: 14
            }
            MouseArea {
                id: csvHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: importer.importing ? Qt.ArrowCursor : Qt.PointingHandCursor
                onClicked: {
                    if (!importer.importing)
                        csvDialog.open();
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.importResult.length > 0
            text: root.importResult
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: root.importFailed ? theme.red : theme.green
            font.pixelSize: 14
        }
    }
}
