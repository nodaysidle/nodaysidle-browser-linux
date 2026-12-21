import QtQuick
import QtQuick.Controls
import QtTest
import "../../src"

// F1 / Ctrl+? shortcuts overlay: must close on Escape, F1 and Ctrl+? even while modal.
Item {
    id: host
    width: 800
    height: 600

    property int closedCount: 0

    ShortcutsOverlay {
        id: overlay
        parent: host
        onClosed: host.closedCount++
    }

    TestCase {
        name: "ShortcutsOverlay"
        when: windowShown

        function init() {
            host.closedCount = 0;
            overlay.openOverlay();
            tryCompare(overlay, "opened", true);
        }

        function cleanup() {
            overlay.close();
            tryCompare(overlay, "visible", false);
        }

        function test_escapeClosesOverlay() {
            keyClick(Qt.Key_Escape);
            tryCompare(overlay, "visible", false);
            compare(host.closedCount, 1);
        }

        function test_f1ClosesOverlay() {
            keyClick(Qt.Key_F1);
            tryCompare(overlay, "visible", false);
            compare(host.closedCount, 1);
        }

        function test_ctrlQuestionClosesOverlay() {
            keyClick(Qt.Key_Question, Qt.ControlModifier);
            tryCompare(overlay, "visible", false);
            compare(host.closedCount, 1);
        }

        function test_listsWindowDevToolsAndReverseFindShortcuts() {
            const keys = [];
            for (let s = 0; s < overlay.sections.length; ++s) {
                const rows = overlay.sections[s].rows;
                for (let r = 0; r < rows.length; ++r)
                    keys.push(rows[r].keys);
            }
            verify(keys.indexOf("Ctrl+N") >= 0, "Ctrl+N new window shortcut is listed");
            verify(keys.indexOf("F12 / Ctrl+Shift+I") >= 0, "DevTools shortcut is listed");
            verify(keys.indexOf("Ctrl+Shift+G / Shift+F3") >= 0, "Reverse find shortcut is listed");
        }

        function find(item, pred) {
            if (pred(item))
                return item;
            const kids = item.children || [];
            for (let i = 0; i < kids.length; ++i) {
                const hit = find(kids[i], pred);
                if (hit)
                    return hit;
            }
            if (item.contentItem && kids.indexOf(item.contentItem) < 0) {
                const hit = find(item.contentItem, pred);
                if (hit)
                    return hit;
            }
            return null;
        }

        function test_showsScrollIndicatorWhenBangsOverflowFold() {
            const scroller = find(overlay.contentItem, function(i) { return i instanceof PanelScroller; });
            verify(scroller !== null, "ShortcutsOverlay uses PanelScroller for scroll affordance");
            verify(scroller.content !== null, "PanelScroller wraps shortcuts body");
            tryVerify(function() { return scroller.interactive; }, 500, "overlay overflows vertically at 600px window height");
            verify(scroller.content.width <= scroller.width - 10,
                   "shortcuts body clears 3px scrollbar (" + scroller.content.width + " <= " + (scroller.width - 10) + ")");
            const bar = find(scroller, function(i) { return i instanceof Rectangle && i.width === 3; });
            verify(bar !== null && bar.visible, "visible 3px scrollbar indicator is shown when content overflows");
        }

        function test_tiledWindowKeepsShortcutDescriptionsReadable() {
            host.width = 640;
            tryCompare(overlay, "width", 608);
            const item = find(overlay.contentItem, i => i instanceof Text && i.text === "Open typed URL or search in new tab");
            verify(item !== null);
            tryVerify(() => item.width > 0 && !item.truncated && item.paintedWidth <= item.width + 1);
            host.width = 800;
        }
    }
}
