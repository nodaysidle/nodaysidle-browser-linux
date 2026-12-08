// Runs in an isolated world on every top-level page, so page scripts cannot see or forge it.
// It finds login forms, reports a submitted login and fills a saved one. Messages reach the
// browser as console lines that start with the per-run nonce (__ndNonce, set by the host).
// __ndMaskKey, also set by the host, keys the mask on a submitted login and is never sent.
(function () {
    // Every message names the document that sent it (o), so the browser never has to guess
    // from the tab's address, which already shows the next site while this page still runs.
    // checks: begin send
    const send = (message) => console.log(__ndNonce + JSON.stringify(Object.assign({ o: location.origin }, message)));
    // checks: end send
    // Kept in this isolated world only: page scripts cannot read or write it.
    let rememberedUser = '';
    const textTypes = new Set(['text', 'email', 'tel', '']);

    function visible(el) {
        if (!el || el.disabled || el.readOnly)
            return false;
        const box = el.getBoundingClientRect();
        if (box.width < 4 || box.height < 4)
            return false;
        const style = getComputedStyle(el);
        return style.visibility !== 'hidden' && style.display !== 'none';
    }

    // Stricter than visible(), for the one field a saved password may go into: the person
    // has to be able to see it. A page script can stretch a transparent field over the page
    // to catch a click, or focus one that sits off screen and wait for a key press.
    function seen(el) {
        if (!visible(el))
            return false;
        if (el.checkVisibility && !el.checkVisibility({ visibilityProperty: true, opacityProperty: true, contentVisibilityAuto: true }))
            return false;
        let opacity = 1;
        for (let node = el; node; node = node.parentElement)
            opacity *= parseFloat(getComputedStyle(node).opacity);
        if (!(opacity >= 0.2))
            return false;
        // In the window and on top at its own centre; a label lying over its field counts.
        const box = el.getBoundingClientRect();
        const top = document.elementFromPoint(box.left + box.width / 2, box.top + box.height / 2);
        return top === el || (top !== null && Array.from(el.labels || []).some((label) => label.contains(top)));
    }

    const passwordFields = () => Array.from(document.querySelectorAll('input[type=password]')).filter(visible);

    function looksLikeUser(field) {
        return /\b(username|email)\b/.test(field.autocomplete) || field.type === 'email' ||
            /user|email|login|ident|account/i.test(field.name + ' ' + field.id);
    }

    // The visible text field just before the password field, or on identifier-first pages
    // the best-matching visible username or email field.
    function usernameField(pw) {
        const scope = (pw && pw.form) || document;
        const fields = Array.from(scope.querySelectorAll('input'))
            .filter((f) => textTypes.has((f.getAttribute('type') || '').toLowerCase()) && visible(f));
        if (!pw) {
            return fields.find((f) => /\b(username|email)\b/.test(f.autocomplete)) ||
                fields.find((f) => f.type === 'email') ||
                fields.find((f) => looksLikeUser(f)) ||
                null;
        }
        let found = null;
        for (const f of fields)
            if (f.compareDocumentPosition(pw) & Node.DOCUMENT_POSITION_FOLLOWING)
                found = f;
        return found;
    }

    // Multi-step sign-ins ask for the account first and the password on the next screen.
    function lastTypedUser() {
        return rememberedUser;
    }
    document.addEventListener('input', (e) => {
        const field = e.target;
        if (field instanceof HTMLInputElement && textTypes.has((field.getAttribute('type') || '').toLowerCase()) &&
            field.value && looksLikeUser(field)) {
            rememberedUser = field.value;
        }
    }, true);

    function setValue(field, value) {
        // The native setter keeps frameworks that track values (React) from ignoring the change.
        Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value').set.call(field, value);
        field.dispatchEvent(new Event('input', { bubbles: true }));
        field.dispatchEvent(new Event('change', { bubbles: true }));
    }

    // The fields the person last clicked or typed in. A password goes into that field and
    // no other: without one in this document, nothing is filled.
    let passwordTarget = null;
    let userTarget = null;

    window.__ndFill = function (user, pass) {
        if (pass === null) {
            const field = userTarget && userTarget.isConnected && visible(userTarget) ? userTarget : usernameField(null);
            userTarget = null;
            if (user && field && !field.value)
                setValue(field, user);
            return;
        }
        const pw = passwordTarget;
        passwordTarget = null;
        if (!pw || !pw.isConnected || pw.type !== 'password' || pw.value || !seen(pw))
            return;
        const userField = usernameField(pw);
        if (user && userField && !userField.value)
            setValue(userField, user);
        setValue(pw, pass);
    };

    const asked = new WeakSet();
    let lastHasPassword = null;
    let scanTimer = 0;

    // A saved password is only offered after the person clicks or types into the field
    // themselves. Page scripts can dispatch events, but they cannot make isTrusted true,
    // so a third-party script or an XSS payload cannot pull the password into the DOM.
    function requestFill(field) {
        const isPassword = field.type === 'password';
        if (field.value || asked.has(field))
            return;
        if (isPassword && field.autocomplete === 'new-password')
            return;
        asked.add(field);
        if (isPassword)
            passwordTarget = field;
        else
            userTarget = field;
        const userField = isPassword ? usernameField(field) : field;
        send({ t: 'need', pw: isPassword, user: (userField && userField.value) || lastTypedUser() });
    }

    function onGesture(e) {
        if (!e.isTrusted)
            return;
        const field = e.target;
        if (!(field instanceof HTMLInputElement))
            return;
        const type = (field.getAttribute('type') || '').toLowerCase();
        if (type === 'password' ? seen(field) : (textTypes.has(type) && looksLikeUser(field) && visible(field)))
            requestFill(field);
    }
    document.addEventListener('click', onGesture, true);
    document.addEventListener('keydown', onGesture, true);

    function scan() {
        const all = passwordFields();
        // On load only the account name may be prefilled: identifier-first sign-ins need it,
        // and a username is not a secret. The password always waits for a gesture.
        // A private window prefills nothing on load: a page would learn the account unasked.
        if (all.length === 0 && !(typeof __ndPrivate !== 'undefined' && __ndPrivate)) {
            const userField = usernameField(null);
            if (userField && !userField.value && !asked.has(userField)) {
                asked.add(userField);
                send({ t: 'need', pw: false, user: '' });
            }
        }
        if (lastHasPassword !== all.length > 0) {
            lastHasPassword = all.length > 0;
            send({ t: 'forms', pw: lastHasPassword });
        }
    }
    const scheduleScan = () => { clearTimeout(scanTimer); scanTimer = setTimeout(scan, 250); };

    // A submitted login goes out in one synchronous console line before the page unloads (so a
    // fast POST redirect cannot lose it), masked with a SHA-256 counter-mode keystream keyed by
    // __ndMaskKey and a fresh random salt. The nonce, salt and masked data on that line are not
    // enough to unmask it, so a copy of the line (a Chromium log written with --enable-logging,
    // a saved console transcript) does not reveal the password. It is a mask, not encryption
    // against anyone inside this process: a debugger attached to the page can read the password
    // field itself, and the isolated world's __ndMaskKey with it.
    // checks: begin mask
    const SHA256_K = new Uint32Array([
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    ]);
    const utf8Encoder = new TextEncoder();

    function sha256(bytes) {
        const len = bytes.length;
        const total = (len + 9 + 63) & ~63;
        const buf = new Uint8Array(total);
        buf.set(bytes);
        buf[len] = 0x80;
        const view = new DataView(buf.buffer);
        view.setUint32(total - 8, Math.floor(len / 0x20000000), false);
        view.setUint32(total - 4, (len << 3) >>> 0, false);

        let h0 = 0x6a09e667, h1 = 0xbb67ae85, h2 = 0x3c6ef372, h3 = 0xa54ff53a;
        let h4 = 0x510e527f, h5 = 0x9b05688c, h6 = 0x1f83d9ab, h7 = 0x5be0cd19;
        const w = new Uint32Array(64);
        for (let off = 0; off < total; off += 64) {
            for (let i = 0; i < 16; ++i)
                w[i] = view.getUint32(off + i * 4, false);
            for (let i = 16; i < 64; ++i) {
                const s0 = ((w[i - 15] >>> 7) | (w[i - 15] << 25)) ^ ((w[i - 15] >>> 18) | (w[i - 15] << 14)) ^ (w[i - 15] >>> 3);
                const s1 = ((w[i - 2] >>> 17) | (w[i - 2] << 15)) ^ ((w[i - 2] >>> 19) | (w[i - 2] << 13)) ^ (w[i - 2] >>> 10);
                w[i] = (w[i - 16] + s0 + w[i - 7] + s1) >>> 0;
            }
            let a = h0, b = h1, c = h2, d = h3, e = h4, f = h5, g = h6, h = h7;
            for (let i = 0; i < 64; ++i) {
                const S1 = ((e >>> 6) | (e << 26)) ^ ((e >>> 11) | (e << 21)) ^ ((e >>> 25) | (e << 7));
                const ch = (e & f) ^ (~e & g);
                const t1 = (h + S1 + ch + SHA256_K[i] + w[i]) >>> 0;
                const S0 = ((a >>> 2) | (a << 30)) ^ ((a >>> 13) | (a << 19)) ^ ((a >>> 22) | (a << 10));
                const maj = (a & b) ^ (a & c) ^ (b & c);
                const t2 = (S0 + maj) >>> 0;
                h = g; g = f; f = e; e = (d + t1) >>> 0;
                d = c; c = b; b = a; a = (t1 + t2) >>> 0;
            }
            h0 = (h0 + a) >>> 0; h1 = (h1 + b) >>> 0; h2 = (h2 + c) >>> 0; h3 = (h3 + d) >>> 0;
            h4 = (h4 + e) >>> 0; h5 = (h5 + f) >>> 0; h6 = (h6 + g) >>> 0; h7 = (h7 + h) >>> 0;
        }
        const out = new Uint8Array(32);
        const outView = new DataView(out.buffer);
        outView.setUint32(0, h0, false); outView.setUint32(4, h1, false);
        outView.setUint32(8, h2, false); outView.setUint32(12, h3, false);
        outView.setUint32(16, h4, false); outView.setUint32(20, h5, false);
        outView.setUint32(24, h6, false); outView.setUint32(28, h7, false);
        return out;
    }

    function randomSaltHex() {
        const bytes = new Uint8Array(16);
        crypto.getRandomValues(bytes);
        let hex = '';
        for (let i = 0; i < bytes.length; ++i)
            hex += bytes[i].toString(16).padStart(2, '0');
        return hex;
    }

    function maskPayload(obj) {
        const saltHex = randomSaltHex();
        const plain = utf8Encoder.encode(JSON.stringify(obj));
        const masked = new Uint8Array(plain.length);
        for (let off = 0, counter = 0; off < plain.length; off += 32, ++counter) {
            const block = sha256(utf8Encoder.encode(__ndMaskKey + ':' + saltHex + ':' + counter));
            const n = Math.min(32, plain.length - off);
            for (let i = 0; i < n; ++i)
                masked[off + i] = plain[off + i] ^ block[i];
        }
        let bin = '';
        for (let i = 0; i < masked.length; ++i)
            bin += String.fromCharCode(masked[i]);
        return { s: saltHex, d: btoa(bin) };
    }
    // checks: end mask

    let lastKey = '';
    let lastAt = 0;

    function report(pw) {
        if (!pw.value)
            return;
        const userField = usernameField(pw);
        const user = (userField && userField.value) || lastTypedUser();
        const key = user + '\n' + pw.value;
        if (key === lastKey && Date.now() - lastAt < 1500)
            return;
        lastKey = key;
        lastAt = Date.now();
        const masked = maskPayload({ user: user, pass: pw.value });
        send({ t: 'save-masked', s: masked.s, d: masked.d });
        // A form that stays on screen means the sign-in did not go through.
        let ticks = 0;
        const timer = setInterval(() => {
            if (!pw.isConnected || !visible(pw)) {
                clearInterval(timer);
                send({ t: 'gone' });
            } else if (++ticks > 25) {
                clearInterval(timer);
                send({ t: 'stuck' });
            }
        }, 400);
    }

    // Only the person's own key press or click reports a login, so a page script cannot
    // raise the save prompt with a name and password of its choosing. A submit event is
    // trusted even when a script asked for it (requestSubmit), so it also needs a recent
    // gesture: 5 s, the time the web platform itself lets one click vouch for what follows.
    let lastGestureAt = 0;
    const markGesture = (e) => {
        if (e.isTrusted)
            lastGestureAt = Date.now();
    };
    document.addEventListener('keydown', markGesture, true);
    document.addEventListener('click', markGesture, true);

    document.addEventListener('submit', (e) => {
        if (!e.isTrusted || Date.now() - lastGestureAt > 5000)
            return;
        const pw = e.target.querySelector && e.target.querySelector('input[type=password]');
        if (pw)
            report(pw);
    }, true);
    document.addEventListener('keydown', (e) => {
        if (e.isTrusted && e.key === 'Enter' && e.target instanceof HTMLInputElement && e.target.type === 'password')
            report(e.target);
    }, true);
    document.addEventListener('click', (e) => {
        if (!e.isTrusted)
            return;
        const button = e.target instanceof Element ? e.target.closest('button, input[type=submit], input[type=button], [role=button], a') : null;
        if (!button || button.tagName === 'A')
            return;
        const label = [button.id, button.getAttribute('class'), button.getAttribute('aria-label'), button.title, button.textContent.slice(0, 40)].join(' ');
        if (/show|hide|reveal|toggle|visib|eye|cancel|close|back|forgot|reset|help|cookie|dismiss|decline|reject|privacy|terms/i.test(label))
            return;
        const pw = passwordFields().find((f) => f.value);
        if (!pw)
            return;
        if (pw.form && ((button.form && button.form !== pw.form) || !pw.form.contains(button)))
            return;
        report(pw);
    }, true);

    new MutationObserver(scheduleScan).observe(document, { childList: true, subtree: true });
    scheduleScan();
})();
