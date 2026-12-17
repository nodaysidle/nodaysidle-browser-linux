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
        function refresh() {}
        function setChecked(id, on) {}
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
    }
}
