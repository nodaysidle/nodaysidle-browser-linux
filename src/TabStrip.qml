import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Tab Pills List
ListView {
    id: tabsList
    required property TabModel tabs
    required property int currentTabIndex
    required property var tabMenu
    signal activate(int position)
    signal closeTab(int position)
    signal moveTab(int from, int to)
    signal toggleTabMute(int position)

    readonly property var styleHints: Qt.styleHints
    property int dropIndex: -1
    orientation: ListView.Horizontal
    model: tabs
    spacing: 4
    clip: true
    Accessible.role: Accessible.PageTabList
    Accessible.name: "Open tabs"
    onWidthChanged: Qt.callLater(keepCurrentVisible)
    function keepCurrentVisible() {
        if (currentTabIndex >= 0 && currentTabIndex < count)
            positionViewAtIndex(currentTabIndex, ListView.Contain);
    }
    // A mouse wheel has no horizontal axis. Leave native horizontal
    // touchpad gestures to the ListView.
    WheelHandler {
        target: null
        enabled: tabsList.contentWidth > tabsList.width
        acceptedDevices: PointerDevice.Mouse
        onWheel: function(event) {
            const left = tabsList.originX;
            const right = left + tabsList.contentWidth - tabsList.width;
            tabsList.contentX = Math.max(left, Math.min(right, tabsList.contentX - event.angleDelta.y));
        }
    }

    delegate: Rectangle {
        id: tabPill
        readonly property bool pinned: index < tabs.pinnedCount
        readonly property bool compact: width < 150
        width: pinned ? 64 : Math.max(124, Math.min(260,
            (tabsList.width + tabsList.spacing - tabs.pinnedCount * (64 + tabsList.spacing))
            / Math.max(1, tabs.count - tabs.pinnedCount) - tabsList.spacing))
        height: tabsList.height
        radius: Math.min(theme.radius, 10)
        color: index === currentTabIndex ? theme.surface : (pillHover.hovered ? Qt.alpha(theme.surface, 0.5) : "transparent")
        border.color: activeFocus || tabsList.dropIndex === index ? theme.focusRing : (index === currentTabIndex ? theme.line : "transparent")

        activeFocusOnTab: true
        Accessible.role: Accessible.PageTab
        Accessible.name: (pinned ? "Pinned, " : "") + (model.title || "New tab")
        Accessible.onPressAction: tabsList.activate(index)
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                tabsList.activate(index);
                event.accepted = true;
            } else if (event.key === Qt.Key_Delete) {
                closeTab(index);
                event.accepted = true;
            } else if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                // A menu opened from the keyboard hangs under its pill, not at the mouse.
                tabMenu.tabIndex = index;
                tabMenu.popup(tabPill, 0, tabPill.height);
                event.accepted = true;
            }
        }

        // Active accent indicator bar at bottom
        Rectangle {
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 2
            radius: 1
            color: theme.accent
            visible: index === currentTabIndex
        }

        HoverHandler { id: pillHover }
        ToolTip.visible: pillHover.hovered && (pinned || tabLabel.truncated) && !tabMenu.visible
        ToolTip.delay: 450
        ToolTip.text: tabLabel.text

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            property real startX
            property bool dragging: false
            preventStealing: true
            cursorShape: dragging ? Qt.ClosedHandCursor : Qt.PointingHandCursor
            onPressed: function(mouse) {
                startX = mouse.x;
                dragging = false;
            }
            onPositionChanged: function(mouse) {
                if (!(mouse.buttons & Qt.LeftButton))
                    return;
                if (!dragging && Math.abs(mouse.x - startX) < tabsList.styleHints.startDragDistance)
                    return;
                dragging = true;
                const pt = mapToItem(tabsList.contentItem, mouse.x, 1);
                const hit = tabsList.indexAt(pt.x, 1);
                if (hit >= 0)
                    tabsList.dropIndex = tabs.destination(index, hit);
            }
            onCanceled: tabsList.dropIndex = -1
            onReleased: {
                const target = tabsList.dropIndex;
                tabsList.dropIndex = -1;
                if (dragging && target >= 0)
                    moveTab(index, target);
            }
            onClicked: function(mouse) {
                if (dragging)
                    return;
                if (mouse.button === Qt.MiddleButton) {
                    closeTab(index);
                } else if (mouse.button === Qt.RightButton) {
                    tabMenu.tabIndex = index;
                    tabMenu.popup();
                } else {
                    tabsList.activate(index);
                }
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: tabPill.compact ? 6 : 10
            anchors.rightMargin: tabPill.compact ? 4 : 8
            spacing: tabPill.compact ? 3 : 6

            Text {
                visible: tabPill.pinned
                text: ""
                color: theme.linkText
                Accessible.ignored: true
            }
            // Site icon; the accent dot shows while loading or when the site has none
            Image {
                id: favicon
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                sourceSize: Qt.size(28, 28)
                source: model.icon
                visible: !model.loading && model.icon !== "" && status === Image.Ready
            }
            Rectangle {
                Layout.preferredWidth: 6
                Layout.preferredHeight: 6
                radius: 3
                color: model.loading ? theme.accent : theme.mutedText
                visible: !favicon.visible && model.loading
            }

            Text {
                id: tabLabel
                visible: !tabPill.pinned || !favicon.visible
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: model.title && model.title.length > 0 ? model.title : "Loading..."
                textFormat: Text.PlainText
                color: index === currentTabIndex ? theme.textStrong
                       : (model.unloaded ? theme.mutedText : theme.text)
                font.pixelSize: 14
                elide: Text.ElideRight
            }

            // Audio / Mute button when a tab is audible or muted
            IconButton {
                icon: model.muted ? "muted" : "volume"
                buttonSize: 24
                cornerRadius: 10
                accessibleName: model.muted ? "Unmute tab" : "Mute tab"
                visible: (model.audible || model.muted) && !tabPill.compact
                onClicked: toggleTabMute(index)
            }

            // Close Button
            IconButton {
                icon: "close"
                buttonSize: 24
                cornerRadius: 12
                accessibleName: "Close tab"
                visible: !tabPill.pinned && (pillHover.hovered || index === currentTabIndex || activeFocus)
                onClicked: closeTab(index)
            }
        }
    }

    // Fade the end of the strip when the pills overflow it.
    Rectangle {
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        z: 2
        width: 20
        visible: !tabsList.atXEnd
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 1.0; color: theme.chrome }
        }
    }
}
