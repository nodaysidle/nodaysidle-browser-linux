import QtQuick
import QtQuick.Controls
import QtTest
import "../../src"

// Plan 09: the Passwords panel, with stand-ins for the vault, the importer and the backend.
// Each check fails on the code before the fix its name gives.
Item {
    id: host
    width: 460
    height: 900

    QtObject {
        id: vault
        signal changed()
        property bool available: true
        property string problem: ""
        property var removed: []
        function list(query) {
            return [
                { id: 1, origin: "https://a.example", username: "alice" },
                { id: 2, origin: "https://b.example", username: "" }
            ];
        }
        function neverList() { return []; }
        function reveal(id) { return "pw-" + id; }
        function remove(id) { removed = removed.concat([id]); }
        function removeNever(origin) {}
        function upsertLogin(site, user, pass) { return true; }
        function generatePassword() { return "generated"; }
    }

    QtObject {
        id: importer
        signal importFinished(var result)
        property bool importing: false
        property var started: []
        function sources() {
            return [{ id: "firefox", label: "Firefox", includesLogins: false },
                    { id: "brave", label: "Brave", includesLogins: true }];
        }
        function importSource(id, passwords) { started = started.concat([{id: id, passwords: passwords}]); }
        function importPasswordsCsv(path) { started = started.concat([path]); }
    }

    QtObject {
        id: backend
        property bool privateSession: false
        function notice(text) {}
        function copySecret(text) {}
    }

    PasswordsPanel {
        id: panel
        anchors.fill: parent
    }

    SignalSpy {
        id: closed
        target: panel
        signalName: "closeRequested"
    }

    TestCase {
        name: "RegressPasswords"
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

        function named(name) {
            return find(panel, function(i) { return String(i.Accessible.name) === name; });
        }

        function list() {
            return find(panel, function(i) { return i instanceof ListView && String(i.Accessible.name) === "Saved logins"; });
        }

        function textIs(s) {
            return find(panel, function(i) { return i instanceof Text && i.text === s && i.visible; });
        }

        function init() {
            vault.removed = [];
            importer.importing = false;
            importer.started = [];
            panel.open();
            list().currentIndex = -1;
            closed.clear();
            wait(0);
        }

        function test_b69a220_enterOnTheCurrentRowShowsItsPassword() {
            const l = list();
            l.forceActiveFocus();
            l.currentIndex = 0;
            keyClick(Qt.Key_Return);
            compare(panel.revealed[1], "pw-1", "b69a220: Enter on the row the keyboard picked shows its password");
        }

        function test_b69a220_theKeyboardsRowShowsItsActionsWithoutAMouse() {
            list().currentIndex = 0;
            wait(0);
            const show = named("Show the password for a.example");
            verify(show !== null, "the row has a Show action");
            verify(show.visible, "b69a220: the current row's Show, Copy and Delete are there without a hover");
        }

        function test_0c9b35c_deletingALoginTakesASecondClick() {
            list().currentIndex = 0;
            wait(0);
            const del = named("Delete the password for a.example");
            verify(del !== null && del.visible, "the row's Delete is there");
            mouseClick(del);
            compare(vault.removed.length, 0, "0c9b35c: one click on Delete removes nothing");
            compare(del.text, "Sure?", "0c9b35c: the first click asks Sure?");
            mouseClick(del);
            compare(vault.removed, [1], "0c9b35c: the second click on the same row removes it");
        }

        function test_d50c2d9_aRunningImportIsShownAndNotStartedAgain() {
            importer.importing = true;
            wait(0);
            verify(textIs("Import passwords CSV") === null, "d50c2d9: the CSV button no longer offers an import while one runs");
            verify(textIs("Importing…") !== null, "d50c2d9: the panel says Importing… while an import runs");
            const firefox = named("Import bookmarks and history from Firefox");
            verify(firefox !== null, "the Firefox source is listed");
            mouseClick(firefox);
            compare(importer.started.length, 0, "d50c2d9: a click while an import runs does not start another");
        }

        function test_importPasswordsRequiresOptInForEachOpening() {
            panel.openImport();
            const opt = named("Include saved passwords where supported");
            tryCompare(opt, "activeFocus", true);
            verify(!opt.checked);
            keyClick(Qt.Key_Space);
            verify(opt.checked);
            mouseClick(named("Import bookmarks, history and passwords from Brave"));
            mouseClick(named("Import bookmarks and history from Firefox"));
            panel.openImport();
            verify(!opt.checked);
            mouseClick(named("Import bookmarks and history from Brave"));
            compare(importer.started, [{id: "brave", passwords: true}, {id: "firefox", passwords: false},
                                       {id: "brave", passwords: false}]);
        }

        function test_8181fa4_aScreenReaderCanNameThePanelsControls() {
            const close = find(panel, function(i) { return i instanceof IconButton && i.accessibleName === "Close passwords"; });
            verify(close !== null, "8181fa4: the close control is a named button");
            verify(named("Search saved passwords") !== null, "8181fa4: the search field has a name");
            list().currentIndex = 0;
            wait(0);
            const copy = named("Copy the password for a.example");
            verify(copy !== null, "8181fa4: a row action names what it does and to which site");
            compare(copy.Accessible.role, Accessible.Button, "8181fa4: a row action is a button");
        }

        function test_c963f13_theDeleteKeyArmsThenDeletesTheCurrentRow() {
            const l = list();
            l.forceActiveFocus();
            l.currentIndex = 1;
            keyClick(Qt.Key_Delete);
            compare(vault.removed.length, 0, "c963f13: the first Delete only arms");
            compare(panel.confirmDelete, 2, "c963f13: Delete arms the current row");
            keyClick(Qt.Key_Delete);
            compare(vault.removed, [2], "c963f13: the second Delete removes the current row");
        }

        function test_7d0ef5e_escapeCancelsAnArmedDeleteBeforeItCloses() {
            panel.armOrDelete(1);
            compare(panel.confirmDelete, 1, "a delete is armed");
            panel.handleEscape();
            compare(panel.confirmDelete, -1, "7d0ef5e: the first Escape cancels the armed delete");
            compare(closed.count, 0, "7d0ef5e: and does not close the panel");
            panel.handleEscape();
            compare(closed.count, 1, "the next Escape closes the panel");
        }

        function test_4d9d153_aLoginWithNoUsernameUsesTheReadableMutedInk() {
            const none = textIs("no username");
            verify(none !== null, "the login with no username says so");
            verify(Qt.colorEqual(none.color, theme.mutedText), "4d9d153: its ink is mutedText");
        }

        function test_upAtTopOfListReturnsFocusToSearch() {
            const l = list();
            const searchField = named("Search saved passwords");
            verify(searchField !== null);
            l.forceActiveFocus();
            l.currentIndex = 0;
            keyClick(Qt.Key_Up);
            compare(l.currentIndex, -1, "Up at index 0 clears list selection");
            verify(searchField.activeFocus, "Up at index 0 returns focus to search field");
        }

        function test_searchFieldUsesThemedSelectionColors() {
            const searchField = named("Search saved passwords");
            verify(searchField !== null);
            verify(Qt.colorEqual(searchField.selectionColor, theme.accent), "search uses theme.accent selectionColor");
            verify(Qt.colorEqual(searchField.selectedTextColor, theme.accentForeground), "search uses theme.accentForeground selectedTextColor");
        }
    }
}
