import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Ctrl+K: find an open tab by its title or address and go to it. When tabs carry lastActiveAt
// timestamps and the query is empty, rows are ordered most-recently-used first with the previous
// tab pre-selected when it carries a stamp (restored tabs never shown carry none); otherwise
// strip order is kept. Non-empty queries rank title prefix matches,
// then multi-word substring matches, then single-token subsequence fuzzy matches. Enter goes,
// Ctrl+W or Shift+Delete closes the highlighted tab and keeps the list open, Escape closes it.
Popup {
    id: root

    required property ListModel tabs
    required property int currentIndex
    property var recent: []
    onRecentChanged: if (visible) refresh()
    property int cornerRadius: 8

    signal activate(int index)
    signal closeTab(int index)
    signal reopen(int position)

    property var matches: []
    property int selected: 0

    modal: false
    focus: true
    padding: 6
    width: Math.min(520, (parent ? parent.width : 520) - 24)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: 56
    closePolicy: Popup.CloseOnPressOutside

    function isSubsequence(needle, haystack) {
        let ni = 0;
        const nlen = needle.length;
        for (let hi = 0; hi < haystack.length && ni < nlen; ++hi) {
            if (haystack.charCodeAt(hi) === needle.charCodeAt(ni))
                ni++;
        }
        return ni === nlen;
    }

    function openSwitcher() {
        query.text = "";
        refresh();
        if (matches.length > 1 && matches[0].index === currentIndex && matches[1].lastActiveAt > 0) {
            // Ping-pong: Ctrl+K, Enter jumps straight to the previously active tab, but only to
            // one that was really used (restored tabs that were never shown carry no stamp).
            selected = 1;
        } else {
            // Without MRU timestamps, highlight the active tab so Down picks its neighbour.
            selected = Math.max(0, matches.findIndex(m => m.index === currentIndex));
        }
        open();
        query.forceActiveFocus();
        list.positionViewAtIndex(selected, ListView.Contain);
    }

    function refresh() {
        const words = query.text.toLowerCase().split(/\s+/).filter(w => w.length > 0);
        if (words.length === 0) {
            const rows = [];
            let hasMru = false;
            for (let i = 0; i < tabs.count; ++i) {
                const tab = tabs.get(i);
                const ts = (typeof tab.lastActiveAt === "number" && tab.lastActiveAt > 0) ? tab.lastActiveAt : 0;
                if (ts > 0)
                    hasMru = true;
                rows.push({
                    index: i,
                    title: tab.title || tab.url,
                    url: tab.url,
                    icon: tab.icon || "",
                    audible: tab.audible === true,
                    muted: tab.muted === true,
                    lastActiveAt: ts
                });
            }
            if (hasMru) {
                rows.sort(function(a, b) {
                    return (b.lastActiveAt - a.lastActiveAt) || (a.index - b.index);
                });
            }
            matches = withRecent(rows, words);
            selected = Math.min(selected, Math.max(0, matches.length - 1));
            return;
        }

        // Best first: every word is in the title; then rows that need the address for a word
        // (so "page 1" picks "Page 1", not "Page 2" at 127.0.0.1). Within each, a title that
        // starts with the first word goes first.
        const titlePrefix = [];
        const titleOnly = [];
        const prefix = [];
        const substring = [];
        const fuzzyTitle = [];
        const fuzzyUrl = [];
        const allowFuzzy = words.length === 1 && words[0].length >= 2;
        const token = words[0];

        for (let i = 0; i < tabs.count; ++i) {
            const tab = tabs.get(i);
            const title = (tab.title || "").toLowerCase();
            const url = (tab.url || "").toLowerCase();
            const row = {
                index: i,
                title: tab.title || tab.url,
                url: tab.url,
                icon: tab.icon || "",
                audible: tab.audible === true,
                muted: tab.muted === true
            };
            if (words.every(w => title.includes(w))) {
                (title.startsWith(token) ? titlePrefix : titleOnly).push(row);
            } else if (words.every(w => title.includes(w) || url.includes(w))) {
                (title.startsWith(token) ? prefix : substring).push(row);
            } else if (allowFuzzy) {
                if (isSubsequence(token, title))
                    fuzzyTitle.push(row);
                else if (isSubsequence(token, url))
                    fuzzyUrl.push(row);
            }
        }
        matches = withRecent(titlePrefix.concat(titleOnly, prefix, substring, fuzzyTitle, fuzzyUrl), words);
        selected = Math.min(selected, Math.max(0, matches.length - 1));
    }

    function withRecent(rows, words) {
        for (let i = recent.length - 1; i >= 0; --i) {
            const tab = recent[i];
            const haystack = (tab.title + " " + tab.url).toLowerCase();
            if (words.every(w => haystack.includes(w)))
                rows.push({ position: i, title: tab.title, url: tab.url, icon: "" });
        }
        return rows;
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
        const target = matches[row];
        close();
        if (target.position !== undefined)
            reopen(target.position);
        else
            activate(target.index);
    }

    function closeSelected() {
        if (selected < 0 || selected >= matches.length || matches[selected].position !== undefined)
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
            placeholderText: root.recent.length ? "Find open or recently closed tabs" : "Find an open tab"
            placeholderTextColor: theme.mutedText
            color: theme.textStrong
            selectedTextColor: theme.accentForeground
            selectionColor: theme.accent
            font.pixelSize: 14
            Accessible.name: "Find open or recently closed tabs by title or address"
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
                } else if (event.key === Qt.Key_Up || event.key === Qt.Key_Backtab
                           || (event.key === Qt.Key_Tab && (event.modifiers & Qt.ShiftModifier))) {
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
            Layout.preferredHeight: Math.min(contentHeight, 9 * 46, Math.max(46, root.parent.height - 132))
            clip: true
            model: root.matches
            currentIndex: root.selected
            boundsBehavior: Flickable.StopAtBounds
            Accessible.role: Accessible.List
            Accessible.name: "Open and recently closed tabs"

            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 46
                radius: Math.min(root.cornerRadius, 6)
                readonly property bool picked: index === root.selected
                readonly property bool closed: modelData.position !== undefined
                readonly property bool tinted: picked || rowMouse.containsMouse
                color: picked ? Qt.alpha(theme.accent, 0.22) : (rowMouse.containsMouse ? Qt.alpha(theme.accent, 0.12) : "transparent")
                Accessible.role: Accessible.ListItem
                Accessible.name: (closed ? "Reopen " : "") + modelData.title + ", " + modelData.url
                Accessible.selected: picked
                Accessible.onPressAction: root.go(index)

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
                        Layout.minimumWidth: 0
                        Text {
                            width: parent.width
                            text: row.modelData.title
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: row.tinted ? theme.onTintStrong : theme.textStrong
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Text {
                            width: parent.width
                            text: (row.modelData.muted ? "Muted · " : (row.modelData.audible ? "Playing · " : ""))
                                  + row.modelData.url
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            color: row.tinted ? theme.onTintMuted : theme.mutedText
                            font.pixelSize: 14
                        }
                    }

                    Text {
                        visible: row.closed
                        text: "Reopen"
                        color: row.tinted ? theme.onTintLink : theme.linkText
                        font.pixelSize: 14
                        rightPadding: 6
                    }

                    IconButton {
                        icon: "close"
                        buttonSize: 24
                        visible: !row.closed && (rowMouse.containsMouse || row.picked)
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
            text: "No matching tabs"
            color: theme.mutedText
            font.pixelSize: 14
            horizontalAlignment: Text.AlignHCenter
            bottomPadding: 6
        }
    }
}
