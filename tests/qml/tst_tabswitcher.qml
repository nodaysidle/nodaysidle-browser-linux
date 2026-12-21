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
    property int reopened: -1

    TabSwitcher {
        id: switcher
        parent: host
        tabs: tabs
        currentIndex: 1
        onActivate: function(index) { host.activated.push(index); }
        onReopen: function(position) { host.reopened = position; }
        onCloseTab: function(index) { tabs.remove(index); }
    }

    TestCase {
        name: "TabSwitcher"
        when: windowShown

        function init() {
            host.width = 800;
            host.height = 600;
            switcher.currentIndex = 1;
            tabs.clear();
            tabs.append({ title: "GitHub · nodaysidle", url: "https://github.com/nodaysidle", icon: "", audible: false, muted: false });
            tabs.append({ title: "Arch Wiki: Hyprland", url: "https://wiki.archlinux.org/title/Hyprland", icon: "", audible: false, muted: false });
            tabs.append({ title: "YouTube", url: "https://www.youtube.com/watch?v=x", icon: "", audible: true, muted: false });
            tabs.append({ title: "Hacker News", url: "https://news.ycombinator.com/", icon: "", audible: false, muted: false });
            host.activated = [];
            host.reopened = -1;
            switcher.recent = [];
            switcher.openSwitcher();
            tryCompare(switcher, "opened", true);
        }

        function cleanup() {
            switcher.close();
            tryCompare(switcher, "visible", false);
            host.width = 800;
            host.height = 600;
            switcher.currentIndex = 1;
        }

        function findCloseButton(item, title) {
            if (!item)
                return null;
            if (item.Accessible && item.Accessible.name === "Close tab " + title)
                return item;
            const kids = item.children || [];
            for (let i = 0; i < kids.length; ++i) {
                const found = findCloseButton(kids[i], title);
                if (found)
                    return found;
            }
            return null;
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

        function test_reopenOlderMatchingTabWithoutClosingAnother() {
            switcher.recent = [{ title: "Work notes", url: "https://example.com/notes" },
                               { title: "Work queue", url: "https://example.com/issues" }];
            typeText("work");
            compare(switcher.matches.length, 2);
            compare(switcher.matches[0].position, 1);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Delete, Qt.ShiftModifier);
            compare(tabs.count, 4);
            keyClick(Qt.Key_Return);
            compare(host.reopened, 0);
            compare(host.activated, []);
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

        function test_tab_and_shift_tab_wrap() {
            // Opens on index 1 (4 tabs total: 0..3).
            compare(switcher.selected, 1);
            keyClick(Qt.Key_Tab);
            compare(switcher.selected, 2, "Tab moves down");
            keyClick(Qt.Key_Tab);
            compare(switcher.selected, 3);
            keyClick(Qt.Key_Tab);
            compare(switcher.selected, 0, "Tab wraps to first");

            // Shift+Tab via Key_Backtab (XKB ISO_Left_Tab).
            keyClick(Qt.Key_Backtab);
            compare(switcher.selected, 3, "Key_Backtab wraps up to last");
            keyClick(Qt.Key_Backtab);
            compare(switcher.selected, 2, "Key_Backtab moves up");

            // Shift+Tab via Key_Tab + Qt.ShiftModifier.
            keyClick(Qt.Key_Tab, Qt.ShiftModifier);
            compare(switcher.selected, 1, "Key_Tab + ShiftModifier moves up");
            keyClick(Qt.Key_Tab, Qt.ShiftModifier);
            compare(switcher.selected, 0);
            keyClick(Qt.Key_Tab, Qt.ShiftModifier);
            compare(switcher.selected, 3, "Key_Tab + ShiftModifier wraps up to last");
        }

        function test_page_up_and_page_down() {
            switcher.close();
            tryCompare(switcher, "visible", false);
            tabs.clear();
            for (let i = 0; i < 12; ++i)
                tabs.append({ title: "Tab " + i, url: "https://example.com/" + i, icon: "", audible: false, muted: false });
            switcher.currentIndex = 0;
            switcher.openSwitcher();
            tryCompare(switcher, "opened", true);
            compare(switcher.selected, 0);

            keyClick(Qt.Key_PageDown);
            compare(switcher.selected, 8, "PageDown jumps forward by 8");
            keyClick(Qt.Key_PageDown);
            compare(switcher.selected, 11, "PageDown clamps at the last tab");
            keyClick(Qt.Key_PageUp);
            compare(switcher.selected, 3, "PageUp jumps back by 8");
            keyClick(Qt.Key_PageUp);
            compare(switcher.selected, 0, "PageUp clamps at the first tab");
        }

        function test_narrow_parent_width_clamp() {
            compare(switcher.width, 520, "capped at 520 on wide parent");
            host.width = 420;
            compare(switcher.width, 396, "clamped to parent.width - 24 on narrow parent");
        }

        function test_row_close_button_click() {
            waitForRendering(switcher.contentItem);
            const closeBtn = findCloseButton(switcher.contentItem, "Arch Wiki: Hyprland");
            verify(closeBtn !== null, "found close button on the highlighted row");
            mouseClick(closeBtn);
            compare(tabs.count, 3, "clicking row close button closes that tab");
            verify(switcher.visible, "switcher stays open after row close click");
            compare(switcher.matches.length, 3);
            compare(switcher.matches[1].title, "YouTube", "remaining tabs shift cleanly");
        }

        function test_mru_ordering_and_previous_tab_preselection() {
            switcher.close();
            tryCompare(switcher, "visible", false);
            tabs.clear();
            // Tab 1 is active (newest), Tab 3 was previous, Tab 0 and Tab 2 share a timestamp (tie-break by index).
            tabs.append({ title: "Oldest A", url: "https://a.example/", icon: "", audible: false, muted: false, lastActiveAt: 100 });
            tabs.append({ title: "Current Tab", url: "https://current.example/", icon: "", audible: false, muted: false, lastActiveAt: 500 });
            tabs.append({ title: "Oldest B", url: "https://b.example/", icon: "", audible: false, muted: false, lastActiveAt: 100 });
            tabs.append({ title: "Previous Tab", url: "https://prev.example/", icon: "", audible: false, muted: false, lastActiveAt: 400 });
            switcher.currentIndex = 1;
            switcher.openSwitcher();
            tryCompare(switcher, "opened", true);

            compare(switcher.matches.length, 4);
            compare(switcher.matches[0].index, 1, "most recent tab is first");
            compare(switcher.matches[1].index, 3, "previously active tab is second");
            compare(switcher.matches[2].index, 0, "tie breaks by original tab index");
            compare(switcher.matches[3].index, 2, "tie breaks by original tab index");
            compare(switcher.selected, 1, "previously active tab is pre-selected for Ctrl+K, Enter ping-pong");

            keyClick(Qt.Key_Return);
            compare(host.activated, [3], "Enter immediately switches to the previously active tab");
        }

        function test_restored_tabs_are_never_preselected() {
            switcher.close();
            tryCompare(switcher, "visible", false);
            tabs.clear();
            // After a restart only the tab that was shown carries a stamp; the restored ones
            // were never used in this run.
            tabs.append({ title: "Restored A", url: "https://a.example/", icon: "", audible: false, muted: false, lastActiveAt: 0 });
            tabs.append({ title: "Shown Tab", url: "https://shown.example/", icon: "", audible: false, muted: false, lastActiveAt: 700 });
            tabs.append({ title: "Restored B", url: "https://b.example/", icon: "", audible: false, muted: false, lastActiveAt: 0 });
            tabs.append({ title: "Restored C", url: "https://c.example/", icon: "", audible: false, muted: false, lastActiveAt: 0 });
            switcher.currentIndex = 1;
            switcher.openSwitcher();
            tryCompare(switcher, "opened", true);

            compare(switcher.matches[0].index, 1, "the shown tab leads");
            compare(switcher.matches[switcher.selected].index, 1, "no restored tab is pre-selected");
            keyClick(Qt.Key_Down);
            compare(switcher.matches[switcher.selected].index, 0, "Down still walks the restored tabs in strip order");
        }

        function test_words_in_the_title_outrank_words_found_only_in_the_address() {
            switcher.close();
            tryCompare(switcher, "visible", false);
            tabs.clear();
            tabs.append({ title: "Page 2", url: "http://127.0.0.1:8000/p2", icon: "", audible: false, muted: false });
            tabs.append({ title: "Page 1", url: "http://127.0.0.1:8000/p1", icon: "", audible: false, muted: false });
            tabs.append({ title: "Notes", url: "http://127.0.0.1:8000/page", icon: "", audible: false, muted: false });
            switcher.currentIndex = 2;
            switcher.openSwitcher();
            tryCompare(switcher, "opened", true);

            typeText("page 1");
            compare(switcher.matches.length, 3, "every tab has both words in its title or address");
            compare(switcher.matches[0].index, 1, "the tab titled Page 1 is first");
            compare(switcher.matches[1].index, 0, "Page 2 matches 1 only through its address");
            compare(switcher.matches[2].index, 2, "a tab matching only by address is last");
            switcher.close();
        }

        function test_subsequence_fuzzy_match() {
            switcher.close();
            tryCompare(switcher, "visible", false);
            tabs.clear();
            tabs.append({ title: "GitHub Pull Requests", url: "https://github.com/org/repo/pulls", icon: "", audible: false, muted: false });
            tabs.append({ title: "ghpr Docs", url: "https://docs.example.com/ghpr", icon: "", audible: false, muted: false });
            tabs.append({ title: "Notes about ghpr", url: "https://notes.example.com/", icon: "", audible: false, muted: false });
            tabs.append({ title: "Unrelated Page", url: "https://example.org/", icon: "", audible: false, muted: false });
            switcher.currentIndex = 3;
            switcher.openSwitcher();
            tryCompare(switcher, "opened", true);

            typeText("ghpr");
            compare(switcher.matches.length, 3, "prefix, substring, and subsequence all match");
            compare(switcher.matches[0].index, 1, "title prefix match ranks first");
            compare(switcher.matches[1].index, 2, "substring match ranks second");
            compare(switcher.matches[2].index, 0, "subsequence fuzzy match ranks third");

            // Pure subsequence query with no substring match.
            switcher.close();
            switcher.openSwitcher();
            tryCompare(switcher, "opened", true);
            typeText("gprq");
            compare(switcher.matches.length, 1, "subsequence matches GitHub Pull Requests");
            compare(switcher.matches[0].index, 0);
            keyClick(Qt.Key_Return);
            compare(host.activated, [0]);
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
