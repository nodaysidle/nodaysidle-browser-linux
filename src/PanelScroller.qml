import QtQuick

// The content area of a side panel. When the window is too short for the panel, the content
// scrolls as a whole instead of squeezing its list to nothing and cutting off what is below.
// The layout it scrolls is declared next to it with `parent: <scroller>.contentItem`,
// `width: <scroller>.width` and `height: <scroller>.contentHeight`, and named in `content`.
Flickable {
    id: root
    property Item content: null

    clip: true
    contentWidth: width
    contentHeight: Math.max(height, content ? content.implicitHeight : 0)
    interactive: contentHeight > height
    boundsBehavior: Flickable.StopAtBounds

    // Tab can move to a control that is scrolled out of sight: bring it into view.
    readonly property Item focusItem: Window.activeFocusItem
    onFocusItemChanged: {
        if (!interactive || !focusItem)
            return;
        var ancestor = focusItem.parent;
        while (ancestor && ancestor !== contentItem)
            ancestor = ancestor.parent;
        if (!ancestor)
            return;
        const top = focusItem.mapToItem(contentItem, 0, 0).y;
        const bottom = top + focusItem.height;
        if (top < contentY)
            contentY = Math.max(0, top - 8);
        else if (bottom > contentY + height)
            contentY = Math.min(contentHeight - height, bottom - height + 8);
    }

    // Shows that there is more, and where the view is in it.
    Rectangle {
        parent: root
        visible: root.interactive
        x: root.width - width
        y: root.visibleArea.yPosition * root.height
        width: 3
        height: root.visibleArea.heightRatio * root.height
        radius: 1.5
        color: theme.inputBorder
    }
}
