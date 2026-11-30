// Runs in an isolated world on every top-level page, so page scripts cannot see or forge it.
// It finds login forms, reports a submitted login and fills a saved one. Messages reach the
// browser as console lines that start with the per-run nonce (__ndNonce, set by the host).
(function () {
    const send = (message) => console.log(__ndNonce + JSON.stringify(message));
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

    window.__ndFill = function (user, pass) {
        const pw = pass === null ? null : passwordFields().find((f) => f.autocomplete !== 'new-password' && !f.value);
        const userField = usernameField(pw);
        if (user && userField && !userField.value)
            setValue(userField, user);
        if (pw)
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
        const userField = isPassword ? usernameField(field) : field;
        send({ t: 'need', pw: isPassword, user: (userField && userField.value) || lastTypedUser() });
    }

    function onGesture(e) {
        if (!e.isTrusted)
            return;
        const field = e.target;
        if (!(field instanceof HTMLInputElement) || !visible(field))
            return;
        const type = (field.getAttribute('type') || '').toLowerCase();
        if (type === 'password' || (textTypes.has(type) && looksLikeUser(field)))
            requestFill(field);
    }
    document.addEventListener('click', onGesture, true);
    document.addEventListener('keydown', onGesture, true);

    function scan() {
        const all = passwordFields();
        // On load only the account name may be prefilled: identifier-first sign-ins need it,
        // and a username is not a secret. The password always waits for a gesture.
        if (all.length === 0) {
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
        send({ t: 'save', user: user, pass: pw.value });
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

    document.addEventListener('submit', (e) => {
        const pw = e.target.querySelector && e.target.querySelector('input[type=password]');
        if (pw)
            report(pw);
    }, true);
    document.addEventListener('keydown', (e) => {
        if (e.key === 'Enter' && e.target instanceof HTMLInputElement && e.target.type === 'password')
            report(e.target);
    }, true);
    document.addEventListener('click', (e) => {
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
