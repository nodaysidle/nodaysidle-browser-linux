import QtQuick
import QtQuick.Controls

Menu {
    id: root
    padding: 4
    // The window's Escape shortcut would otherwise close the panel behind the menu first.
    // activeMenu is the main window's own property, which the lint cannot see on the type.
    // qmllint disable missing-property
    onAboutToShow: {
        const w = root.ApplicationWindow.window;
        if (w && w.activeMenu !== undefined)
            w.activeMenu = root;
    }
    onClosed: {
        const w = root.ApplicationWindow.window;
        if (w && w.activeMenu === root)
            w.activeMenu = null;
    }
    // qmllint enable missing-property

    background: Rectangle {
        implicitWidth: 200
        color: theme.surface
        border.color: theme.line
        radius: Math.min(theme.radius, 8)
    }
}
