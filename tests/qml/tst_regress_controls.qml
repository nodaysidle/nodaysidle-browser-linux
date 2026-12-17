import QtQuick
import QtQuick.Controls
import QtTest
import "../../src"

// Plan 09: the shared button and menu item, each check failing on the code before the fix
// its message names.
Item {
    id: host
    width: 400
    height: 200

    property int clicks: 0

    TextField {
        id: field
        x: 0
        y: 0
        width: 200
        height: 30
    }

    IconButton {
        id: button
        x: 0
        y: 40
        icon: "reload"
        accessibleName: "Reload <b>this</b> page"
        onClicked: host.clicks++
    }

    IconButton {
        id: labelled
        x: 40
        y: 40
        label: "<b>alice</b>"
        onClicked: host.clicks++
    }

    ThemedMenuItem {
        id: item
        y: 100
        width: 200
        text: "<b>Page</b> title"
    }

    TestCase {
        name: "RegressControls"
        when: windowShown

        function init() {
            host.clicks = 0;
            button.enabled = true;
            button.active = false;
            item.enabled = true;
            item.highlighted = false;
            field.forceActiveFocus();
        }

        function textChild(parentItem) {
            for (let i = 0; i < parentItem.children.length; ++i)
                if (parentItem.children[i] instanceof Text)
                    return parentItem.children[i];
            return null;
        }

        function test_8181fa4_aScreenReaderSeesANamedButton() {
            compare(button.Accessible.role, Accessible.Button, "8181fa4: the button has the Button role");
            compare(button.Accessible.name, "Reload <b>this</b> page", "8181fa4: the button has its name");
            compare(labelled.Accessible.name, "<b>alice</b>", "8181fa4: a label button is named by its label");
        }

        function test_8181fa4_tabReachesTheButtonAndEnterOrSpacePressesIt() {
            verify(field.activeFocus);
            keyClick(Qt.Key_Tab);
            verify(button.activeFocus, "8181fa4: Tab moves from the field to the button");
            keyClick(Qt.Key_Return);
            keyClick(Qt.Key_Enter);
            keyClick(Qt.Key_Space);
            compare(host.clicks, 3, "8181fa4: Return, Enter and Space each press the button");
        }

        function test_c963f13_aClickDoesNotTakeTheKeyboardFromTheField() {
            verify(field.activeFocus);
            mouseClick(button);
            compare(host.clicks, 1);
            verify(field.activeFocus, "c963f13: a mouse click on a button leaves the keyboard in the text field");
        }

        function test_c963f13_aDisabledButtonIsSkippedAndInert() {
            button.enabled = false;
            keyClick(Qt.Key_Tab);
            verify(!button.activeFocus, "c963f13: Tab skips a disabled button");
            mouseClick(button);
            button.forceActiveFocus();
            keyClick(Qt.Key_Space);
            compare(host.clicks, 0, "c963f13: a disabled button ignores clicks and keys");
        }

        function test_7d0ef5e_theFocusRingUsesTheFocusRingColour() {
            verify(!Qt.colorEqual(theme.focusRing, theme.accent), "the fixture tells the focus ring from the accent");
            button.forceActiveFocus();
            verify(Qt.colorEqual(button.border.color, theme.focusRing), "7d0ef5e: a focused button's ring has the 3:1 focus colour");
        }

        function test_7d0ef5e_textFromPagesAndTheVaultIsPlain() {
            const label = textChild(labelled);
            verify(label !== null);
            compare(label.textFormat, Text.PlainText, "7d0ef5e: a button label (a saved username) is not read as markup");
            const tip = button.ToolTip.toolTip.contentItem;
            verify(tip !== null);
            compare(tip.textFormat, Text.PlainText, "7d0ef5e: the shared tooltip shows names as plain text");
            compare(item.contentItem.textFormat, Text.PlainText, "7d0ef5e: a menu item (a page title) is not read as markup");
        }

        function test_7d0ef5e_inkOnATintKeepsItsContrast() {
            button.active = true;
            verify(Qt.colorEqual(button.inkColor, theme.onTintLink), "7d0ef5e: an active button's glyph uses the on-tint link ink");
            item.highlighted = true;
            verify(Qt.colorEqual(item.contentItem.color, theme.onTintStrong), "7d0ef5e: a highlighted menu item uses the on-tint ink");
        }

        function test_4d9d153_aDisabledMenuItemUsesTheReadableMutedInk() {
            item.enabled = false;
            verify(Qt.colorEqual(item.contentItem.color, theme.mutedText), "4d9d153: a disabled menu item uses mutedText");
        }
    }
}
