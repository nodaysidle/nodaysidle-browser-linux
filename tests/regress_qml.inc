// Plan 09 regression checks for the page scripts (login.js, hints.js) and the start page
// (home.html): each one fails on the code before the fix its message names. The shipped files
// run whole, from the same resources the app loads, in QJSEngine over a small fake page: a DOM
// with boxes, z-order hit testing, capture and bubble events, trusted and script events, a
// manual clock and mutation records. Only what a fixed scenario needs is faked.
// Included into tests/checks.cpp inside its anonymous namespace.

const char *const kRegressFakePage = R"JS(
var __now = 1000000;
Date.now = function () { return __now; };
var __timers = [];
var __nextTimer = 1;
function setTimeout(fn, ms) { var id = __nextTimer++; __timers.push({ id: id, at: __now + (ms || 0), fn: fn, every: 0 }); return id; }
function setInterval(fn, ms) { var id = __nextTimer++; __timers.push({ id: id, at: __now + ms, fn: fn, every: ms }); return id; }
function clearTimeout(id) { __timers = __timers.filter(function (t) { return t.id !== id; }); }
var clearInterval = clearTimeout;
function requestAnimationFrame(fn) { return setTimeout(fn, 16); }
var cancelAnimationFrame = clearTimeout;
// Runs every timer due in the next ms, in time order.
function __advance(ms) {
    var end = __now + ms;
    for (;;) {
        var next = null;
        for (var i = 0; i < __timers.length; ++i)
            if (__timers[i].at <= end && (!next || __timers[i].at < next.at))
                next = __timers[i];
        if (!next)
            break;
        __now = next.at;
        if (next.every)
            next.at += next.every;
        else
            clearTimeout(next.id);
        next.fn();
    }
    __now = end;
}

var __lines = [];
var console = {
    log: function () { __lines.push(Array.prototype.join.call(arguments, ' ')); },
    warn: function () {}, error: function () {}, info: function () {}, debug: function () {}
};
var __ndNonce = 'NONCE:';
var __ndMaskKey = 'mask-key';
function __messages() {
    return __lines.filter(function (l) { return l.indexOf(__ndNonce) === 0; })
                  .map(function (l) { return JSON.parse(l.slice(__ndNonce.length)); });
}
function __sent(t) { return __messages().filter(function (m) { return m.t === t; }); }

