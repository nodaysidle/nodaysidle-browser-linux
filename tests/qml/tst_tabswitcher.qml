import QtQuick
import QtQuick.Controls
import QtTest
import "../../src"

// The Ctrl+K tab switcher, driven by keys as a person would.
Item {
    id: host
    width: 800
    height: 600

    ListModel { id: tabs }

    property var activated: []

    TabSwitcher {
        id: switcher
        parent: host
        tabs: tabs
        currentIndex: 1
        onActivate: function(index) { host.activated.push(index); }
        onCloseTab: function(index) { tabs.remove(index); }
    }

    TestCase {
        name: "TabSwitcher"
        when: windowShown

        function init() {
            tabs.clear();
            tabs.append({ title: "GitHub · nodaysidle", url: "https://github.com/nodaysidle", icon: "", audible: false, muted: false });
            tabs.append({ title: "Arch Wiki: Hyprland", url: "https://wiki.archlinux.org/title/Hyprland", icon: "", audible: false, muted: false });
            tabs.append({ title: "YouTube", url: "https://www.youtube.com/watch?v=x", icon: "", audible: true, muted: false });
            tabs.append({ title: "Hacker News", url: "https://news.ycombinator.com/", icon: "", audible: false, muted: false });
            host.activated = [];
            switcher.openSwitcher();
            tryCompare(switcher, "opened", true);
        }

        function cleanup() {
            switcher.close();
            tryCompare(switcher, "visible", false);
        }

        function typeText(text) {
            for (let i = 0; i < text.length; ++i)
                keyClick(text[i]);
        }

        function test_opens_on_the_active_tab() {
            compare(switcher.matches.length, 4);
            compare(switcher.matches[switcher.selected].index, 1, "the active tab is highlighted");
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            compare(host.activated, [2], "Down then Enter goes to the next tab");
            compare(switcher.visible, false, "Enter closes the switcher");
        }

        function test_filters_by_title_and_address() {
            typeText("wiki");
            compare(switcher.matches.length, 1);
            compare(switcher.matches[0].index, 1);
            keyClick(Qt.Key_Return);
            compare(host.activated, [1]);
        }

        function test_every_word_must_match() {
            typeText("github nodays");
            compare(switcher.matches.length, 1, "two words, both in one tab");
            compare(switcher.matches[0].index, 0);
            typeText(" zzz");
            compare(switcher.matches.length, 0, "a word no tab has leaves no match");
            keyClick(Qt.Key_Return);
            compare(host.activated, [], "Enter with no match does nothing");
        }

        function test_matching_ignores_case_and_ranks_title_starts_first() {
            // "h" is in every address (https); the tabs whose title starts with it come first.
            typeText("H");
            compare(switcher.matches.length, 4);
            compare(switcher.matches[0].index, 3, "Hacker News starts with h");
            compare(switcher.selected, 0, "typing highlights the first match");
        }

        function test_arrows_wrap() {
            typeText("o");
            const n = switcher.matches.length;
            verify(n > 1);
            keyClick(Qt.Key_Up);
            compare(switcher.selected, n - 1, "Up from the first goes to the last");
            keyClick(Qt.Key_Down);
            compare(switcher.selected, 0, "Down from the last goes to the first");
        }

        function test_shift_delete_closes_the_highlighted_tab_and_stays_open() {
            typeText("youtube");
            compare(switcher.matches[0].index, 2);
            keyClick(Qt.Key_Delete, Qt.ShiftModifier);
            compare(tabs.count, 3, "the tab is closed");
            verify(switcher.visible, "the switcher stays open");
            compare(switcher.matches.length, 0, "the closed tab is no longer listed");
            keyClick(Qt.Key_Backspace);
            for (let i = 0; i < 7; ++i)
                keyClick(Qt.Key_Backspace);
            compare(switcher.matches.length, 3);
            compare(switcher.matches[2].index, 2, "indices follow the model after a close");
            compare(switcher.matches[2].title, "Hacker News");
        }

        function test_plain_delete_edits_the_query() {
            typeText("wikiX");
            keyClick(Qt.Key_Left);
            keyClick(Qt.Key_Delete);
            compare(tabs.count, 4, "Delete without Shift does not close a tab");
            compare(switcher.matches.length, 1);
        }

        function test_reopening_clears_the_query() {
            typeText("wiki");
            switcher.close();
            switcher.openSwitcher();
            compare(switcher.matches.length, 4);
        }
    }
}
