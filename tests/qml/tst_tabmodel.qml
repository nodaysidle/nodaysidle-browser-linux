import QtQuick
import QtTest
import "../../src"

TestCase {
    name: "TabOrder"
    TabModel { id: tabs }
    Repeater { id: live; model: tabs; Item {} }

    function init() {
        tabs.clear();
        tabs.pinnedCount = 0;
        for (const name of ["a", "b", "c", "d"])
            tabs.append({ title: name });
    }

    function test_moveRetainsDelegateAndSelection() {
        const c = live.itemAt(2);
        verify(c !== null);
        compare(tabs.relocate(2, 0, 1, false), 2);
        compare(live.itemAt(0), c);
        compare(tabs.relocate(0, 3, 0, false), 3);
        compare(live.itemAt(3), c);
        compare(tabs.relocate(0, 3, 2, false), 1);
    }

    function test_pinsStayTogether() {
        compare(tabs.relocate(3, 0, 3, true), 0);
        compare(tabs.relocate(2, 0, 0, true), 0);
        compare(tabs.pinnedCount, 2);
        compare(tabs.get(1).title, "b");
        compare(tabs.destination(3, 0), 2);
        compare(tabs.destination(0, 3), 1);
        compare(tabs.relocate(0, 0, 0, true), 1);
        compare(tabs.get(1).title, "d");
        tabs.removeTab(0);
        compare(tabs.pinnedCount, 0);
        compare(tabs.relocate(-1, 0, 1, true), 1);
    }
}