function TextEncoder() {}
TextEncoder.prototype.encode = function (text) {
    var out = [];
    for (var i = 0; i < text.length; ++i) {
        var c = text.codePointAt(i);
        if (c > 0xffff) ++i;
        if (c < 0x80) out.push(c);
        else if (c < 0x800) out.push(0xc0 | (c >> 6), 0x80 | (c & 63));
        else if (c < 0x10000) out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
        else out.push(0xf0 | (c >> 18), 0x80 | ((c >> 12) & 63), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
    }
    return new Uint8Array(out);
};
var crypto = { getRandomValues: function (a) { for (var i = 0; i < a.length; ++i) a[i] = (i * 37 + 11) & 255; return a; } };
function btoa(bin) {
    var abc = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/', out = '';
    for (var i = 0; i < bin.length; i += 3) {
        var n = (bin.charCodeAt(i) << 16) | ((i + 1 < bin.length ? bin.charCodeAt(i + 1) : 0) << 8) | (i + 2 < bin.length ? bin.charCodeAt(i + 2) : 0);
        out += abc[(n >> 18) & 63] + abc[(n >> 12) & 63] + (i + 1 < bin.length ? abc[(n >> 6) & 63] : '=') + (i + 2 < bin.length ? abc[n & 63] : '=');
    }
    return out;
}

var __storage = {};
var __storageWrites = [];
var sessionStorage = {
    getItem: function (k) { return Object.prototype.hasOwnProperty.call(__storage, k) ? __storage[k] : null; },
    setItem: function (k, v) { __storageWrites.push(k); __storage[k] = String(v); },
    removeItem: function (k) { delete __storage[k]; }
};

var location = { origin: 'https://login.example', href: 'https://login.example/signin' };
function URL(u, base) {
    this.href = /^[a-z][a-z0-9+.-]*:/i.test(u) ? u : String(base).replace(/[^\/]*$/, '') + u;
}
var __sheets = [];
function CSSStyleSheet() { this.text = ''; }
CSSStyleSheet.prototype.replaceSync = function (t) { this.text = t; __sheets.push(t); };

var Node = { ELEMENT_NODE: 1, DOCUMENT_POSITION_PRECEDING: 2, DOCUMENT_POSITION_FOLLOWING: 4 };

// Mutation records go to observers of the changed node; __flushMutations delivers them.
var __observers = [];
function __notify(target) {
    for (var i = 0; i < __observers.length; ++i)
        if (__observers[i].targets.indexOf(target) >= 0)
            __observers[i].records.push({ type: 'childList', target: target });
}
function MutationObserver(fn) { this.fn = fn; this.targets = []; this.records = []; }
MutationObserver.prototype.observe = function (target) {
    if (this.targets.indexOf(target) < 0) this.targets.push(target);
    if (__observers.indexOf(this) < 0) __observers.push(this);
};
MutationObserver.prototype.disconnect = function () {
    var self = this;
    this.targets = [];
    this.records = [];
    __observers = __observers.filter(function (o) { return o !== self; });
};
MutationObserver.prototype.takeRecords = function () { var r = this.records; this.records = []; return r; };
function __flushMutations() {
    var list = __observers.slice();
    for (var i = 0; i < list.length; ++i) {
        if (list[i].records.length) {
            var r = list[i].takeRecords();
            list[i].fn(r, list[i]);
        }
    }
}

function __listen(target, type, fn, opts) {
    if (!target.__l) target.__l = [];
    target.__l.push({ type: type, fn: fn, capture: opts === true || !!(opts && opts.capture) });
}
function __unlisten(target, type, fn) {
    target.__l = (target.__l || []).filter(function (l) { return !(l.type === type && l.fn === fn); });
}
function __call(node, ev, capture) {
    var list = (node.__l || []).slice();
    for (var i = 0; i < list.length; ++i)
        if (list[i].type === ev.type && (capture === null || list[i].capture === capture))
            list[i].fn.call(node, ev);
}
// Capture from the window down, the target, then bubbling back up.
function __dispatch(target, ev) {
    ev.target = target;
    var path = [];
    for (var n = target; n; n = n.parentNode) path.push(n);
    if (path[path.length - 1] === document) path.push(window);
    for (var i = path.length - 1; i >= 1; --i) __call(path[i], ev, true);
    __call(target, ev, null);
    if (ev.bubbles)
        for (var j = 1; j < path.length; ++j) __call(path[j], ev, false);
    return !ev.defaultPrevented;
}
function Event(type, init) {
    this.type = type;
    this.bubbles = !!(init && init.bubbles);
    this.isTrusted = false;
    this.defaultPrevented = false;
}
Event.prototype.preventDefault = function () { this.defaultPrevented = true; };
// What the person does (trusted) and what a page script does (not trusted).
function __trusted(target, type, extra) {
    var ev = new Event(type, { bubbles: true });
    ev.isTrusted = true;
    Object.assign(ev, extra || {});
    __dispatch(target, ev);
    return ev;
}
function __scripted(target, type, extra) {
    var ev = new Event(type, { bubbles: true });
    Object.assign(ev, extra || {});
    __dispatch(target, ev);
    return ev;
}

function __parseAttr(a) {
    var p = /^\[([\w-]+)(?:=("?)([^"\]]*)\2)?\]$/.exec(a);
    if (!p) throw new Error('fake page cannot match ' + a);
    return p;
}
function __attrOk(el, a) {
    var p = __parseAttr(a);
    var v = el.getAttribute(p[1]);
    if (v === null) return false;
    return p[3] === undefined || v === p[3];
}
function __matchOne(el, sel) {
    var m = /^([a-zA-Z*]*)((?:\[[^\]]+\])*)((?::not\(\[[^\]]+\]\))*)$/.exec(sel.trim());
    if (!m) throw new Error('fake page cannot match ' + sel);
    if (m[1] && m[1] !== '*' && el.localName !== m[1].toLowerCase()) return false;
    var attrs = m[2].match(/\[[^\]]+\]/g) || [];
    for (var i = 0; i < attrs.length; ++i) if (!__attrOk(el, attrs[i])) return false;
    var nots = m[3].match(/\[[^\]]+\]/g) || [];
    for (var j = 0; j < nots.length; ++j) if (__attrOk(el, nots[j])) return false;
    return true;
}
function __matches(el, selector) {
    if (!el.attrs) return false;
    var parts = selector.split(',');
    for (var i = 0; i < parts.length; ++i) if (__matchOne(el, parts[i])) return true;
    return false;
}
function __descendants(root) {
    var out = [];
    (function walk(n) { for (var i = 0; i < n.childNodes.length; ++i) { out.push(n.childNodes[i]); walk(n.childNodes[i]); } })(root);
    return out;
}

