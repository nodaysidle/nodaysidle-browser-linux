import QtQuick
import QtQuick.Controls
import QtTest

// Regression test for popup window Ctrl+W shortcut ambiguity:
// popupComponent is created with appWindow as its QObject parent, which sets
// popupWin.transientParent === appWindow. Qt's default WindowShortcut context
// walks transientParent, and QWindow::isActive() remains true for both windows
// in a transient family, so an unguarded (or .active-only guarded) Ctrl+W
// collides ambiguously instead of closing the active popup. Gating both
// shortcuts on activeFocusItem !== null keeps them mutually exclusive.
Item {
    id: host
    width: 200
    height: 200

    TestCase {
        name: "PopupShortcut"
        when: windowShown

        Component {
            id: mainWinComponent
            ApplicationWindow {
                id: mainWin
                width: 400
                height: 300
                visible: true

                property int tabCloses: 0
                property int popupCloses: 0
                property int ambiguousHits: 0
                property bool guardEnabled: true

                Shortcut {
                    sequence: "Ctrl+W"
                    enabled: !mainWin.guardEnabled || mainWin.activeFocusItem !== null
                    onActivated: mainWin.tabCloses++
                    onActivatedAmbiguously: mainWin.ambiguousHits++
                }

                Component {
                    id: popupComponent
                    Window {
                        id: popupWin
                        width: 240
                        height: 200
                        visible: true

                        Shortcut {
                            sequence: "Ctrl+W"
                            enabled: !mainWin.guardEnabled || popupWin.activeFocusItem !== null
                            onActivated: {
                                mainWin.popupCloses++;
                                popupWin.close();
                            }
                            onActivatedAmbiguously: mainWin.ambiguousHits++
                        }
                    }
                }

                function openPopup() {
                    return popupComponent.createObject(mainWin);
                }
            }
        }

        function test_unguardedChildPopupCtrlWIsAmbiguous() {
            const mainWin = createTemporaryObject(mainWinComponent, host, { guardEnabled: false });
            verify(mainWin !== null);
            mainWin.show();
            mainWin.requestActivate();
            tryVerify(function() { return mainWin.activeFocusItem !== null; });

            const popup = mainWin.openPopup();
            verify(popup !== null);
            compare(popup.transientParent, mainWin, "child Window inherits transientParent === mainWin");
            popup.show();
            popup.requestActivate();
            tryVerify(function() { return popup.activeFocusItem !== null; });

            keyClick(Qt.Key_W, Qt.ControlModifier);
            tryCompare(mainWin, "ambiguousHits", 1, 1000, "without guard, Ctrl+W collides ambiguously across transientParent");
            compare(mainWin.popupCloses, 0);
            compare(mainWin.tabCloses, 0);

            popup.destroy();
        }

        function test_ctrlWClosesActiveChildPopupWithoutAmbiguity() {
            const mainWin = createTemporaryObject(mainWinComponent, host, { guardEnabled: true });
            verify(mainWin !== null);
            mainWin.show();
            mainWin.requestActivate();
            tryVerify(function() { return mainWin.activeFocusItem !== null; });

            const popup = mainWin.openPopup();
            verify(popup !== null);
            compare(popup.transientParent, mainWin, "child Window created with mainWin parent has transientParent === mainWin");
            popup.show();
            popup.requestActivate();
            tryVerify(function() { return popup.activeFocusItem !== null; });
            compare(mainWin.activeFocusItem, null, "parent window has no activeFocusItem while child popup holds keyboard focus");

            keyClick(Qt.Key_W, Qt.ControlModifier);
            tryCompare(mainWin, "popupCloses", 1, 1000, "Ctrl+W fires on the active child popup");
            compare(mainWin.tabCloses, 0, "Ctrl+W on child popup does not close a tab in mainWin");
            compare(mainWin.ambiguousHits, 0, "Ctrl+W on child popup has zero ambiguity");
            tryCompare(popup, "visible", false, 1000, "Ctrl+W closes the child popup");

            popup.destroy();
        }

        function test_ctrlWClosesTabWhenMainWindowActiveEvenWithOpenPopup() {
            const mainWin = createTemporaryObject(mainWinComponent, host, { guardEnabled: true });
            verify(mainWin !== null);
            mainWin.show();

            const popup = mainWin.openPopup();
            verify(popup !== null);
            popup.show();
            popup.requestActivate();
            tryVerify(function() { return popup.activeFocusItem !== null; });

            mainWin.requestActivate();
            tryVerify(function() { return mainWin.activeFocusItem !== null; });
            compare(popup.activeFocusItem, null, "child popup has no activeFocusItem while mainWin holds keyboard focus");

            keyClick(Qt.Key_W, Qt.ControlModifier);
            tryCompare(mainWin, "tabCloses", 1, 1000, "Ctrl+W fires on active mainWin");
            compare(mainWin.popupCloses, 0, "Ctrl+W on mainWin does not close the background popup");
            compare(mainWin.ambiguousHits, 0, "Ctrl+W on mainWin has zero ambiguity");
            verify(popup.visible, "background popup remains open when mainWin closes a tab");

            popup.destroy();
        }

        function test_ctrlWWithMultipleChildPopupsClosesOnlyFocusedPopup() {
            const mainWin = createTemporaryObject(mainWinComponent, host, { guardEnabled: true });
            verify(mainWin !== null);
            mainWin.show();

            const popup1 = mainWin.openPopup();
            const popup2 = mainWin.openPopup();
            verify(popup1 !== null && popup2 !== null);
            popup1.show();
            popup2.show();
            popup2.requestActivate();
            tryVerify(function() { return popup2.activeFocusItem !== null; });

            keyClick(Qt.Key_W, Qt.ControlModifier);
            tryCompare(mainWin, "popupCloses", 1, 1000, "Ctrl+W closes only the focused child popup");
            compare(mainWin.ambiguousHits, 0);
            tryCompare(popup2, "visible", false);
            verify(popup1.visible, "unfocused sibling popup stays open");

            mainWin.requestActivate();
            tryVerify(function() { return mainWin.activeFocusItem !== null; });
            keyClick(Qt.Key_W, Qt.ControlModifier);
            tryCompare(mainWin, "tabCloses", 1, 1000, "Ctrl+W closes a tab when mainWin regains focus");
            compare(mainWin.ambiguousHits, 0);
            verify(popup1.visible, "remaining popup stays open when mainWin handles Ctrl+W");

            popup1.requestActivate();
            tryVerify(function() { return popup1.activeFocusItem !== null; });
            keyClick(Qt.Key_W, Qt.ControlModifier);
            tryCompare(mainWin, "popupCloses", 2, 1000, "Ctrl+W closes the remaining popup when focused");
            compare(mainWin.ambiguousHits, 0);
            tryCompare(popup1, "visible", false);

            popup1.destroy();
            popup2.destroy();
        }
    }
}
