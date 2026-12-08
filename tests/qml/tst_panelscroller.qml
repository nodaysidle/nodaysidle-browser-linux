import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtTest
import "../../src"

// A side panel's scroller in a window shorter than the panel: the focused control stays in view,
// also when it is focused before the panel's first layout (Settings with the custom search field).
Item {
    id: host
    width: 300
    height: 600

    PanelScroller {
        id: scroller
        width: 300
        height: 0
        content: column
    }

    ColumnLayout {
        id: column
        parent: scroller.contentItem
        width: scroller.width
        height: scroller.contentHeight
        spacing: 0

        TextField {
            id: topField
            Layout.fillWidth: true
            Layout.preferredHeight: 40
        }

        Repeater {
            model: 20
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                color: "transparent"
            }
        }

        TextField {
            id: bottomField
            Layout.fillWidth: true
            Layout.preferredHeight: 40
        }
    }

    TestCase {
        name: "PanelScroller"
        when: windowShown

        function init() {
            scroller.height = 0;
            scroller.contentY = 0;
            host.forceActiveFocus();
        }

        function fullyShown(item) {
            const top = item.mapToItem(scroller.contentItem, 0, 0).y;
            return top >= scroller.contentY - 0.5 && top + item.height <= scroller.contentY + scroller.height + 0.5;
        }

        function test_focusBeforeFirstLayoutIsRevealedWhenTheHeightArrives() {
            bottomField.forceActiveFocus();
            verify(bottomField.activeFocus);
            compare(scroller.contentY, 0, "no scrolling while the scroller has no height");
            scroller.height = 200;
            tryVerify(function() { return fullyShown(bottomField); }, 1000, "bottom field in view");
            verify(scroller.contentY <= column.implicitHeight - scroller.height);
        }

        function test_revealMovesAsLittleAsPossible() {
            scroller.height = 200;
            scroller.contentY = 0;
            topField.forceActiveFocus();
            compare(scroller.contentY, 0, "a control already in view does not scroll");
            bottomField.forceActiveFocus();
            verify(fullyShown(bottomField));
            topField.forceActiveFocus();
            verify(fullyShown(topField));
            compare(scroller.contentY, 0);
        }

        function test_explicitRevealOfAnAlreadyFocusedControl() {
            scroller.height = 200;
            bottomField.forceActiveFocus();
            scroller.contentY = 0;
            verify(!fullyShown(bottomField));
            scroller.reveal(bottomField);
            verify(fullyShown(bottomField));
        }

        function test_shrinkingKeepsTheFocusedControlInView() {
            scroller.height = 900;
            bottomField.forceActiveFocus();
            compare(scroller.contentY, 0, "everything fits");
            scroller.height = 150;
            verify(fullyShown(bottomField));
        }

        function test_itemsOutsideTheScrollerAreIgnored() {
            scroller.height = 200;
            scroller.contentY = 0;
            scroller.reveal(host);
            compare(scroller.contentY, 0);
        }
    }
}