// var, not class: QJSEngine keeps a script's top-level class to that one script.
var Element = class Element {
    constructor(tag) {
        this.localName = String(tag).toLowerCase();
        this.tagName = this.localName.toUpperCase();
        this.attrs = {};
        this.childNodes = [];
        this.parentNode = null;
        this.box = null;
        this.z = 0;
        this.css = { display: 'block', visibility: 'visible', opacity: '1', pointerEvents: 'auto' };
        this.labels = [];
        this.textContent = '';
        this.className = '';
        this.disabled = false;
        this.readOnly = false;
        this.isContentEditable = false;
        this.focusCount = 0;
        this.clickCount = 0;
        this.popoverOpen = false;
        var props = {};
        this.style = { props: props, setProperty: function (n, v, p) { props[n] = v + (p ? ' !' + p : ''); } };
        var classes = [];
        this.classList = {
            add: function (c) { if (classes.indexOf(c) < 0) classes.push(c); },
            remove: function (c) { var i = classes.indexOf(c); if (i >= 0) classes.splice(i, 1); },
            contains: function (c) { return classes.indexOf(c) >= 0; }
        };
    }
    get parentElement() { return this.parentNode instanceof Element && this.parentNode !== document ? this.parentNode : null; }
    get ownerDocument() { return document; }
    get isConnected() { for (var n = this; n; n = n.parentNode) if (n === document) return true; return false; }
    get childElementCount() { return this.childNodes.length; }
    get id() { return this.getAttribute('id') || ''; }
    get name() { return this.getAttribute('name') || ''; }
    get title() { return this.getAttribute('title') || ''; }
    get form() {
        for (var n = this.parentNode; n && n !== document; n = n.parentNode)
            if (n.localName === 'form') return n;
        return null;
    }
    get shadowRoot() { return this.shadow && this.shadow.mode === 'open' ? this.shadow : null; }
    getAttribute(n) { return Object.prototype.hasOwnProperty.call(this.attrs, n) ? this.attrs[n] : null; }
    setAttribute(n, v) { this.attrs[n] = String(v); }
    hasAttribute(n) { return this.getAttribute(n) !== null; }
    appendChild(c) {
        if (c.localName === '#fragment') {
            var kids = c.childNodes.slice();
            for (var i = 0; i < kids.length; ++i) this.appendChild(kids[i]);
            return c;
        }
        if (c.parentNode) c.parentNode.removeChild(c);
        c.parentNode = this;
        this.childNodes.push(c);
        __notify(this);
        return c;
    }
    removeChild(c) {
        var i = this.childNodes.indexOf(c);
        if (i >= 0) {
            this.childNodes.splice(i, 1);
            c.parentNode = null;
            c.popoverOpen = false;
            __notify(this);
        }
        return c;
    }
    remove() { if (this.parentNode) this.parentNode.removeChild(this); }
    contains(o) { for (var n = o; n; n = n.parentNode) if (n === this) return true; return false; }
    getRootNode() { var n = this; while (n.parentNode) n = n.parentNode; return n; }
    matches(sel) { return sel === ':popover-open' ? this.popoverOpen && this.isConnected : __matches(this, sel); }
    closest(sel) { for (var n = this; n && n !== document; n = n.parentNode) if (__matches(n, sel)) return n; return null; }
    querySelectorAll(sel) { return __descendants(this).filter(function (e) { return __matches(e, sel); }); }
    querySelector(sel) { var all = this.querySelectorAll(sel); return all.length ? all[0] : null; }
    compareDocumentPosition(other) {
        var all = __descendants(document);
        return all.indexOf(other) > all.indexOf(this) ? Node.DOCUMENT_POSITION_FOLLOWING : Node.DOCUMENT_POSITION_PRECEDING;
    }
    getBoundingClientRect() {
        var b = this.box || { left: 0, top: 0, width: 0, height: 0 };
        return { left: b.left, top: b.top, width: b.width, height: b.height, right: b.left + b.width, bottom: b.top + b.height, x: b.left, y: b.top };
    }
    getClientRects() { var r = this.getBoundingClientRect(); return r.width > 0 && r.height > 0 ? [r] : []; }
    focus() { this.focusCount++; document.activeElement = this; }
    click() { this.clickCount++; __dispatch(this, new Event('click', { bubbles: true })); }
    dispatchEvent(ev) { return __dispatch(this, ev); }
    addEventListener(t, f, o) { __listen(this, t, f, o); }
    removeEventListener(t, f) { __unlisten(this, t, f); }
    attachShadow(init) {
        if (this.shadow) throw new Error('NotSupportedError');
        var s = new Element('#shadow-root');
        s.host = this;
        s.mode = init.mode;
        s.adoptedStyleSheets = [];
        this.shadow = s;
        return s;
    }
    showPopover() { this.popoverOpen = true; }
};

