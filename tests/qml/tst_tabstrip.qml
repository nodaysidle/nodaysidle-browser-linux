import QtQuick
import QtTest
import "../../src"

Item {
    width: 720
    height: 48
    TabModel { id: dataModel }
    TabStrip {
        id: strip
        anchors.fill: parent
        tabs: dataModel
        currentTabIndex: 0
        tabMenu: ({ visible: false })
        onActivate: position => currentTabIndex = position
        onMoveTab: (from, to) => currentTabIndex = dataModel.relocate(from, to, currentTabIndex, false)
    }
    TestCase {
        name: "TabStrip"
        when: windowShown
        function test_drag() {
            for (const title of ["a", "b", "c"])
                dataModel.append({title: title, icon: "", loading: false, muted: false, audible: false, unloaded: false});
            tryCompare(strip, "count", 3);
            waitForRendering(strip);
            mouseDrag(strip, 80, 20, 485, 0, Qt.LeftButton);
            compare(dataModel.get(2).title, "a");
            compare(strip.currentTabIndex, 2);
            tryVerify(() => strip.indexAt(80, 20) === 0);
            waitForRendering(strip);
            mouseClick(strip, 80, 20);
            compare(strip.currentTabIndex, 0);
        }
    }
}
