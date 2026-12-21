.pragma library

// Keep the default Enter action as typed. Only an explicitly selected row
// switches tabs. Exact URLs matter here (including fragments and query strings).
function combine(tabs, current, query, local, limit) {
    const needle = query.trim().toLowerCase();
    if (!needle || limit < 1)
        return [];
    const open = [];
    for (let i = 0; i < tabs.count; ++i) {
        if (i === current)
            continue;
        const tab = tabs.get(i);
        if (!/^https?:\/\//i.test(tab.url))
            continue;
        const title = tab.title.toLowerCase();
        const url = tab.url.toLowerCase();
        const rank = title.startsWith(needle) ? 0 : title.includes(needle) ? 1
                   : url.replace(/^https?:\/\/(www\.)?/, "").startsWith(needle) ? 2
                   : url.includes(needle) ? 3 : -1;
        if (rank >= 0)
            open.push({ title: tab.title || tab.url, url: tab.url, tabIndex: i, rank: rank, stamp: tab.lastActiveAt });
    }
    open.sort((a, b) => a.rank - b.rank || b.stamp - a.stamp);
    const rows = [];
    const seen = new Set();
    for (const row of open.concat(local)) {
        if (!seen.has(row.url)) {
            rows.push(row);
            seen.add(row.url);
            if (rows.length === limit)
                break;
        }
    }
    return rows;
}

// Tabs can close or navigate while the popup is open. Never jump to a
// different page just because it has taken the old tab's index.
function targetIndex(tabs, row) {
    if (!row || row.tabIndex === undefined)
        return -1;
    if (row.tabIndex < tabs.count && tabs.get(row.tabIndex).url === row.url)
        return row.tabIndex;
    for (let i = 0; i < tabs.count; ++i)
        if (tabs.get(i).url === row.url)
            return i;
    return -1;
}
