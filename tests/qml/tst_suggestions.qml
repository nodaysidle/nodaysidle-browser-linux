import QtQuick
import QtTest
import "../../src/suggestions.js" as Suggestions

TestCase {
    name: "Suggestions"
    ListModel { id: tabs }
    readonly property string url: "https://example.test/work"

    function init() {
        tabs.clear();
        tabs.append({ title: "Work queue", url: url, lastActiveAt: 1 });
        tabs.append({ title: "Work draft", url: url + "#draft", lastActiveAt: 3 });
        tabs.append({ title: "Work queue", url: url, lastActiveAt: 2 });
        tabs.append({ title: "Work at home", url: "file:///local", lastActiveAt: 4 });
    }

    function test_switchRowsBeforeDistinctHistory() {
        const local = [{ title: "Work", url: url }, { title: "Work log", url: url + "/log" }];
        const rows = Suggestions.combine(tabs, -1, " WORK ", local, 6);
        compare(rows.length, 3);
        compare(rows[0].tabIndex, 1);
        compare(rows[1].tabIndex, 2);
        compare(rows[2].url, url + "/log");
        compare(Suggestions.targetIndex(tabs, rows[2]), -1);
        compare(Suggestions.combine(tabs, 1, "work", local, 1)[0].tabIndex, 2);
        compare(Suggestions.combine(tabs, 1, "  ", [], 6).length, 0);
    }

    function test_staleIndexNeverSwitchesToAnotherPage() {
        const row = Suggestions.combine(tabs, 0, "draft", [], 6)[0];
        tabs.remove(0);
        compare(Suggestions.targetIndex(tabs, row), 0);
        tabs.setProperty(0, "url", url + "/other");
        compare(Suggestions.targetIndex(tabs, row), -1);
    }
}