var HTMLInputElement = class HTMLInputElement extends Element {
    constructor() { super('input'); this.storedValue = ''; this.valueSets = 0; this.selectionStart = 0; }
    get type() { return (this.getAttribute('type') || 'text').toLowerCase(); }
    get autocomplete() { return this.getAttribute('autocomplete') || ''; }
    setSelectionRange() {}
};
Object.defineProperty(HTMLInputElement.prototype, 'value', {
    get: function () { return this.storedValue; },
    set: function (v) { this.storedValue = String(v); this.valueSets++; },
    configurable: true
});

function getComputedStyle(el) { return el.css; }
var window = {
    innerWidth: 1000,
    innerHeight: 800,
    location: location,
    getComputedStyle: getComputedStyle,
    focus: function () {},
    addEventListener: function (t, f, o) { __listen(window, t, f, o); },
    removeEventListener: function (t, f) { __unlisten(window, t, f); }
};

var __created = [];
function __make(tag) { return String(tag).toLowerCase() === 'input' ? new HTMLInputElement() : new Element(tag); }
var document = new Element('#document');
document.defaultView = window;
document.baseURI = location.href;
document.activeElement = null;
document.documentElement = new Element('html');
document.appendChild(document.documentElement);
document.head = document.documentElement.appendChild(new Element('head'));
document.body = document.documentElement.appendChild(new Element('body'));
document.createElementNS = function (ns, tag, options) {
    var el = __make(tag);
    __created.push({ ns: ns, tag: String(tag), options: options, el: el });
    return el;
};
document.createElement = function (tag, options) { return document.createElementNS('', tag, options); };
document.createDocumentFragment = function () { return new Element('#fragment'); };
// The topmost element with a box at (x, y): highest z, then the later one in document order.
document.elementFromPoint = function (x, y) {
    if (x < 0 || y < 0 || x >= window.innerWidth || y >= window.innerHeight)
        return null;
    var best = null;
    var all = __descendants(document);
    for (var i = 0; i < all.length; ++i) {
        var e = all[i];
        var b = e.box;
        if (!b || e.css.pointerEvents === 'none' || e.css.display === 'none' || e.css.visibility === 'hidden')
            continue;
        if (x >= b.left && x < b.left + b.width && y >= b.top && y < b.top + b.height && (!best || e.z >= best.z))
            best = e;
    }
    return best;
};

// One element of the page: __el('input', {type: 'password'}, form, [left, top, width, height]).
function __el(tag, attrs, parent, box, text) {
    var e = __make(tag);
    for (var k in attrs || {}) e.setAttribute(k, attrs[k]);
    if (box) e.box = { left: box[0], top: box[1], width: box[2], height: box[3] };
    if (text) e.textContent = text;
    (parent || document.body).appendChild(e);
    return e;
}
// A field the person types into.
function __type(field, text) {
    field.value = text;
    __trusted(field, 'input');
}
)JS";

