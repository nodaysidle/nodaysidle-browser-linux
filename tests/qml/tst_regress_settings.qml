import QtQuick
import QtQuick.Controls
import QtTest
import "../../src"

// Plan 09: the Settings panel's custom search address, with stand-ins for the objects the app
// gives it. Each check fails on the code before the fix its message names.
Item {
    id: host
    width: 420
    height: 900

    QtObject {
        id: prefs
        property var searchEngines: [{ id: "duckduckgo", name: "DuckDuckGo" }]
        property string searchEngine: "duckduckgo"
        property string customSearch: ""
        property bool httpsOnly: false
        property bool webrtcPublicOnly: false
        property bool blockAutoplay: false
        property bool stripTrackingParams: false
        property bool sendGpc: false
        property bool privateSession: false
        property string path: "/settings.json"
        function setCustomSearch(text) {
            if (!/^https:\/\/[^%]*%s[^%]*$/.test(text))
                return false;
            customSearch = text;
            searchEngine = "custom";
            return true;
        }
    }

    QtObject {
        id: listUpdater
        property bool available: false
        property bool busy: false
        property var namedIds: []
        property var lists: []
        property string sourcesNote: ""
        property var toggledCalls: []
        function refresh() {}
        function setChecked(id, on) { toggledCalls = toggledCalls.concat([{ id: id, on: on }]); }
        function updateNow() {}
    }

    QtObject {
        id: adBlocker
        property int listFiles: 0
        property int listDomains: 0
        property int networkRules: 0
        property int cosmeticRules: 0
        property int skippedRules: 0
        property string listsDirectory: "/lists"
    }

    QtObject {
        id: backend
        function openPath(path) {}
    }

    SettingsPanel {
        id: panel
        anchors.fill: parent
    }

    TestCase {
        name: "RegressSettings"
        when: windowShown

        function find(item, test) {
            if (test(item))
                return item;
            const kids = item.children || [];
            for (let i = 0; i < kids.length; ++i) {
                const hit = find(kids[i], test);
                if (hit)
                    return hit;
            }
            if (item.contentItem && kids.indexOf(item.contentItem) < 0) {
                const hit = find(item.contentItem, test);
                if (hit)
                    return hit;
            }
            return null;
        }

        function customField() {
            return find(panel, function(i) { return i instanceof TextField && String(i.Accessible.name).indexOf("Custom search address") === 0; });
        }

        function useButton() {
            return find(panel, function(i) { return i instanceof IconButton && /custom search address/i.test(i.accessibleName); });
        }

        function alert() {
            return find(panel, function(i) { return i instanceof Text && i.Accessible.role === Accessible.AlertMessage; });
        }

        function init() {
            prefs.searchEngine = "duckduckgo";
            prefs.customSearch = "";
            listUpdater.available = false;
            listUpdater.namedIds = [];
            listUpdater.lists = [];
            listUpdater.toggledCalls = [];
            panel.open();
        }

        function test_c84f73b_aRefusedAddressIsReadOut() {
            const field = customField();
            verify(field !== null, "the custom search field is there");
            field.text = "http://example.com/?q=%s";
            panel.useCustom();
            verify(panel.customError.length > 0, "the address is refused");
            compare(field.Accessible.description, panel.customError, "c84f73b: the refusal is the field's description");
            const box = alert();
            verify(box !== null, "c84f73b: the refusal is an alert");
            compare(box.Accessible.name, panel.customError, "c84f73b: the alert reads the refusal");
            verify(box.visible);
        }

        function test_protectionShortcutNeverOptsIntoAList() {
            listUpdater.available = true;
            listUpdater.namedIds = ["example"];
            listUpdater.lists = [{ id: "example", name: "Example list", checked: false }];
            panel.openFilters();
            const first = find(panel, i => i.Accessible.name === "Example list");
            verify(first !== null);
            tryCompare(first, "activeFocus", true);
            compare(listUpdater.toggledCalls, []);
        }

        function test_c84f73b_theUseButtonSaysTheAddressIsInUse() {
            const field = customField();
            const use = useButton();
            verify(field !== null && use !== null);
            compare(use.accessibleName, "Use the custom search address");
            field.text = "https://search.example/?q=%s";
            panel.useCustom();
            compare(panel.customError, "");
            verify(use.active, "the custom address is chosen");
            compare(use.accessibleName, "Custom search address in use", "c84f73b: a screen reader hears that the custom address is in use");
        }

        function test_customFieldUsesThemedSelectionColors() {
            const field = customField();
            verify(field !== null);
            verify(Qt.colorEqual(field.selectionColor, theme.accent), "customField uses theme.accent selectionColor");
            verify(Qt.colorEqual(field.selectedTextColor, theme.accentForeground), "customField uses theme.accentForeground selectedTextColor");
        }

        function test_disabledToggleRowIgnoresActivation() {
            listUpdater.available = false;
            listUpdater.namedIds = ["easylist"];
            listUpdater.lists = [{ id: "easylist", name: "EasyList", named: true, checked: false, status: "Off" }];
            wait(0);
            const row = find(panel, function(i) { return i.Accessible.role === Accessible.CheckBox && String(i.Accessible.name) === "EasyList"; });
            verify(row !== null, "disabled filter list ToggleRow exists");
            compare(row.enabled, false);
            row.Accessible.pressAction();
            row.Accessible.toggleAction();
            compare(listUpdater.toggledCalls.length, 0, "disabled ToggleRow must ignore Accessible press/toggle actions");
        }

        function test_panelContentClearsScrollbarTrack() {
            host.height = 420;
            wait(0);
            const scroller = find(panel, function(i) { return i instanceof PanelScroller; });
            verify(scroller !== null, "SettingsPanel uses PanelScroller");
            verify(scroller.content !== null, "PanelScroller has content item");
            verify(scroller.interactive, "short window makes SettingsPanel scrollable");
            verify(scroller.content.width <= scroller.width - 10,
                   "panelContent width (" + scroller.content.width + ") clears 3px scrollbar in scroller (" + scroller.width + ")");
            const use = useButton();
            const openFolder = find(panel, function(i) { return i instanceof IconButton && i.label === "Open filter list folder"; });
            const updateBtn = find(panel, function(i) { return i instanceof IconButton && i.label === "Update lists now"; });
            verify(use !== null && openFolder !== null && updateBtn !== null);
            const buttons = [use, openFolder, updateBtn];
            for (let idx = 0; idx < buttons.length; ++idx) {
                const b = buttons[idx];
                const rightInScroller = b.mapToItem(scroller, b.width, 0).x;
                verify(rightInScroller <= scroller.width - 10 + 0.5,
                       "button '" + b.label + "' right edge (" + rightInScroller + ") clears scrollbar track at " + (scroller.width - 3));
            }
            host.height = 900;
        }

        function test_actionButtonsHaveVisibleBorderedStylingAndHoverFeedback() {
            listUpdater.available = true;
            wait(0);
            const use = useButton();
            const openFolder = find(panel, function(i) { return i instanceof IconButton && i.label === "Open filter list folder"; });
            const updateBtn = find(panel, function(i) { return i instanceof IconButton && i.label === "Update lists now"; });
            verify(use !== null && openFolder !== null && updateBtn !== null);
            const buttons = [use, openFolder, updateBtn];
            for (let idx = 0; idx < buttons.length; ++idx) {
                const b = buttons[idx];
                compare(b.bordered, true, "Settings button '" + b.label + "' uses bordered secondary styling");
                compare(b.border.width, 1);
                verify(Qt.colorEqual(b.border.color, theme.line), "resting border uses theme.line on '" + b.label + "'");
                verify(b.color.a > 0, "resting fill is visible on '" + b.label + "'");
            }
            // Hovering a bordered button on SettingsPanel (theme.surface) switches to theme.chrome + theme.inputBorder.
            mouseMove(openFolder, openFolder.width / 2, openFolder.height / 2);
            tryVerify(function() { return Qt.colorEqual(openFolder.color, theme.chrome); }, 500,
                      "hovered Settings button uses theme.chrome (distinct from theme.surface)");
            verify(!Qt.colorEqual(openFolder.color, panel.color), "hover fill differs from panel surface");
            verify(Qt.colorEqual(openFolder.border.color, theme.inputBorder), "hovered border strengthens to theme.inputBorder");
            // Focus ring remains theme.focusRing.
            openFolder.forceActiveFocus();
            verify(Qt.colorEqual(openFolder.border.color, theme.focusRing), "focused Settings button uses theme.focusRing");
            mouseMove(host, 1, 1);
        }
    }
}
