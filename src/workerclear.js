.pragma library

// The service-worker step of "Clear cookies and site data".
//
// A page made in place at an origin cannot reach its service workers (getRegistrations throws
// InvalidStateError: only documents loaded from the network get a container), and QtWebEngine has
// no API for them. Chromium's DevTools protocol has one, and a WebEngineView set as another
// view's devToolsView talks to it in process, without a debugging port. Main.qml runs that
// hidden inspector; this file decides what it is sent and what its answers mean, so the verdict
// can be tested without an engine.
//
// Steps: ServiceWorker.enable (its first registration list is a full snapshot, empty or not),
// then, once the site's tabs are discarded, Storage.clearDataForOrigin with "service_workers"
// for every origin of the site plus the origin of every live registration inside the site,
// then ServiceWorker.disable and enable again. Only that fresh snapshot decides the verdict:
// a reply of {} comes back for an origin that had nothing too.

// Far above the frontend's own message counter, so its replies and ours never cross.
var firstId = 7340000;

function create(origins, inSite) {
    return {
        origins: origins.slice(),
        inSite: inSite,
        nextId: firstId,
        pending: {},
        live: {},
        before: [],
        phase: "new",
        released: false,
        clearsLeft: 0,
        verdict: null
    };
}

function message(job, method, params) {
    const id = job.nextId++;
    job.pending[id] = method;
    return { id: id, method: method, params: params || {} };
}

function originOf(url) {
    const m = /^([a-z][a-z0-9+.-]*:\/\/[^/?#]+)/i.exec(url || "");
    return m ? m[1].toLowerCase() : "";
}

function liveSiteScopes(job) {
    const out = [];
    for (const id in job.live) {
        const scope = job.live[id];
        if (scope && job.inSite(scope) && out.indexOf(scope) < 0)
            out.push(scope);
    }
    return out;
}

function begin(job) {
    job.phase = "enabling";
    return [message(job, "ServiceWorker.enable")];
}

// Called once the site's tabs are discarded: a page still running could register again.
function release(job) {
    job.released = true;
    return job.phase === "ready" && !job.verdict ? clear(job) : [];
}

function clear(job) {
    job.phase = "clearing";
    job.before = liveSiteScopes(job);
    const seen = {};
    const out = [];
    const add = function (origin) {
        if (origin && !seen[origin]) {
            seen[origin] = true;
            out.push(message(job, "Storage.clearDataForOrigin", { origin: origin, storageTypes: "service_workers" }));
        }
    };
    job.origins.forEach(add);
    job.before.forEach(function (scope) { add(originOf(scope)); });
    job.clearsLeft = out.length;
    return out.length > 0 ? out : recheck(job);
}

function recheck(job) {
    job.phase = "rechecking";
    return [message(job, "ServiceWorker.disable"), message(job, "ServiceWorker.enable")];
}

function fail(job, reason) {
    if (!job.verdict)
        job.verdict = { ok: false, removed: 0, left: [], reason: reason };
}

function finish(job) {
    const left = liveSiteScopes(job);
    const removed = job.before.filter(function (scope) { return left.indexOf(scope) < 0; }).length;
    job.verdict = { ok: left.length === 0, removed: removed, left: left,
                    reason: left.length === 0 ? "" : "still registered" };
    return [];
}

// Takes one protocol message (a reply or an event) and returns the messages to send next.
function receive(job, msg) {
    if (!msg || job.verdict)
        return [];
    if (msg.method === "ServiceWorker.workerRegistrationUpdated") {
        const regs = (msg.params && msg.params.registrations) || [];
        for (const r of regs)
            job.live[r.registrationId] = r.isDeleted ? "" : r.scopeURL;
        if (job.phase === "snapshot") {
            job.phase = "ready";
            return job.released ? clear(job) : [];
        }
        if (job.phase === "resnapshot")
            return finish(job);
        return [];
    }
    if (msg.id === undefined || !(msg.id in job.pending))
        return [];
    const method = job.pending[msg.id];
    delete job.pending[msg.id];
    if (msg.error) {
        fail(job, method + ": " + (msg.error.message || "error " + msg.error.code));
        return [];
    }
    if (method === "ServiceWorker.enable") {
        // The snapshot follows the reply; whatever came before belongs to an older listing.
        job.live = {};
        job.phase = job.phase === "rechecking" ? "resnapshot" : "snapshot";
    } else if (method === "Storage.clearDataForOrigin") {
        if (--job.clearsLeft === 0)
            return recheck(job);
    }
    return [];
}

// Installed in the DevTools frontend page; true once its message hooks are in place. Our
// replies and the registration events come back as nonce-prefixed console lines; large
// messages arrive in chunks and are put back together first.
function hookScript(nonce) {
    return "(() => {"
        + " if (window.__ndWorkerHook) return true;"
        + " if (typeof DevToolsAPI !== 'object' || !window.InspectorFrontendHost"
        + "     || typeof InspectorFrontendHost.sendMessageToBackend !== 'function') return false;"
        + " const tag = " + JSON.stringify(nonce) + ";"
        + " const pass = text => { let o; try { o = typeof text === 'string' ? JSON.parse(text) : text; } catch (e) { return; }"
        + "   if (o && (o.id >= " + firstId + " || o.method === 'ServiceWorker.workerRegistrationUpdated'))"
        + "     console.log(tag + JSON.stringify(o)); };"
        + " let buffer = '', size = 0;"
        + " const whole = DevToolsAPI.dispatchMessage;"
        + " DevToolsAPI.dispatchMessage = function (m) { pass(m); return whole.apply(this, arguments); };"
        + " const chunk = DevToolsAPI.dispatchMessageChunk;"
        + " if (chunk) DevToolsAPI.dispatchMessageChunk = function (part, total) {"
        + "   if (total) { buffer = ''; size = total; } buffer += part;"
        + "   if (size && buffer.length >= size) { pass(buffer); buffer = ''; size = 0; }"
        + "   return chunk.apply(this, arguments); };"
        + " window.__ndWorkerHook = true; return true; })()";
}

function sendScript(messages) {
    return "(" + JSON.stringify(messages)
        + ").forEach(m => InspectorFrontendHost.sendMessageToBackend(JSON.stringify(m))); true";
}

function parseConsole(nonce, text) {
    if (!nonce || typeof text !== "string" || text.indexOf(nonce) !== 0)
        return null;
    try {
        return JSON.parse(text.substring(nonce.length));
    } catch (e) {
        return null;
    }
}