QString regressResource(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// One page: the fake DOM, a scenario's setup, then a shipped script.
class RegressPage {
public:
    RegressPage(const QString &setup, const QString &script = QString()) {
        QJSValue r = m_engine.evaluate(QString::fromUtf8(kRegressFakePage), "fakepage.js");
        if (r.isError())
            m_error = "fake page: " + r.toString();
        if (m_error.isEmpty()) {
            r = m_engine.evaluate(setup, "setup.js");
            if (r.isError())
                m_error = "setup: " + r.toString() + " line " + r.property("lineNumber").toString();
        }
        if (m_error.isEmpty() && !script.isEmpty()) {
            r = m_engine.evaluate(regressResource(script), script);
            if (r.isError())
                m_error = script + ": " + r.toString() + " line " + r.property("lineNumber").toString();
        }
    }
    QString error() const { return m_error; }
    // A JS expression that is true when the behaviour holds; a throw counts as a failure.
    void expect(const QString &js, const QString &what) {
        if (!m_error.isEmpty()) {
            check(false, what + " (page did not load: " + m_error + ")");
            return;
        }
        const QJSValue r = m_engine.evaluate(js, "check.js");
        if (r.isError())
            check(false, what + " (threw: " + r.toString() + " line " + r.property("lineNumber").toString() + ")");
        else
            check(r.toBool(), what);
        if (!r.isError() && !r.toBool())
            fprintf(stderr, "  the page said: %s\n", qPrintable(m_engine.evaluate("JSON.stringify(__lines)").toString()));
    }
    // A step of the scenario; a throw is reported, since the expectations after it mean nothing.
    void run(const QString &js) {
        if (!m_error.isEmpty())
            return;
        const QJSValue r = m_engine.evaluate(js, "step.js");
        if (r.isError())
            m_error = "step threw: " + r.toString() + " line " + r.property("lineNumber").toString();
    }

private:
    QJSEngine m_engine;
    QString m_error;
};

// A sign-in form: account and password fields and a Sign in button, laid out apart.
const char *const kLoginForm = R"JS(
var form = __el('form', {}, null, [0, 0, 400, 300]);
var user = __el('input', { type: 'text', name: 'username', autocomplete: 'username' }, form, [10, 10, 200, 24]);
var pw = __el('input', { type: 'password', name: 'password' }, form, [10, 50, 200, 24]);
var signIn = __el('button', { type: 'submit' }, form, [10, 90, 80, 24], 'Sign in');
)JS";

