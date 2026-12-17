import QtQuick
import QtQuick.Controls
import QtTest
import "../../src"

// Regression tests for Bookmarks UI & functional polish:
// 1. Horizontal bookmarks bar chips align identically on Y (no 2px drop on chip 0).
// 2. Bookmark folder menu grows up to 320px based on un-elided FontMetrics width.
// 3. Private-mode bookmark delete guard refuses without showing "Bookmark deleted" + Undo,
//    and disables Delete Bookmark in the context menu.
// 4. Address-bar star button disables (dimmed opacity, arrow cursor, no focus/click) on
//    unbookmarkable pages (null view, empty URL, qrc:, about:).
Item {
    id: host
    width: 640
    height: 360

    QtObject {
        id: backend
        property bool privateSession: false
        property var notices: []
        property var removedUrls: []
        property var bookmarkedUrls: ["https://archlinux.org/"]
        function notice(msg) { notices = notices.concat([msg]); }
        function removeBookmark(url) {
            if (privateSession) {
                notice("Bookmarks cannot be changed in a private window");
                return;
            }
            removedUrls = removedUrls.concat([url]);
        }
        function undoRemoveBookmark() {}
        function isBookmarked(url) { return bookmarkedUrls.indexOf(url) >= 0; }
    }

    property var undoCalls: []
    property int toggleCalls: 0

    function showUndo(message, action) {
        undoCalls = undoCalls.concat([{ message: message, hasAction: typeof action === "function" }]);
    }

    function removeBookmarkWithUndo(url) {
        if (backend.privateSession) {
            backend.notice("Bookmarks cannot be changed in a private window");
            return;
        }
        backend.removeBookmark(url);
        showUndo("Bookmark deleted", function () { backend.undoRemoveBookmark(); });
    }

    function isBookmarkableUrl(url) {
        const norm = (url || "").trim().toLowerCase();
        return norm.length > 0 && !norm.startsWith("qrc:") && !norm.startsWith("about:");
    }

    // 1. Horizontal bookmarks bar using wrapper delegate + centered 24px pill.
    Rectangle {
        id: bookmarksBar
        width: 560
        height: 28
        color: theme.chrome

        ListView {
            id: bookmarksBarList
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            orientation: ListView.Horizontal
            spacing: 8
            clip: true
            model: [
                { title: "Arch Wiki", url: "https://wiki.archlinux.org/" },
                { title: "Qt Documentation", url: "https://doc.qt.io/" },
                { title: "MDN Web Docs", url: "https://developer.mozilla.org/" },
                { title: "Engineering", children: [{ title: "Wayland Protocol Specification", url: "https://wayland.freedesktop.org/" }] }
            ]

            delegate: Item {
                id: bmDelegate
                required property var modelData
                height: bookmarksBarList.height
                width: bmItem.width
                readonly property Rectangle pill: bmItem

                Rectangle {
                    id: bmItem
                    readonly property var itemData: bmDelegate.modelData
                    readonly property bool isFolder: itemData.children !== undefined
                    anchors.verticalCenter: parent.verticalCenter
                    height: 24
                    width: Math.min(180, bmText.implicitWidth + 16)
                    radius: 4
                    color: "transparent"

                    Text {
                        id: bmText
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: bmItem.isFolder ? bmItem.itemData.title + " ▾" : bmItem.itemData.title
                        textFormat: Text.PlainText
                        color: theme.text
                        font.pixelSize: 12
                    }
                }
            }
        }
    }

    // 2. Bookmark folder menu width calculation with FontMetrics.
    FontMetrics {
        id: bookmarkFolderMetrics
        font.pixelSize: 12
    }

    ThemedMenu {
        id: bookmarkFolderMenu
        property var folderItems: []
        width: {
            let maxText = 0;
            const items = folderItems || [];
            for (let i = 0; i < items.length; ++i) {
                const title = (items[i] && items[i].title) ? String(items[i].title) : "";
                const measured = Math.max(bookmarkFolderMetrics.advanceWidth(title),
                                          bookmarkFolderMetrics.boundingRect(title).width);
                maxText = Math.max(maxText, Math.ceil(measured));
            }
            return Math.min(320, Math.max(200, maxText + leftPadding + rightPadding + 26));
        }

        Repeater {
            model: bookmarkFolderMenu.folderItems
            ThemedMenuItem {
                required property var modelData
                text: modelData.title
            }
        }
    }

    // 3. Bookmark context menu with Delete Bookmark disabled in private mode.
    ThemedMenu {
        id: bookmarkContextMenu
        property string bookmarkUrl: ""
        ThemedMenuItem {
            id: openInNewTabItem
            text: "Open in New Tab"
        }
        ThemedMenuItem {
            id: deleteBookmarkItem
            text: "Delete Bookmark"
            enabled: !backend.privateSession
            onTriggered: host.removeBookmarkWithUndo(bookmarkContextMenu.bookmarkUrl)
        }
    }

    // 4. Address-bar star button mirroring Main.qml's enabled/opacity/cursor bindings.
    property var activeView: null
    readonly property string activeUrlStr: activeView ? String(activeView.url) : ""

    Rectangle {
        id: bookmarkStarButton
        x: 12
        y: 44
        width: 24
        height: 24
        readonly property bool canBookmark: host.activeView !== null && host.isBookmarkableUrl(host.activeUrlStr)
        enabled: canBookmark
        opacity: enabled ? 1.0 : 0.4
        activeFocusOnTab: enabled
        readonly property bool starred: canBookmark ? backend.isBookmarked(host.activeUrlStr) : false
        Accessible.role: Accessible.Button
        Accessible.name: !enabled ? "This page cannot be bookmarked"
                         : (starred ? "Remove bookmark" : "Bookmark this page")
        Accessible.onPressAction: if (enabled) host.toggleCalls++
        Keys.onPressed: function(event) {
            if (enabled && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)) {
                host.toggleCalls++;
                event.accepted = true;
            }
        }

        MouseArea {
            id: starHover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: bookmarkStarButton.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: if (bookmarkStarButton.enabled) host.toggleCalls++
        }
    }

    TestCase {
        name: "BookmarksPolish"
        when: windowShown

        function init() {
            backend.privateSession = false;
            backend.notices = [];
            backend.removedUrls = [];
            host.undoCalls = [];
            host.toggleCalls = 0;
            host.activeView = null;
            bookmarkFolderMenu.folderItems = [];
        }

        function test_allBookmarkChipsAlignIdenticallyOnY() {
            wait(0);
            verify(bookmarksBarList.count >= 4);
            const firstDelegate = bookmarksBarList.itemAtIndex(0);
            verify(firstDelegate !== null, "chip 0 delegate instantiated");
            const firstY = firstDelegate.pill.mapToItem(bookmarksBar, 0, 0).y;
            compare(firstY, 2, "24px pill inside 28px bar centers at y=2");
            for (let i = 1; i < bookmarksBarList.count; ++i) {
                const d = bookmarksBarList.itemAtIndex(i);
                verify(d !== null, "chip " + i + " instantiated");
                compare(d.pill.mapToItem(bookmarksBar, 0, 0).y, firstY,
                        "chip " + i + " aligns on exact same Y as chip 0");
            }
        }

        function test_folderMenuWidthExpandsUpTo320pxForLongTitles() {
            bookmarkFolderMenu.folderItems = [{ title: "Docs", url: "https://example.com" }];
            compare(bookmarkFolderMenu.width, 200, "short folder titles stay at 200px minimum");

            bookmarkFolderMenu.folderItems = [
                { title: "Wayland Protocol Specification Reference", url: "https://wayland.freedesktop.org/" }
            ];
            verify(bookmarkFolderMenu.width > 200 && bookmarkFolderMenu.width <= 320,
                   "longer title widens folder menu beyond 200px (got " + bookmarkFolderMenu.width + ")");

            bookmarkFolderMenu.folderItems = [
                { title: "An Extremely Long Bookmark Title That Definitely Exceeds Three Hundred Twenty Pixels Of Width", url: "https://example.com/long" }
            ];
            compare(bookmarkFolderMenu.width, 320, "extra-long folder titles clamp at 320px");
        }

        function test_privateModeDeleteGuardAndDisabledContextMenuItem() {
            backend.privateSession = true;
            compare(deleteBookmarkItem.enabled, false, "Delete Bookmark is disabled in private mode");
            compare(openInNewTabItem.enabled, true, "Open in New Tab stays enabled in private mode");

            host.removeBookmarkWithUndo("https://archlinux.org/");
            compare(backend.removedUrls.length, 0, "private mode does not remove bookmark");
            compare(host.undoCalls.length, 0, "private mode never shows 'Bookmark deleted' Undo toast");
            compare(backend.notices, ["Bookmarks cannot be changed in a private window"]);

            backend.privateSession = false;
            compare(deleteBookmarkItem.enabled, true, "Delete Bookmark is enabled in normal mode");
            host.removeBookmarkWithUndo("https://archlinux.org/");
            compare(backend.removedUrls, ["https://archlinux.org/"]);
            compare(host.undoCalls.length, 1);
            compare(host.undoCalls[0].message, "Bookmark deleted");
        }

        function test_starButtonDisabledOnUnbookmarkablePages() {
            const unbookmarkable = [
                null,
                { url: "" },
                { url: "   " },
                { url: "qrc:/home.html" },
                { url: "about:blank" },
                { url: "about:srcdoc" }
            ];
            for (let i = 0; i < unbookmarkable.length; ++i) {
                host.activeView = unbookmarkable[i];
                compare(bookmarkStarButton.enabled, false, "star disabled for case " + i);
                compare(bookmarkStarButton.opacity, 0.4, "star dimmed to 0.4 for case " + i);
                compare(bookmarkStarButton.activeFocusOnTab, false, "star skipped by Tab for case " + i);
                compare(starHover.cursorShape, Qt.ArrowCursor, "star uses ArrowCursor for case " + i);
                mouseClick(bookmarkStarButton);
                bookmarkStarButton.Accessible.pressAction();
                compare(host.toggleCalls, 0, "disabled star ignores click and pressAction for case " + i);
            }

            host.activeView = { url: "https://archlinux.org/" };
            compare(bookmarkStarButton.enabled, true, "star enabled for https page");
            compare(bookmarkStarButton.opacity, 1.0, "star full opacity for https page");
            compare(bookmarkStarButton.activeFocusOnTab, true, "star reachable by Tab for https page");
            compare(starHover.cursorShape, Qt.PointingHandCursor, "star uses PointingHandCursor for https page");
            compare(bookmarkStarButton.starred, true, "bookmarked https page shows starred state");
            mouseClick(bookmarkStarButton);
            compare(host.toggleCalls, 1, "enabled star handles click");
        }
    }
}
