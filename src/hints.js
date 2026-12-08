// Keyboard link hints (Alt+F / Alt+Shift+F). Runs in WebEngineScript.ApplicationWorld so
// page scripts cannot inspect, modify or spoof the overlay or its state.
(function () {
    if (window.__ndHints)
        return;

    const ALPHABET = 'asdfghjkl';
    const XHTML_NS = 'http://www.w3.org/1999/xhtml';
    const MAX_FRAME_DEPTH = 8;
    const MAX_HINTS = 2000;
    // A page that removes the overlay gets it back once; the second removal cancels hints.
    const MAX_REATTACH = 1;
    // After a real click the overlay goes once the page has seen the click, or after this long.
    const CLEAR_AFTER_CLICK_MS = 1000;
    const MAX_SHADOW_WALK = 15000;

    const TEXT_INPUT_TYPES = new Set([
        '', 'text', 'search', 'url', 'tel', 'email', 'password',
        'number', 'date', 'datetime-local', 'month', 'time', 'week'
    ]);

    const NON_BUTTON_TABINDEX_TAGS = new Set([
        'HTML', 'BODY', 'MAIN', 'SECTION', 'ARTICLE', 'NAV', 'HEADER', 'FOOTER',
        'ASIDE', 'UL', 'OL', 'TABLE', 'FORM', 'IFRAME', 'FRAME', 'DIALOG'
    ]);

    const CLICKABLE_SELECTOR = [
        'a[href]',
        'area[href]',
        'button',
        'input:not([type="hidden"])',
        'textarea',
        'select',
        'summary',
        'label',
        '[onclick]',
        '[role="button"]',
        '[role="link"]',
        '[role="tab"]',
        '[role="menuitem"]',
        '[role="menuitemcheckbox"]',
        '[role="menuitemradio"]',
        '[role="option"]',
        '[role="checkbox"]',
        '[role="radio"]',
        '[role="switch"]',
        '[role="treeitem"]',
        '[contenteditable]:not([contenteditable="false"])',
        '[tabindex]:not([tabindex="-1"])'
    ].join(',');

    const INTERACTIVE_DESCENDANT = 'a[href], button, input:not([type="hidden"]), textarea, select, [role="button"], [onclick]';

    // Important declarations of the shadow tree's :host rule beat the page's, inline styles with
    // !important included, and UA [popover] defaults, so a page style cannot hide, move, shrink
    // or clip the overlay.
    const SHADOW_CSS = [
        ':host {',
        '    all: initial !important;',
        '    position: fixed !important;',
        '    inset: 0 !important;',
        '    top: 0 !important;',
        '    left: 0 !important;',
        '    width: 100% !important;',
        '    height: 100% !important;',
        '    margin: 0 !important;',
        '    padding: 0 !important;',
        '    border: 0 !important;',
        '    background: transparent !important;',
        '    overflow: visible !important;',
        '    pointer-events: none !important;',
        '    z-index: 2147483647 !important;',
        '    display: block !important;',
        '    visibility: visible !important;',
        '    opacity: 1 !important;',
        '    transform: none !important;',
        '    translate: none !important;',
        '    rotate: none !important;',
        '    scale: none !important;',
        '    zoom: 1 !important;',
        '    filter: none !important;',
        '    backdrop-filter: none !important;',
        '    clip-path: none !important;',
        '    mask: none !important;',
        '    contain: none !important;',
        '    content-visibility: visible !important;',
        '    mix-blend-mode: normal !important;',
        '}',
        // The host is a div, so a page's div::before / div::after rules (a clearfix, say) reach
        // its pseudo-elements: none are drawn.
        ':host::before, :host::after {',
        '    all: initial !important;',
        '    content: none !important;',
        '    display: none !important;',
        '}',
        '.nd-hint {',
        '    all: initial;',
        '    position: fixed;',
        '    top: 0;',
        '    left: 0;',
        '    box-sizing: border-box;',
        '    display: inline-block;',
        '    padding: 1px 4px;',
        '    border-radius: 3px;',
        '    font-family: ui-monospace, "JetBrains Mono", "DejaVu Sans Mono", monospace;',
        '    font-size: 11px;',
        '    font-weight: 700;',
        '    line-height: 1.25;',
        '    letter-spacing: 0.04em;',
        '    text-transform: uppercase;',
        '    white-space: nowrap;',
        '    pointer-events: none;',
        '    user-select: none;',
        '    background: #ffd60a;',
        '    color: #111111;',
        // No box-shadow: it doubled the raster time of a large page's first frame, and the
        // border alone keeps 4:1 or more against white (the fill is 12:1 or more on black).
        '    border: 1px solid #9a7b00;',
        '}',
        '.nd-hint.nd-newtab {',
        '    background: #7dd3fc;',
        '    color: #0a1929;',
        '    border-color: #0369a1;',
        '}',
        '.nd-hint.nd-yank {',
        '    background: #6ee7b7;',
        '    color: #052e16;',
        '    border-color: #047857;',
        '}',
        '.nd-hint.nd-hidden {',
        '    display: none;',
        '}',
        '.nd-typed {',
        '    opacity: 0.38;',
        '}'
    ].join('\n');

    const HOST_STYLES = [
        ['all', 'initial'],
        ['position', 'fixed'],
        ['inset', '0'],
        ['top', '0px'],
        ['left', '0px'],
        ['width', '100%'],
        ['height', '100%'],
        ['margin', '0px'],
        ['padding', '0px'],
        ['border', '0px none'],
        ['background', 'transparent'],
        ['overflow', 'visible'],
        ['z-index', '2147483647'],
        ['pointer-events', 'none'],
        ['display', 'block'],
        ['visibility', 'visible'],
        ['opacity', '1'],
        ['transform', 'none'],
        ['filter', 'none'],
        ['clip-path', 'none'],
        ['contain', 'none']
    ];

    const INLINE_WRAP_TAGS = new Set(['A', 'LABEL', 'SPAN', 'EM', 'STRONG', 'B', 'I', 'CODE', 'SMALL']);

    function normalizeMode(arg) {
        if (typeof arg === 'string')
            return (arg === 'newTab' || arg === 'yank') ? arg : 'open';
        if (typeof arg === 'boolean')
            return arg ? 'newTab' : 'open';
        if (arg && typeof arg === 'object') {
            if (typeof arg.mode === 'string')
                return (arg.mode === 'newTab' || arg.mode === 'yank') ? arg.mode : 'open';
            if (typeof arg.mode === 'boolean')
                return arg.mode ? 'newTab' : 'open';
            if (arg.newTab)
                return 'newTab';
        }
        return 'open';
    }

    // The element handed to the browser for a real click, kept for a script click if the
    // browser cannot deliver one.
    let pendingClick = null;

    // phase: 'off'; 'active' (letters filter); 'chosen' (a label is complete, the browser waits
    // for the key's release before it commits); 'clicking' (the browser is sending the real click;
    // the overlay stays until the page has seen it, so its removal cannot tell the page to swap
    // what is under the point first).
    function emptyState() {
        return {
            phase: 'off',
            mode: 'open',
            typed: '',
            hints: [],
            chosen: null,
            host: null,
            popoverShown: false,
            observer: null,
            reattached: 0,
            nonce: '',
            seq: 0,
            clickTimer: 0,
            rafId: 0,
            listeners: []
        };
    }
    let state = emptyState();

    function createEl(doc, tag) {
        return doc.createElementNS(XHTML_NS, tag);
    }

    function getFrameInfo(frame, cache) {
        if (cache) {
            const cached = cache.get(frame);
            if (cached !== undefined)
                return cached;
        }
        const r = frame.getBoundingClientRect();
        const untransformed = Math.abs(r.width - frame.offsetWidth) <= 1 &&
                              Math.abs(r.height - frame.offsetHeight) <= 1;
        let box = null;
        if (untransformed) {
            const cs = frame.ownerDocument.defaultView.getComputedStyle(frame);
            const bl = parseFloat(cs.borderLeftWidth) || 0;
            const bt = parseFloat(cs.borderTopWidth) || 0;
            const br = parseFloat(cs.borderRightWidth) || 0;
            const bb = parseFloat(cs.borderBottomWidth) || 0;
            const pl = parseFloat(cs.paddingLeft) || 0;
            const pt = parseFloat(cs.paddingTop) || 0;
            const pr = parseFloat(cs.paddingRight) || 0;
            const pb = parseFloat(cs.paddingBottom) || 0;
            box = {
                left: r.left + bl + pl,
                top: r.top + bt + pt,
                right: r.right - br - pr,
                bottom: r.bottom - bb - pb
            };
        }
        const info = { untransformed: untransformed, box: box };
        if (cache)
            cache.set(frame, info);
        return info;
    }

    function frameContentBox(frame, offsetX, offsetY, cache) {
        const info = getFrameInfo(frame, cache);
        const box = info.box;
        if (!box) {
            const r = frame.getBoundingClientRect();
            return {
                left: offsetX + r.left,
                top: offsetY + r.top,
                right: offsetX + r.right,
                bottom: offsetY + r.bottom
            };
        }
        return {
            left: offsetX + box.left,
            top: offsetY + box.top,
            right: offsetX + box.right,
            bottom: offsetY + box.bottom
        };
    }

    function intersectRect(a, b) {
        return {
            left: Math.max(a.left, b.left),
            top: Math.max(a.top, b.top),
            right: Math.min(a.right, b.right),
            bottom: Math.min(a.bottom, b.bottom)
        };
    }

    function frameGeometry(frameChain, vw, vh, cache) {
        let offsetX = 0;
        let offsetY = 0;
        let clip = { left: 0, top: 0, right: vw, bottom: vh };
        for (let i = 0; i < frameChain.length; ++i) {
            const frame = frameChain[i];
            if (!frame.isConnected)
                return null;
            const box = frameContentBox(frame, offsetX, offsetY, cache);
            clip = intersectRect(clip, box);
            if (clip.right - clip.left < 1 || clip.bottom - clip.top < 1)
                return null;
            offsetX = box.left;
            offsetY = box.top;
        }
        return { offsetX: offsetX, offsetY: offsetY, clip: clip };
    }

    function clipRect(r, offsetX, offsetY, clip) {
        if (r.width < 1 || r.height < 1)
            return null;
        const cl = Math.max(offsetX + r.left, clip.left);
        const ct = Math.max(offsetY + r.top, clip.top);
        const cr = Math.min(offsetX + r.right, clip.right);
        const cb = Math.min(offsetY + r.bottom, clip.bottom);
        if (cr - cl < 1 || cb - ct < 1)
            return null;
        return { left: cl, top: ct, right: cr, bottom: cb };
    }

    function pickRect(el, offsetX, offsetY, clip) {
        const rects = el.getClientRects();
        for (let i = 0; i < rects.length; ++i) {
            const clipped = clipRect(rects[i], offsetX, offsetY, clip);
            if (clipped)
                return clipped;
        }
        return clipRect(el.getBoundingClientRect(), offsetX, offsetY, clip);
    }

    function isTabindexContainer(el, rect) {
        const tag = el.tagName ? el.tagName.toUpperCase() : '';
        if (tag === 'A' || tag === 'AREA' || tag === 'BUTTON' || tag === 'INPUT' ||
            tag === 'TEXTAREA' || tag === 'SELECT' || tag === 'SUMMARY' || tag === 'LABEL')
            return false;
        if (el.hasAttribute('onclick') || el.hasAttribute('role') || el.isContentEditable)
            return false;
        if (NON_BUTTON_TABINDEX_TAGS.has(tag))
            return true;
        if (rect.right - rect.left > 400 && rect.bottom - rect.top > 400)
            return true;
        return el.querySelector(INTERACTIVE_DESCENDANT) !== null;
    }

    // What a click at (x, y) of node's own document viewport would hit, seen from node's tree
    // (a shadow root retargets hits inside it; a hit outside it comes back as is).
    function hitFrom(node, x, y) {
        const root = node.getRootNode();
        const source = (root && typeof root.elementFromPoint === 'function') ? root : node.ownerDocument;
        return source ? source.elementFromPoint(x, y) : null;
    }

    // A frame scaled by a CSS transform (its own or an ancestor's) maps points in a way the
    // offsets below do not follow: its border box differs from its layout size. offsetWidth is a
    // whole number, hence the tolerance.
    function isUntransformedFrame(frame, cache) {
        return getFrameInfo(frame, cache).untransformed;
    }

    function hitsElement(el, rectEl, hit) {
        if (!hit)
            return false;
        if (hit === el || hit === rectEl || el.contains(hit) || rectEl.contains(hit))
            return true;
        if (el.labels && el.labels.length > 0) {
            for (let j = 0; j < el.labels.length; ++j) {
                if (hit === el.labels[j] || el.labels[j].contains(hit))
                    return true;
            }
        }
        return false;
    }

    // Would a real click at (x, y) of the top viewport reach el? Every level of the frame chain
    // is checked: the top document must hit the first frame there, each frame's document the
    // next frame, and the last document el itself. A cover in any ancestor document (a sticky
    // header, a transparent cross-origin frame) fails it.
    function hitsAt(el, rectEl, frameChain, x, y, cache) {
        let offsetX = 0;
        let offsetY = 0;
        for (let i = 0; i < frameChain.length; ++i) {
            const frame = frameChain[i];
            if (!frame.isConnected || !isUntransformedFrame(frame, cache))
                return false;
            if (hitFrom(frame, x - offsetX, y - offsetY) !== frame)
                return false;
            const box = frameContentBox(frame, offsetX, offsetY, cache);
            offsetX = box.left;
            offsetY = box.top;
        }
        return hitsElement(el, rectEl, hitFrom(rectEl, x - offsetX, y - offsetY));
    }

    // The middle of the visible box, then a point just inside its top-left corner (a control
    // whose middle is under a small overlay can still be clicked at its corner).
    function visiblePoint(el, rectEl, rect, frameChain, cache) {
        const points = [
            [(rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2],
            [rect.left + Math.min(4, (rect.right - rect.left) / 2),
             rect.top + Math.min(4, (rect.bottom - rect.top) / 2)]
        ];
        for (let i = 0; i < points.length; ++i) {
            if (hitsAt(el, rectEl, frameChain, points[i][0], points[i][1], cache))
                return { x: points[i][0], y: points[i][1] };
        }
        return null;
    }

    function collectFromRoot(root, doc, win, offsetX, offsetY, clip, frameChain, depth, ctx) {
        if (ctx.items.length >= MAX_HINTS)
            return;
        const nodes = root.querySelectorAll(CLICKABLE_SELECTOR);
        for (let i = 0; i < nodes.length && ctx.items.length < MAX_HINTS; ++i) {
            const el = nodes[i];
            if (ctx.seen.has(el))
                continue;
            if (el.disabled || el.getAttribute('aria-disabled') === 'true')
                continue;
            if (el.isContentEditable && el.parentElement && el.parentElement.isContentEditable)
                continue;

            // Fast viewport cull before any visibility or hit-test work.
            let rectEl = el;
            let br = el.getBoundingClientRect();
            if ((br.width < 1 || br.height < 1) && el.tagName === 'A' && el.childElementCount > 0) {
                const media = el.querySelector('img, svg, picture, canvas');
                if (media) {
                    br = media.getBoundingClientRect();
                    rectEl = media;
                }
            }
            const brClipped = clipRect(br, offsetX, offsetY, clip);
            if (!brClipped)
                continue;

            // checkVisibility covers display:none, visibility:hidden/collapse, opacity:0 and
            // content-visibility; elementFromPoint below already skips pointer-events:none.
            if (typeof el.checkVisibility === 'function') {
                if (!el.checkVisibility({ visibilityProperty: true, opacityProperty: true, contentVisibilityAuto: true }))
                    continue;
            } else {
                const cs = win.getComputedStyle(el);
                if (cs.display === 'none' || cs.visibility === 'hidden' || cs.visibility === 'collapse' ||
                    cs.pointerEvents === 'none' || !(parseFloat(cs.opacity) > 0))
                    continue;
            }

            const rectTag = rectEl.tagName ? rectEl.tagName.toUpperCase() : '';
            const mayWrap = INLINE_WRAP_TAGS.has(rectTag);
            let rect = (mayWrap && br.height > 24) ? pickRect(rectEl, offsetX, offsetY, clip) : brClipped;
            if (!rect)
                continue;
            if (isTabindexContainer(el, rect))
                continue;
            // Every candidate is hit-tested through its whole frame chain: a covered control
            // gets no label. For inline elements that used brClipped, retry with getClientRects()
            // on a miss so wrapped multi-line links still match.
            if (!visiblePoint(el, rectEl, rect, frameChain, ctx.frameCache)) {
                if (!mayWrap || br.height > 24)
                    continue;
                const lineRect = pickRect(rectEl, offsetX, offsetY, clip);
                if (!lineRect || !visiblePoint(el, rectEl, lineRect, frameChain, ctx.frameCache))
                    continue;
                rect = lineRect;
            }

            ctx.seen.add(el);
            ctx.items.push({
                el: el,
                rectEl: rectEl,
                left: rect.left,
                top: rect.top,
                frameChain: frameChain
            });
        }

        // Walk open shadow roots so Web Components receive hints too.
        if (ctx.items.length < MAX_HINTS && doc.createTreeWalker) {
            const walker = doc.createTreeWalker(root, NodeFilter.SHOW_ELEMENT);
            let walked = 0;
            let node;
            while (walked < MAX_SHADOW_WALK && (node = walker.nextNode())) {
                walked++;
                if (node.shadowRoot)
                    collectFromRoot(node.shadowRoot, doc, win, offsetX, offsetY, clip, frameChain, depth, ctx);
            }
        }

        if (depth >= MAX_FRAME_DEPTH || ctx.items.length >= MAX_HINTS)
            return;
        const frames = root.querySelectorAll('iframe, frame');
        for (let i = 0; i < frames.length && ctx.items.length < MAX_HINTS; ++i) {
            const frame = frames[i];
            const fbr = frame.getBoundingClientRect();
            if (fbr.width < 1 || fbr.height < 1)
                continue;
            if (offsetX + fbr.right <= clip.left || offsetX + fbr.left >= clip.right ||
                offsetY + fbr.bottom <= clip.top || offsetY + fbr.top >= clip.bottom)
                continue;
            const fcs = win.getComputedStyle(frame);
            if (fcs.display === 'none' || fcs.visibility === 'hidden' || !(parseFloat(fcs.opacity) > 0))
                continue;
            if (!isUntransformedFrame(frame, ctx.frameCache))
                continue;
            let childDoc = null;
            let childWin = null;
            try {
                childDoc = frame.contentDocument;
                childWin = frame.contentWindow;
            } catch (e) {
                // Cross-origin frame: skipped safely.
                continue;
            }
            if (!childDoc || !childWin || !childDoc.documentElement)
                continue;
            const box = frameContentBox(frame, offsetX, offsetY, ctx.frameCache);
            const childClip = intersectRect(clip, box);
            if (childClip.right - childClip.left < 1 || childClip.bottom - childClip.top < 1)
                continue;
            ctx.frameWindows.add(childWin);
            collectFromRoot(childDoc, childDoc, childWin, box.left, box.top, childClip,
                            frameChain.concat([frame]), depth + 1, ctx);
        }
    }

    function makeLabels(count) {
        if (count <= 0)
            return [];
        const base = ALPHABET.length;
        let len = 1;
        let cap = base;
        while (cap < count) {
            len++;
            cap *= base;
        }
        const labels = new Array(count);
        for (let i = 0; i < count; ++i) {
            let n = i;
            let s = '';
            for (let k = 0; k < len; ++k) {
                s = ALPHABET[n % base] + s;
                n = Math.floor(n / base);
            }
            labels[i] = s;
        }
        return labels;
    }

    function positionBadge(hint, left, top, offsetX, offsetY, vw, vh) {
        const x = Math.round(Math.max(2, Math.min(vw - 28, left)) - offsetX);
        const y = Math.round(Math.max(2, Math.min(vh - 18, top)) - offsetY);
        hint.badge.style.left = x + 'px';
        hint.badge.style.top = y + 'px';
    }

    function showHostPopover(host) {
        try {
            host.popover = 'manual';
            if (typeof host.showPopover === 'function') {
                host.showPopover();
                return true;
            }
        } catch (e) {}
        return false;
    }

    function reposition() {
        state.rafId = 0;
        if ((state.phase !== 'active' && state.phase !== 'chosen') || !state.host || !state.host.isConnected)
            return;
        const vw = window.innerWidth;
        const vh = window.innerHeight;
        let hostLeft = 0;
        let hostTop = 0;
        let inTopLayer = false;
        try {
            inTopLayer = typeof state.host.matches === 'function' && state.host.matches(':popover-open');
        } catch (e) {}
        if (!inTopLayer) {
            const hostRect = state.host.getBoundingClientRect();
            hostLeft = hostRect.left;
            hostTop = hostRect.top;
        }
        const frameCache = new Map();
        const updates = [];
        for (let i = 0; i < state.hints.length; ++i) {
            const h = state.hints[i];
            if (!h.matched)
                continue;
            if (!h.el.isConnected || !h.rectEl.isConnected) {
                updates.push({ hint: h, rect: null });
                continue;
            }
            const geom = frameGeometry(h.frameChain, vw, vh, frameCache);
            const rect = geom ? pickRect(h.rectEl, geom.offsetX, geom.offsetY, geom.clip) : null;
            updates.push({ hint: h, rect: rect });
        }
        for (let i = 0; i < updates.length; ++i) {
            const h = updates[i].hint;
            const r = updates[i].rect;
            if (!r) {
                h.outOfView = true;
                h.badge.classList.add('nd-hidden');
            } else {
                h.outOfView = false;
                h.badge.classList.remove('nd-hidden');
                positionBadge(h, r.left, r.top, hostLeft, hostTop, vw, vh);
            }
        }
    }

    function scheduleReposition() {
        if ((state.phase !== 'active' && state.phase !== 'chosen') || state.rafId)
            return;
        state.rafId = requestAnimationFrame(reposition);
    }

    function clear() {
        // The watcher goes first, so removing the overlay here is not read as the page's doing.
        if (state.observer) {
            state.observer.disconnect();
            state.observer = null;
        }
        if (state.rafId) {
            cancelAnimationFrame(state.rafId);
            state.rafId = 0;
        }
        if (state.clickTimer) {
            clearTimeout(state.clickTimer);
            state.clickTimer = 0;
        }
        for (let i = 0; i < state.listeners.length; ++i) {
            const l = state.listeners[i];
            try {
                l.target.removeEventListener(l.type, l.fn, l.options);
            } catch (e) {}
        }
        if (state.host && state.host.parentNode)
            state.host.parentNode.removeChild(state.host);
        state = emptyState();
    }

    function observeHost() {
        state.observer.observe(document, { childList: true });
        if (document.documentElement)
            state.observer.observe(document.documentElement, { childList: true });
    }

    // The page removed or moved the overlay (a MutationObserver of its own, say). It is put back
    // once; if it goes again, hints are cancelled and the browser is told on the console channel
    // (prefixed with the per-run nonce the page cannot read), so it hands the keyboard back
    // instead of holding it for labels nobody can see.
    function onHostMutation() {
        if ((state.phase !== 'active' && state.phase !== 'chosen') || !state.host)
            return;
        const host = state.host;
        const root = document.documentElement;
        let inTopLayer = true;
        if (state.popoverShown) {
            try {
                inTopLayer = typeof host.matches === 'function' ? host.matches(':popover-open') : true;
            } catch (e) {}
        }
        if (root && host.parentNode === root && inTopLayer)
            return;
        if (state.reattached < MAX_REATTACH && root) {
            state.reattached++;
            state.observer.disconnect();
            if (host.parentNode !== root)
                root.appendChild(host);
            state.popoverShown = showHostPopover(host);
            state.observer.takeRecords();
            observeHost();
            scheduleReposition();
            return;
        }
        const nonce = state.nonce;
        const seq = state.seq;
        clear();
        if (nonce)
            console.log(nonce + JSON.stringify({ t: 'hints', ev: 'cancel', seq: seq }));
    }

    function addTrackedListener(target, type, fn, options) {
        target.addEventListener(type, fn, options);
        state.listeners.push({ target: target, type: type, fn: fn, options: options });
    }

    function start(opts) {
        pendingClick = null;
        clear();
        if (!document.documentElement)
            return { count: 0 };
        const vw = window.innerWidth;
        const vh = window.innerHeight;
        if (vw < 1 || vh < 1)
            return { count: 0 };

        const ctx = {
            items: [],
            seen: new Set(),
            frameWindows: new Set(),
            frameCache: new Map()
        };
        collectFromRoot(document, document, window, 0, 0,
                        { left: 0, top: 0, right: vw, bottom: vh }, [], 0, ctx);

        // Drop labels whose control is already labelled so one field does not get two badges.
        const items = ctx.items.filter((item) => {
            if (item.el.tagName === 'LABEL' && item.el.control && ctx.seen.has(item.el.control))
                return false;
            return true;
        });
        if (items.length === 0)
            return { count: 0 };

        items.sort((a, b) => {
            const rowDiff = Math.round(a.top / 4) - Math.round(b.top / 4);
            return rowDiff !== 0 ? rowDiff : a.left - b.left;
        });

        const mode = normalizeMode(opts);
        const nonce = opts && typeof opts === 'object' && typeof opts.nonce === 'string' ? opts.nonce : '';
        const seq = opts && typeof opts === 'object' && typeof opts.seq === 'number' ? opts.seq : 0;
        const labels = makeLabels(items.length);

        // A plain div, not a custom element: a page could define a custom element of any valid
        // custom-element name before us, have our host upgraded with its own constructor and
        // reach the closed shadow root (ElementInternals.shadowRoot) or make attachShadow throw.
        // A div created without `is` can be neither upgraded nor customised.
        const host = createEl(document, 'div');
        for (let i = 0; i < HOST_STYLES.length; ++i)
            host.style.setProperty(HOST_STYLES[i][0], HOST_STYLES[i][1], 'important');

        let shadow;
        try {
            shadow = host.attachShadow({ mode: 'closed' });
        } catch (e) {
            return { count: 0 };
        }
        try {
            const sheet = new CSSStyleSheet();
            sheet.replaceSync(SHADOW_CSS);
            shadow.adoptedStyleSheets = [sheet];
        } catch (e) {
            const styleEl = createEl(document, 'style');
            styleEl.textContent = SHADOW_CSS;
            shadow.appendChild(styleEl);
        }

        const badgeClass = mode === 'newTab' ? 'nd-hint nd-newtab'
                         : (mode === 'yank' ? 'nd-hint nd-yank' : 'nd-hint');
        const frag = document.createDocumentFragment();
        const hints = new Array(items.length);

        for (let i = 0; i < items.length; ++i) {
            const item = items[i];
            const badge = createEl(document, 'span');
            badge.className = badgeClass;
            badge.textContent = labels[i];
            const hint = {
                el: item.el,
                rectEl: item.rectEl,
                frameChain: item.frameChain,
                label: labels[i],
                badge: badge,
                typedSpan: null,
                restSpan: null,
                matched: true,
                outOfView: false
            };
            positionBadge(hint, item.left, item.top, 0, 0, vw, vh);
            frag.appendChild(badge);
            hints[i] = hint;
        }
        // Promoted to the CSS Top Layer so page pointer-events:none covers cannot paint above
        // the badges. showPopover() forces a style pass, so it runs while the shadow root is
        // still empty. The badges go in right after, in the same task: page MutationObservers
        // and the toggle event run only after it, and the tamper checks are armed below as before.
        document.documentElement.appendChild(host);
        const popoverShown = showHostPopover(host);
        shadow.appendChild(frag);

        state.phase = 'active';
        state.mode = mode;
        state.typed = '';
        state.hints = hints;
        state.host = host;
        state.popoverShown = popoverShown;
        state.nonce = nonce;
        state.seq = seq;
        state.observer = new MutationObserver(onHostMutation);
        observeHost();

        addTrackedListener(host, 'toggle', function (e) {
            if (e && e.newState === 'closed' && (state.phase === 'active' || state.phase === 'chosen'))
                onHostMutation();
        });
        addTrackedListener(window, 'scroll', scheduleReposition, { capture: true, passive: true });
        addTrackedListener(window, 'resize', scheduleReposition, { passive: true });
        ctx.frameWindows.forEach((fw) => {
            try {
                addTrackedListener(fw, 'scroll', scheduleReposition, { capture: true, passive: true });
            } catch (e) {}
        });

        return { count: hints.length };
    }

    function countMatched() {
        let n = 0;
        for (let i = 0; i < state.hints.length; ++i) {
            if (state.hints[i].matched)
                n++;
        }
        return n;
    }

    function applyFilter() {
        let remaining = 0;
        const prefix = state.typed;
        const prefixLen = prefix.length;
        for (let i = 0; i < state.hints.length; ++i) {
            const h = state.hints[i];
            const match = prefixLen === 0 || h.label.startsWith(prefix);
            h.matched = match;
            if (match) {
                remaining++;
                if (prefixLen > 0) {
                    if (!h.typedSpan) {
                        h.badge.textContent = '';
                        h.typedSpan = createEl(document, 'span');
                        h.typedSpan.className = 'nd-typed';
                        h.restSpan = createEl(document, 'span');
                        h.badge.appendChild(h.typedSpan);
                        h.badge.appendChild(h.restSpan);
                    }
                    h.typedSpan.textContent = prefix;
                    h.restSpan.textContent = h.label.slice(prefixLen);
                } else if (h.typedSpan) {
                    h.typedSpan.textContent = '';
                    h.restSpan.textContent = h.label;
                }
                if (!h.outOfView)
                    h.badge.classList.remove('nd-hidden');
            } else {
                h.badge.classList.add('nd-hidden');
            }
        }
        return remaining;
    }

    function isTextInput(el) {
        if (!el)
            return false;
        const tag = el.tagName ? el.tagName.toUpperCase() : '';
        if (tag === 'TEXTAREA')
            return true;
        if (tag === 'INPUT') {
            const type = (el.getAttribute('type') || 'text').toLowerCase().trim();
            return TEXT_INPUT_TYPES.has(type);
        }
        return !!el.isContentEditable;
    }

    function findAnchor(el) {
        if (!el)
            return null;
        const tag = el.tagName ? el.tagName.toUpperCase() : '';
        if ((tag === 'A' || tag === 'AREA') && el.hasAttribute('href'))
            return el;
        return typeof el.closest === 'function' ? el.closest('a[href], area[href]') : null;
    }

    function resolveHref(anchor) {
        if (!anchor)
            return '';
        const raw = anchor.getAttribute('href');
        if (raw === null || raw === undefined)
            return '';
        const trimmed = raw.trim();
        if (/^javascript:/i.test(trimmed))
            return '';
        try {
            return new URL(trimmed, anchor.ownerDocument.baseURI).href;
        } catch (e) {
            return '';
        }
    }

    function isAllowedHintUrl(url) {
        if (!url)
            return false;
        if (/^https?:\/\//i.test(url))
            return true;
        if (/^file:\/\//i.test(url) && /^file:\/\//i.test(window.location.href || ''))
            return true;
        return false;
    }

    // The point to click, in the top document's viewport (CSS pixels), measured now: the middle
    // (or the top-left corner) of the element's visible box, kept only if a click there would
    // reach the element through every frame. Otherwise the reason it cannot be clicked.
    function clickPoint(hint) {
        if (!hint.el.isConnected || !hint.rectEl.isConnected)
            return { refuse: 'gone' };
        const frameCache = new Map();
        const geom = frameGeometry(hint.frameChain, window.innerWidth, window.innerHeight, frameCache);
        if (!geom)
            return { refuse: 'offscreen' };
        const rect = pickRect(hint.rectEl, geom.offsetX, geom.offsetY, geom.clip);
        if (!rect)
            return { refuse: 'offscreen' };
        const point = visiblePoint(hint.el, hint.rectEl, rect, hint.frameChain, frameCache);
        if (!point)
            return { refuse: 'covered' };
        return point;
    }

    // The overlay goes once the page has seen the real click (or after a second), never before
    // the click is sent: its removal is visible to the page.
    function clearAfterClick(win) {
        const done = () => {
            if (state.phase === 'clicking')
                clear();
        };
        const onClick = (e) => {
            if (e.isTrusted)
                setTimeout(done, 0);
        };
        try {
            addTrackedListener(win, 'click', onClick, { capture: true });
        } catch (e) {}
        state.clickTimer = setTimeout(done, CLEAR_AFTER_CLICK_MS);
    }

    function activateHint(hint, modeOrNewTab) {
        const el = hint.el;
        if (!el || !el.isConnected) {
            clear();
            return { status: 'refused', reason: 'gone' };
        }
        // Checked now, not when the label was drawn, across every mode (open, newTab, yank):
        // the page may have moved or covered it. A control that cannot be reached is refused;
        // it is never opened, yanked or script-clicked instead.
        const point = clickPoint(hint);
        if (point.refuse) {
            clear();
            return { status: 'refused', reason: point.refuse };
        }
        const mode = normalizeMode(modeOrNewTab);
        if (mode === 'newTab') {
            const anchor = findAnchor(el);
            if (anchor) {
                clear();
                const raw = (anchor.getAttribute('href') || '').trim();
                if (/^javascript:/i.test(raw))
                    return { status: 'ignored' };
                const url = resolveHref(anchor);
                if (url)
                    return { status: 'openNewTab', url: url };
                return { status: 'ignored' };
            }
        }
        if (mode === 'yank') {
            clear();
            const anchor = findAnchor(el);
            if (!anchor)
                return { status: 'noUrl' };
            const url = resolveHref(anchor);
            // Mail and phone links are copied too: the browser copies their address or number.
            if (isAllowedHintUrl(url) || /^(mailto|tel):/i.test(url))
                return { status: 'yankUrl', url: url };
            return { status: 'noUrl', reason: 'scheme' };
        }
        const win = el.ownerDocument && el.ownerDocument.defaultView;
        if (isTextInput(el)) {
            clear();
            if (win && typeof win.focus === 'function')
                win.focus();
            if (typeof el.focus === 'function')
                el.focus({ preventScroll: true });
            try {
                if (typeof el.selectionStart === 'number' && typeof el.value === 'string') {
                    const end = el.value.length;
                    el.setSelectionRange(end, end);
                }
            } catch (e) {}
            return { status: 'activated', kind: 'focus' };
        }
        // A real mouse click from the browser: trusted, with user activation, so a popup the
        // click opens (a sign-in window) is allowed and sites that ignore script clicks react.
        pendingClick = el;
        state.phase = 'clicking';
        state.chosen = null;
        clearAfterClick(win || window);
        return { status: 'activated', kind: 'point', x: point.x, y: point.y };
    }

    // A label is complete: it stays alone on screen while the browser waits for the key's
    // release, then commits.
    function choose(hint) {
        state.phase = 'chosen';
        state.chosen = hint;
        applyFilter();
        return { status: 'chosen' };
    }

    function commit() {
        if (state.phase !== 'chosen' || !state.chosen)
            return { status: 'inactive' };
        return activateHint(state.chosen, state.mode);
    }

    function key(ch) {
        if (state.phase === 'chosen' || state.phase === 'clicking')
            return { status: 'busy' };
        if (state.phase !== 'active')
            return { status: 'inactive' };
        const letter = typeof ch === 'string' ? ch.toLowerCase() : '';
        if (letter.length !== 1 || ALPHABET.indexOf(letter) < 0)
            return { status: 'filter', typed: state.typed, remaining: countMatched() };
        const next = state.typed + letter;
        let exact = null;
        let count = 0;
        for (let i = 0; i < state.hints.length; ++i) {
            const h = state.hints[i];
            if (h.label.startsWith(next)) {
                count++;
                if (h.label === next)
                    exact = h;
            }
        }
        if (count === 0)
            return { status: 'filter', typed: state.typed, remaining: countMatched() };
        state.typed = next;
        if (exact && count === 1)
            return choose(exact);
        return { status: 'filter', typed: state.typed, remaining: applyFilter() };
    }

    function backspace() {
        if (state.phase === 'chosen' || state.phase === 'clicking')
            return { status: 'busy' };
        if (state.phase !== 'active')
            return { status: 'inactive' };
        if (state.typed.length > 0)
            state.typed = state.typed.slice(0, -1);
        return { status: 'filter', typed: state.typed, remaining: applyFilter() };
    }

    function confirm() {
        if (state.phase === 'chosen' || state.phase === 'clicking')
            return { status: 'busy' };
        if (state.phase !== 'active')
            return { status: 'inactive' };
        let match = null;
        let count = 0;
        for (let i = 0; i < state.hints.length; ++i) {
            if (state.hints[i].matched) {
                match = state.hints[i];
                count++;
            }
        }
        if (count === 1 && match) {
            state.typed = match.label;
            return choose(match);
        }
        return { status: 'filter', typed: state.typed, remaining: count };
    }

    // Only when the browser found no input item to send the real click to.
    function clickPending() {
        const el = pendingClick;
        pendingClick = null;
        clear();
        if (!el || !el.isConnected)
            return false;
        if (typeof el.focus === 'function')
            el.focus({ preventScroll: true });
        el.click();
        return true;
    }

    window.__ndHints = {
        clickPending: clickPending,
        start: start,
        key: key,
        backspace: backspace,
        confirm: confirm,
        commit: commit,
        clear: clear
    };
})();