void regressLoginChecks() {
    const QString login = ":/login.js";
    {
        RegressPage page(kLoginForm, login);
        page.expect("typeof window.__ndFill === 'function'", "login.js loads in the fake page");
        page.run("__advance(300)");
        page.expect("__sent('forms').length === 1 && __sent('forms')[0].pw === true",
                    "login.js reports the page's password form");
        page.expect("__sent('need').filter(function (m) { return m.pw; }).length === 0",
                    "77c7788: a saved password is not asked for when the page loads");
        // 7d0ef5e: messages carry the origin of the document that sent them.
        page.expect("__messages().length > 0 && __messages().every(function (m) { return m.o === 'https://login.example'; })",
                    "7d0ef5e: every login message names the sending document's origin");
    }
    {
        RegressPage page(kLoginForm, login);
        page.run("__advance(300); user.value = 'alice';"
                 "__scripted(pw, 'click'); __scripted(pw, 'keydown', { key: 'a' }); __advance(300);"
                 "var afterScript = __sent('need').filter(function (m) { return m.pw; }).length;"
                 "__trusted(pw, 'click');");
        page.expect("afterScript === 0 && __sent('need').filter(function (m) { return m.pw; }).length === 1 &&"
                    "__sent('need').filter(function (m) { return m.pw; })[0].user === 'alice'",
                    "77c7788: only the person's own click or key press on the field asks for the password");
    }
    {
        // Identifier-first: the account on one screen, the password on the next.
        RegressPage page(R"JS(
var form = __el('form', {}, null, [0, 0, 400, 300]);
var user = __el('input', { type: 'text', name: 'identifier', autocomplete: 'username' }, form, [10, 10, 200, 24]);
)JS", login);
        page.run("__advance(300); __type(user, 'alice');"
                 "var writesWhileTyping = __storageWrites.length;"
                 "user.remove();"
                 "var pw = __el('input', { type: 'password', name: 'password' }, form, [10, 50, 200, 24]);"
                 "sessionStorage.setItem('__nd_user', 'mallory');"
                 "__advance(300); __trusted(pw, 'click');");
        page.expect("writesWhileTyping === 0", "77c6954: the typed account name stays out of the page's sessionStorage");
        page.expect("__sent('need').filter(function (m) { return m.pw; }).length === 1 &&"
                    "__sent('need').filter(function (m) { return m.pw; })[0].user === 'alice'",
                    "77c6954: an account name the page forges in sessionStorage is not sent as the account");
    }
    {
        RegressPage page(R"JS(
var form = __el('form', {}, null, [0, 0, 400, 300]);
var email = __el('input', { type: 'email', name: 'q', autocomplete: 'email' }, form, [10, 10, 200, 24]);
)JS", login);
        page.run("__advance(300); window.__ndFill('alice@example.com', null);");
        page.expect("__sent('need').filter(function (m) { return !m.pw; }).length === 1 && email.value === 'alice@example.com'",
                    "c963f13: an identifier-first page whose account field is an email field gets the account filled");
    }
    {
        RegressPage page(QString::fromUtf8(kLoginForm) + R"JS(
var forgot = __el('button', { type: 'button' }, form, [100, 90, 120, 24], 'Forgot password?');
var help = __el('a', { href: '/help' }, form, [230, 90, 40, 24], 'Help');
var other = __el('form', {}, null, [0, 400, 400, 100]);
var subscribe = __el('button', { type: 'submit' }, other, [10, 410, 80, 24], 'Subscribe');
)JS", login);
        page.run("__advance(300); user.value = 'alice'; pw.value = 'hunter2';"
                 "__trusted(forgot, 'click'); __trusted(help, 'click'); __trusted(subscribe, 'click');"
                 "var savedBefore = __sent('save-masked').length;"
                 "__trusted(signIn, 'click');");
        page.expect("savedBefore === 0",
                    "c963f13: Forgot password, a link or another form's button does not offer to save the login");
        page.expect("__sent('save-masked').length === 1", "the form's own Sign in button offers to save the login");
    }
    {
        // A second password form (change password): the person clicks that one.
        RegressPage page(QString::fromUtf8(kLoginForm) + R"JS(
var other = __el('form', {}, null, [0, 400, 400, 100]);
var pw2 = __el('input', { type: 'password', name: 'current' }, other, [10, 410, 200, 24]);
)JS", login);
        page.run("__advance(300); window.__ndFill('alice', 'secret');"
                 "var filledUnasked = pw.value + pw2.value;"
                 "__trusted(pw2, 'click'); window.__ndFill('alice', 'secret');");
        page.expect("filledUnasked === '' && pw2.value === 'secret' && pw.value === ''",
                    "7d0ef5e: a saved password goes only into the password field the person clicked");
    }
    {
        RegressPage page(QString::fromUtf8(kLoginForm) + R"JS(
var faint = __el('input', { type: 'password', name: 'p2' }, form, [10, 130, 200, 24]);
faint.css = { display: 'block', visibility: 'visible', opacity: '0.1', pointerEvents: 'auto' };
var covered = __el('input', { type: 'password', name: 'p3' }, form, [10, 170, 200, 24]);
var cover = __el('div', {}, null, [0, 160, 400, 40]);
cover.z = 5;
var away = __el('input', { type: 'password', name: 'p4' }, form, [-600, 10, 200, 24]);
)JS", login);
        page.run("__advance(300); __trusted(faint, 'click'); __trusted(covered, 'click'); __trusted(away, 'click');");
        page.expect("__sent('need').filter(function (m) { return m.pw; }).length === 0",
                    "7d0ef5e: a click on a see-through, covered or off-screen password field does not ask for the password");
    }
    {
        RegressPage page(kLoginForm, login);
        page.run("__advance(300); user.value = 'alice'; pw.value = 'hunter2';"
                 "__scripted(form, 'submit'); __scripted(pw, 'keydown', { key: 'Enter' }); __scripted(signIn, 'click');"
                 "var e = new Event('submit', { bubbles: true }); e.isTrusted = true; form.dispatchEvent(e);"
                 "var savedByScript = __sent('save-masked').length;"
                 "__trusted(pw, 'keydown', { key: 'Enter' });");
        page.expect("savedByScript === 0",
                    "7d0ef5e: a script cannot raise the save prompt (script submit, Enter or click, or a submit with no recent gesture)");
        page.expect("__sent('save-masked').length === 1", "the person's own Enter in the password field offers to save the login");
    }
}

