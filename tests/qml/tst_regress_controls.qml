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

    IconButton {
        id: borderedBtn
        x: 160
        y: 40
        label: "Action"
        bordered: true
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

        // The names hold markup on purpose: a screen reader must get the text exactly as given
        // (a page title or a username is data), and the 7d0ef5e tests below show it as plain text.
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

        function test_7d0ef5e_theFocusRingUsesTheFocusRingColour() {
            verify(!Qt.colorEqual(theme.focusRing, theme.accent), "the fixture tells the focus ring from the accent");
            button.forceActiveFocus();
            verify(Qt.colorEqual(button.border.color, theme.focusRing), "7d0ef5e: a focused button's ring has the 3:1 focus colour");
        }

        function test_7d0ef5e_aButtonLabelIsPlainText() {
            const label = textChild(labelled);
            verify(label !== null);
            compare(label.textFormat, Text.PlainText, "7d0ef5e: a button label (a saved username) is not read as markup");
        }

        function test_7d0ef5e_theSharedTooltipIsPlainText() {
            const tip = button.ToolTip.toolTip.contentItem;
            verify(tip !== null);
            compare(tip.textFormat, Text.PlainText, "7d0ef5e: the shared tooltip shows names (a site, a username) as plain text");
        }

        function test_7d0ef5e_aMenuItemIsPlainText() {
            compare(item.contentItem.textFormat, Text.PlainText, "7d0ef5e: a menu item (a page title) is not read as markup");
        }

        function test_4d9d153_aDisabledMenuItemUsesTheReadableMutedInk() {
            item.enabled = false;
            verify(Qt.colorEqual(item.contentItem.color, theme.mutedText), "4d9d153: a disabled menu item uses mutedText");
        }

        function test_menuItemElidesLongTitles() {
            compare(item.contentItem.elide, Text.ElideRight, "ThemedMenuItem elides long page titles");
            compare(item.contentItem.leftPadding, 6, "ThemedMenuItem keeps 6px leftPadding");
            compare(item.contentItem.rightPadding, 6, "ThemedMenuItem keeps symmetric 6px rightPadding");
        }

        function test_borderedIconButtonStyling() {
            compare(button.bordered, false);
            verify(Qt.colorEqual(button.border.color, "transparent"), "default ghost IconButton has transparent border at rest");
            compare(borderedBtn.bordered, true);
            verify(Qt.colorEqual(borderedBtn.border.color, theme.line), "bordered IconButton shows theme.line border at rest");
            verify(borderedBtn.color.a > 0, "bordered IconButton has subtle resting fill");
            mouseMove(borderedBtn, borderedBtn.width / 2, borderedBtn.height / 2);
            tryVerify(function() { return Qt.colorEqual(borderedBtn.color, theme.chrome); }, 500,
                      "bordered IconButton hovers to theme.chrome");
            verify(Qt.colorEqual(borderedBtn.border.color, theme.inputBorder), "bordered IconButton border strengthens on hover");
            borderedBtn.forceActiveFocus();
            verify(Qt.colorEqual(borderedBtn.border.color, theme.focusRing), "bordered IconButton keeps theme.focusRing on focus");
            mouseMove(host, 1, 1);
        }
    }
}
