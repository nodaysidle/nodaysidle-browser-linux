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
    }
}