// Three links in a column; Alt+F labels them a, s, d from the top.
const char *const kHintsPage = R"JS(
var linkA = __el('a', { href: 'https://a.example/' }, null, [10, 10, 100, 20], 'A');
var linkB = __el('a', { href: 'https://b.example/' }, null, [10, 60, 100, 20], 'B');
var linkC = __el('a', { href: 'https://c.example/' }, null, [10, 110, 100, 20], 'C');
var H = function () { return window.__ndHints; };
function host() {
    var kids = document.documentElement.childNodes;
    for (var i = 0; i < kids.length; ++i) if (kids[i].shadow) return kids[i];
    return null;
}
// A label typed to the end, then the key's release.
function pick(label) {
    var r;
    for (var i = 0; i < label.length; ++i) r = H().key(label[i]);
    return r.status === 'chosen' ? H().commit() : r;
}
)JS";

void regressHintsChecks() {
    const QString hints = ":/hints.js";
    {
        RegressPage page(kHintsPage, hints);
        page.expect("H().start({ mode: 'open', nonce: 'HN:', seq: 7 }).count === 3", "hints.js labels the three links of the fake page");
        page.expect("(function () { var h = host(); var made = __created.filter(function (c) { return c.el === h; })[0];"
                    " return !!h && h.localName === 'div' && made && made.options === undefined; })()",
                    "f05728c: the hint overlay's host is a plain div, not a custom-element name a page can define first");
        page.expect("__sheets.some(function (t) { return /:host::before,\\s*:host::after\\s*\\{[^}]*content:\\s*none\\s*!important[^}]*display:\\s*none\\s*!important/.test(t); })",
                    "f05728c: a page's div::before and div::after rules draw nothing on the overlay host");
    }
    {
        RegressPage page(kHintsPage, hints);
        page.run("H().start({ mode: 'open' }); var r = pick('a');"
                 "var first = H().clickPending(); var clicksAfterFirst = linkA.clickCount; var second = H().clickPending();"
                 "H().start({ mode: 'open' }); pick('s'); linkB.remove(); var gone = H().clickPending();");
        page.expect("r.status === 'activated' && r.kind === 'point' && first === true && clicksAfterFirst === 1 &&"
                    "linkA.focusCount >= 1 && second === false && linkA.clickCount === 1 && gone === false && linkB.clickCount === 0",
                    "8bc12b6: when no input item takes the real click, the hinted element gets exactly one script click");
    }
    {
        // A cover laid over the first link after its label was drawn.
        RegressPage page(kHintsPage, hints);
        page.run("var results = {};"
                 "['open', 'newTab', 'yank'].forEach(function (mode) {"
                 "  H().start({ mode: mode });"
                 "  var cover = __el('div', {}, null, [0, 0, 400, 40]); cover.z = 10;"
                 "  results[mode] = pick('a');"
                 "  cover.remove();"
                 "});"
                 "function refused(r) { return r.status === 'refused' && r.reason === 'covered'; }");
        page.expect("refused(results.open) && linkA.clickCount === 0",
                    "013a0a3: a link covered after its label was drawn is refused, never script-clicked instead");
        page.expect("refused(results.newTab) && refused(results.yank)",
                    "b670b68: a covered link is refused in the new-tab and copy modes too, never opened or copied");
    }
    {
        RegressPage page(kHintsPage, hints);
        page.run("H().start({ mode: 'open' }); var chosen = H().key('a');"
                 "var busy = [H().key('s').status, H().backspace().status, H().confirm().status];"
                 "var shownWhileHeld = !!host() && host().isConnected; var clicksWhileHeld = linkA.clickCount;"
                 "var committed = H().commit();");
        page.expect("chosen.status === 'chosen' && busy.join() === 'busy,busy,busy' && shownWhileHeld && clicksWhileHeld === 0 &&"
                    "committed.status === 'activated' && committed.kind === 'point'",
                    "013a0a3: a completed label waits for the key's release (commit) and ignores further keys");
    }
    {
        RegressPage page(kHintsPage, hints);
        page.run("H().start({ mode: 'open' }); var h = host(); pick('a');"
                 "var keptAfterCommit = h.isConnected;"
                 "__trusted(linkA, 'click'); var keptUntilTimer = h.isConnected; __advance(1);"
                 "var goneAfterClick = !h.isConnected;"
                 "H().start({ mode: 'open' }); var h2 = host(); pick('a');"
                 "__advance(999); var keptBeforeTimeout = h2.isConnected; __advance(1);");
        page.expect("keptAfterCommit && keptUntilTimer && goneAfterClick && keptBeforeTimeout && !h2.isConnected",
                    "013a0a3: the overlay stays until the page has seen the real click, or a second has passed");
    }
    {
        RegressPage page(kHintsPage, hints);
        page.run("H().start({ mode: 'open', nonce: 'HN:', seq: 7 }); var h = host();"
                 "h.remove(); __flushMutations(); var back = h.parentNode === document.documentElement && h.popoverOpen;"
                 "h.remove(); __flushMutations();");
        page.expect("back && !h.isConnected && __lines.indexOf('HN:{\"t\":\"hints\",\"ev\":\"cancel\",\"seq\":7}') >= 0 &&"
                    "H().key('a').status === 'inactive'",
                    "013a0a3: an overlay the page removes comes back once; removed again, hints end and the browser is told");
    }
}

