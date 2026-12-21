import QtQuick

// Pinned tabs are always the leading range. ListModel.move preserves the
// existing Repeater delegates, including each live page and its history.
ListModel {
    property int pinnedCount: 0

    function destination(from, to) {
        if (from < 0 || from >= count)
            return -1;
        return from < pinnedCount ? Math.max(0, Math.min(to, pinnedCount - 1))
                                  : Math.max(pinnedCount, Math.min(to, count - 1));
    }

    function relocate(from, to, current, togglePin) {
        if (from < 0 || from >= count)
            return current;
        if (togglePin) {
            if (from < pinnedCount)
                to = --pinnedCount;
            else
                to = pinnedCount++;
        } else {
            to = destination(from, to);
        }
        if (from === to)
            return current;
        move(from, to, 1);
        if (from === current)
            return to;
        if (from < current && current <= to)
            return current - 1;
        if (to <= current && current < from)
            return current + 1;
        return current;
    }

    function removeTab(index) {
        if (index < pinnedCount)
            --pinnedCount;
        remove(index);
    }
}