// The start page's own markup and inline script.
void regressHomeChecks() {
    const QString html = regressResource(":/home.html");
    check(!html.isEmpty(), "home.html is in the resources");
    const qsizetype script = html.indexOf("<script>");
    const qsizetype style = html.indexOf("<style>");
    const qsizetype scriptEnd = html.indexOf("</script>", script);
    QString inlineScript;
    if (script >= 0 && style >= 0 && script < style && scriptEnd > script)
        inlineScript = html.mid(script + 8, scriptEnd - script - 8);
    {
        RegressPage page("window.__ndTheme = { '--bg': '#fafafa', '--strong': '#111111' };");
        page.run(inlineScript);
        page.expect("document.documentElement.style.props['--bg'] === '#fafafa' && document.documentElement.style.props['--strong'] === '#111111'",
                    "4d9d153: the start page applies the injected Omarchy theme before its stylesheet, so the first paint has it");
    }
    static const QRegularExpression inputTag("<input\\b[^>]*>", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression autofocus("\\sautofocus\\b", QRegularExpression::CaseInsensitiveOption);
    bool searchFound = false;
    bool grabs = false;
    for (auto it = inputTag.globalMatch(html); it.hasNext();) {
        const QString tag = it.next().captured(0);
        searchFound = searchFound || tag.contains("name=\"q\"");
        grabs = grabs || autofocus.match(tag).hasMatch();
    }
    check(searchFound && !grabs, "1d0a796: the start page's search field does not take the keyboard (no autofocus), so Ctrl+T can type an address");

    // The browser knows a search came from its own start page by this hidden field.
    static const QRegularExpression form("<form\\b[^>]*>(.*?)</form>",
                                         QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    bool marked = false;
    for (auto it = form.globalMatch(html); it.hasNext();) {
        const QString body = it.next().captured(1);
        if (!body.contains("name=\"q\""))
            continue;
        for (auto in = inputTag.globalMatch(body); in.hasNext();) {
            const QString tag = in.next().captured(0);
            marked = marked || (tag.contains("type=\"hidden\"") && tag.contains("name=\"nd_home\"") && tag.contains("value=\"1\""));
        }
    }
    check(marked, "c963f13: the start page's search form sends the hidden nd_home=1 that marks it as the browser's own");
}

void regressionQmlChecks() {
    regressLoginChecks();
    regressHintsChecks();
    regressHomeChecks();
}
