// Plan 07 ("find every hidden rule"): checks for rules that were written down in the trail
// learnings, AGENTS.md, the feature contracts and the code's comments but had no check. The
// table that maps every rule to its check is plans/delusional/proof/07/rules.md.
//
// Hostile inputs come from small deterministic fuzzers: fixed seeds and bounded iterations,
// so a failure is reproducible from its message and the whole group stays well under 5 s.

namespace rules07 {

// xorshift64: the same sequence on every machine and Qt version.
struct Rng {
    quint64 s;
    explicit Rng(quint64 seed) : s(seed * 0x9E3779B97F4A7C15ull + 1) {}
    quint32 next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return quint32(s >> 32);
    }
    int below(int n) { return n <= 0 ? 0 : int(next() % quint32(n)); }
    bool percent(int p) { return below(100) < p; }
    template <typename T, std::size_t N> const T &pick(const T (&items)[N]) { return items[below(int(N))]; }
};

// A literal with its NUL bytes kept.
template <std::size_t N> QByteArray bytesOf(const char (&s)[N]) { return QByteArray(s, qsizetype(N - 1)); }

QString shown(const QByteArray &bytes) { return QString::fromLatin1(bytes.left(300).toPercentEncoding("{}[]\":,/ ")); }

void writeBytes(const QString &path, const QByteArray &bytes) {
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(bytes);
}

QString repoPath(const QString &relative) {
    return QDir::cleanPath(QString::fromUtf8(NDS_TESTS_DIR) + "/../" + relative);
}

QByteArray readRepoFile(const QString &relative) {
    QFile f(repoPath(relative));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Every shipped source file: C++, headers, QML and the page scripts.
QMap<QString, QByteArray> sourceFiles() {
    QMap<QString, QByteArray> files;
    QDirIterator it(repoPath("src"), {"*.cpp", "*.h", "*.qml", "*.js", "*.html"}, QDir::Files);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile f(path);
        if (f.open(QIODevice::ReadOnly))
            files.insert(QFileInfo(path).fileName(), f.readAll());
    }
    return files;
}

QStringList filesMatching(const QMap<QString, QByteArray> &files, const QRegularExpression &re) {
    QStringList hits;
    for (auto it = files.cbegin(); it != files.cend(); ++it)
        if (re.match(QString::fromUtf8(it.value())).hasMatch())
            hits << it.key();
    return hits;
}

// --- Rules that live in the source tree ------------------------------------------------

void sourceRules() {
    const auto files = sourceFiles();
    check(files.contains("main.cpp") && files.contains("Main.qml") && files.size() >= 20,
          QString("rules: the source tree is readable (%1 files)").arg(files.size()));

    // AGENTS.md, learning 2026-11-08: the renderer sandbox stays on. No sandbox-off switch
    // (--no-sandbox, --disable-*-sandbox, QTWEBENGINE_DISABLE_SANDBOX) is set by the code.
    const QStringList sandboxOff = filesMatching(
        files, QRegularExpression(R"(--no-sandbox|--disable-[a-z-]*sandbox|QTWEBENGINE_DISABLE_SANDBOX|--single-process)"));
    check(sandboxOff.isEmpty(), "rules R-SANDBOX: no source turns the renderer sandbox off, found in: " + sandboxOff.join(", "));

    // F16 C3: DevTools open no listening port.
    const QStringList debugPort =
        filesMatching(files, QRegularExpression(R"(remote-debugging|REMOTE_DEBUGGING|remote_debugging)"));
    check(debugPort.isEmpty(), "rules R-DEVTOOLS-PORT: no source opens a remote debugging port, found in: " + debugPort.join(", "));

    // F07 C15 / learning 2026-12-08: the browser writes no key of its own into a page's storage.
    const QStringList clearKey = filesMatching(files, QRegularExpression("__nodaysidle"));
    check(clearKey.isEmpty(), "rules R-NO-STORAGE-KEY: no __nodaysidle key in any source, found in: " + clearKey.join(", "));
    // Learning 2026-12-08 (clearing a site): the per-tab sessionStorage wipe was withdrawn.
    const QStringList wipe = filesMatching(files, QRegularExpression("sessionClearScript|clearSessionSite"));
    check(wipe.isEmpty(), "rules R-WIPE-WITHDRAWN: the withdrawn per-tab sessionStorage wipe is gone, found in: " + wipe.join(", "));

    // Learning 2026-12-07 (new window): a download request's property is state; downloadState
    // reads as undefined with no error.
    const QStringList downloadState = filesMatching(files, QRegularExpression(R"(\bdownloadState\b)"));
    check(downloadState.isEmpty(), "rules R-DOWNLOAD-STATE: no QML reads the nonexistent downloadState, found in: " + downloadState.join(", "));

    // Learning 2026-12-02 (tab address): every login message names its document's origin, and
    // the fill script compares location.origin again before filling.
    check(files.value("login.js").contains("Object.assign({ o: location.origin }, message)"),
          "rules R-LOGIN-ORIGIN: every login.js message carries location.origin");
    // ...because send() is the only way out: the script's one console call sits inside it.
    {
        const QString js = QString::fromUtf8(files.value("login.js"));
        const qsizetype begin = js.indexOf("// checks: begin send"), end = js.indexOf("// checks: end send");
        const qsizetype call = js.indexOf("console.");
        check(begin >= 0 && end > begin && js.count("console.") == 1 && call > begin && call < end,
              "rules R-LOGIN-ORIGIN: login.js reaches the browser only through send(), its one console call");
    }
    check(files.value("vault.cpp").contains("if (location.origin === origin) __ndFill(user, pass);"),
          "rules R-FILL-RECHECK: the fill script fills only when location.origin still matches");

    // Learning 2026-11-25 (page assistant): answers are shown as plain text. The conversation's
    // delegate shows turnCard.content in a TextEdit whose textFormat is PlainText.
    {
        const QString qml = files.value("Main.qml");
        const qsizetype list = qml.indexOf("id: askList");
        const qsizetype shown = list < 0 ? -1 : qml.indexOf("text: turnCard.content", list);
        const qsizetype item = shown < 0 ? -1 : qml.lastIndexOf("TextEdit {", shown);
        const QString block = item < list ? QString() : qml.mid(item, shown - item);
        check(list >= 0 && shown > list && item > list && block.contains("textFormat: TextEdit.PlainText")
                  && !block.contains("RichText") && !block.contains("MarkdownText"),
              "rules R-ASSIST-PLAINTEXT: the assistant's answer is shown in a plain-text TextEdit");
    }

    // Learning 2026-11-05 (permission deny): Allow is kept in memory only. Every profile sets
    // the StoreInMemory permission policy.
    {
        int calls = 0, inMemory = 0;
        for (auto it = files.cbegin(); it != files.cend(); ++it) {
            const QString text = QString::fromUtf8(it.value());
            static const QRegularExpression call(R"(setPersistentPermissionsPolicy\(([^;]*)\);)");
            for (auto m = call.globalMatch(text); m.hasNext();) {
                ++calls;
                if (m.next().captured(1).contains("StoreInMemory"))
                    ++inMemory;
            }
        }
        check(calls >= 1 && calls == inMemory,
              QString("rules R-PERMISSIONS-IN-MEMORY: %1 of %2 permission policies keep grants in memory only").arg(inMemory).arg(calls));
    }

    // F05 behaviour 5: the tab switcher shows page titles and addresses as plain text. Every
    // Text item in TabSwitcher.qml that shows a row's model data sets textFormat PlainText.
    {
        const QStringList lines = QString::fromUtf8(files.value("TabSwitcher.qml")).split('\n');
        int shown = 0;
        QStringList rich;
        for (int i = 0; i < lines.size(); ++i) {
            const QString line = lines.at(i);
            if (line.trimmed() != "Text {")
                continue;
            const QString close = line.left(line.indexOf("Text {")) + "}";
            QString block;
            for (int j = i + 1; j < lines.size() && lines.at(j) != close; ++j)
                block += lines.at(j) + '\n';
            if (!block.contains("modelData."))
                continue;
            ++shown;
            if (!block.contains("textFormat: Text.PlainText"))
                rich << QString::number(i + 1);
        }
        check(shown >= 2 && rich.isEmpty(),
              QString("rules R-SWITCHER-PLAINTEXT: %1 switcher texts show page data as plain text, not plain at lines: ").arg(shown)
                  + rich.join(", "));
    }

    // Learning 2026-12-08: the hint overlay host is a plain element with a closed shadow root,
    // no longer the custom element nd-hints-root that old fixtures matched.
    const QByteArray hints = files.value("hints.js");
    check(!hints.isEmpty() && !hints.contains("nd-hints-root") && !hints.contains("customElements.define"),
          "rules R-HINT-HOST: hints.js defines no nd-hints-root custom element");
    check(QRegularExpression(R"(attachShadow\(\s*\{\s*mode:\s*'closed'\s*\}\s*\))").match(QString::fromUtf8(hints)).hasMatch(),
          "rules R-HINT-HOST: hints.js attaches a closed shadow root");

    // Learning 2026-12-02 (site clear): the hidden clearing page declares an empty icon, or it
    // asks the site for /favicon.ico with its cookies.
    const QString mainQml = QString::fromUtf8(files.value("Main.qml"));
    const auto clearMatch = QRegularExpression(R"(siteClearScript:\s*"([^\n]*))").match(mainQml);
    check(clearMatch.hasMatch() && clearMatch.captured(1).contains("<link rel=icon href='data:,'>"),
          "rules R-CLEAR-FAVICON: the site-clearing page declares an empty icon");

    // Learning 2026-11-25 (release): the version lives in pkgbuild/PKGBUILD and in
    // Launch::version, which main() hands to setApplicationVersion; release notes are
    // docs/releases/vX.Y.Z.md.
    const QString pkgbuild = QString::fromUtf8(readRepoFile("pkgbuild/PKGBUILD"));
    const auto pkgver = QRegularExpression(R"(^pkgver=([0-9][0-9.]*)\s*$)", QRegularExpression::MultilineOption).match(pkgbuild);
    checkEq(pkgver.captured(1), QString::fromLatin1(Launch::version), "rules R-VERSION: PKGBUILD pkgver equals Launch::version");
    check(files.value("main.cpp").contains("setApplicationVersion(QString::fromLatin1(Launch::version))"),
          "rules R-VERSION: main() sets the application version from Launch::version");
    check(QFile::exists(repoPath(QString("docs/releases/v%1.md").arg(QString::fromLatin1(Launch::version)))),
          QString("rules R-RELEASE-NOTES: docs/releases/v%1.md exists").arg(QString::fromLatin1(Launch::version)));

    // Learning 2026-12-02 (tints): the tint amounts are written in theme.cpp, in this suite's
    // contrast check and as Qt.alpha() values in the QML. A QML tint outside the constants
    // breaks the contrast the theme computed.
    const QString theme = QString::fromUtf8(files.value("theme.cpp"));
    const auto constant = [&](const char *name) {
        const auto m = QRegularExpression(QString(R"(constexpr double %1 = ([0-9.]+);)").arg(name)).match(theme);
        return m.hasMatch() ? m.captured(1).toDouble() : -1.0;
    };
    check(constant("tintMin") == tintMin && constant("rowTintMax") == rowTintMax && constant("tintMax") == tintMax
              && constant("redTint") == redTint,
          QString("rules R-TINT-COPY: theme.cpp tints %1/%2/%3/%4 equal the contrast check's copy")
              .arg(constant("tintMin")).arg(constant("rowTintMax")).arg(constant("tintMax")).arg(constant("redTint")));
    const QRegularExpression alpha(R"(Qt\.alpha\(theme\.(accent|red),\s*([0-9.]+)\))");
    int alphas = 0;
    QStringList outside;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        if (!it.key().endsWith(".qml"))
            continue;
        auto m = alpha.globalMatch(QString::fromUtf8(it.value()));
        while (m.hasNext()) {
            const auto one = m.next();
            const double a = one.captured(2).toDouble();
            ++alphas;
            const bool ok = one.captured(1) == "accent" ? (a >= tintMin && a <= tintMax) : a == redTint;
            if (!ok)
                outside << it.key() + ": " + one.captured(0);
        }
    }
    check(alphas >= 10 && outside.isEmpty(),
          QString("rules R-TINT-QML: every Qt.alpha(theme.accent|red) in the QML is inside the computed range (%1 seen), outside: %2")
              .arg(alphas).arg(outside.join("; ")));

    // Learning 2026-11-25 (assistant): deepseek-flash with thinking off, at most 50,000
    // characters of page text, and never the retired model names.
    const QByteArray backend = files.value("backend.cpp");
    check(backend.contains(R"(body["model"] = "deepseek-flash")") && !backend.contains("deepseek-chat")
              && !backend.contains("deepseek-reasoner"),
          "rules R-ASSIST-MODEL: the page assistant asks deepseek-flash, never a retired model");
    check(backend.contains(R"(thinking["type"] = "disabled")"), "rules R-ASSIST-THINKING: thinking is turned off in the request");
    check(backend.contains("text.left(50000)"), "rules R-ASSIST-50K: at most 50,000 characters of page text are sent");
}

// --- Ad blocker: network rules ----------------------------------------------------------

const char *const fuzzHosts[] = {"ads.example", "t.ads.example", "site.example", "cdn.site.example", "x.co.uk",
                                 "a.x.co.uk", "other.example", "xn--bcher-kva.example"};
const char *const fuzzPaths[] = {"/", "/ad", "/ads/", "/js/a.js", "/banner.gif", "/a/b?q=1", "/track?id=2&x=y",
                                 "/AD/Big", "/x.js|", "/p^q"};
const char *const fuzzOptions[] = {"script", "image", "stylesheet", "xmlhttprequest", "subdocument", "font", "media",
                                   "websocket", "ping", "other", "~script", "~image", "third-party", "3p",
                                   "~third-party", "1p", "important", "match-case", "domain=site.example",
                                   "domain=~cdn.site.example|site.example", "domain=x.co.uk|other.example",
                                   "document", "popup", "csp=script-src 'none'", "redirect=noop.js", "badfilter",
                                   "all", "elemhide", "generichide", "removeparam=x", "bogus", "domain=", "~"};

QByteArray randomPattern(Rng &rng) {
    QByteArray p;
    const int parts = 1 + rng.below(3);
    for (int i = 0; i < parts; ++i) {
        if (rng.percent(60))
            p += rng.pick(fuzzHosts);
        if (rng.percent(60))
            p += rng.pick(fuzzPaths);
        if (rng.percent(25))
            p += '*';
        if (rng.percent(25))
            p += '^';
    }
    return p;
}

QByteArray randomRuleLine(Rng &rng) {
    switch (rng.below(12)) {
    case 0: {  // raw bytes: NUL, high bytes, CR, separators
        QByteArray b;
        const int n = rng.below(40);
        for (int i = 0; i < n; ++i)
            b += char(rng.below(256));
        return b.replace('\n', 'n');
    }
    case 1:
        return "0.0.0.0 " + QByteArray(rng.pick(fuzzHosts));
    case 2:
        return "/" + randomPattern(rng) + "[0-9]+/";
    case 3:
        return QByteArray(rng.below(6000), rng.percent(50) ? 'a' : '*') + "b";
    case 4:
        return "! comment " + randomPattern(rng);
    default:
        break;
    }
    static const char *const prefixes[] = {"", "||", "|", "@@||", "@@", "@@|", "||", "|http://", "|https://"};
    QByteArray line = QByteArray(rng.pick(prefixes)) + randomPattern(rng);
    if (rng.percent(15))
        line += '|';
    if (rng.percent(55)) {
        QByteArrayList opts;
        const int n = 1 + rng.below(3);
        for (int i = 0; i < n; ++i)
            opts << rng.pick(fuzzOptions);
        line += '$' + opts.join(',');
    }
    return line;
}

adfilter::Request randomRequest(Rng &rng) {
    static const char *const schemes[] = {"https://", "http://", "wss://", "HTTPS://"};
    QByteArray url = QByteArray(rng.pick(schemes)) + rng.pick(fuzzHosts) + rng.pick(fuzzPaths);
    if (rng.percent(20))
        url += rng.pick(fuzzPaths);
    QUrl page;
    if (rng.percent(85))
        page = QUrl(QString("https://") + rng.pick(fuzzHosts) + rng.pick(fuzzPaths));
    static const std::uint32_t types[] = {adfilter::Script, adfilter::Image, adfilter::Stylesheet, adfilter::Xhr,
                                          adfilter::Subdocument, adfilter::Font, adfilter::Media, adfilter::Websocket,
                                          adfilter::Ping, adfilter::Other, adfilter::Object};
    return adfilter::Request::make(QUrl(QString::fromLatin1(url)), page, rng.pick(types));
}

void adblockNetworkFuzz() {
    // F13 behaviour 1 and the indexed matcher's own comment: the token index gives the same
    // answer as a scan of every rule, for any list text. Hostile lines must not crash the parser.
    int compared = 0, parsedRules = 0, firstMismatchSeed = -1;
    QString mismatch;
    for (int seed = 1; seed <= 150; ++seed) {
        Rng rng(seed);
        QByteArray list = rng.percent(50) ? "[Adblock Plus 2.0]\n" : "";
        const int lines = 5 + rng.below(30);
        for (int i = 0; i < lines; ++i)
            list += randomRuleLine(rng) + (rng.percent(10) ? "\r\n" : "\n");
        BlockRules rules;
        rules.parseList(list);
        parsedRules += rules.networkRules;
        for (int i = 0; i < 60; ++i) {
            const adfilter::Request r = randomRequest(rng);
            const bool indexed = rules.network.matchBlock(r).block;
            const bool linear = rules.network.linearMatch(r, false);
            rules.decide(r);
            ++compared;
            if (indexed != linear && firstMismatchSeed < 0) {
                firstMismatchSeed = seed;
                mismatch = QString("%1 on %2 type %3: indexed %4 linear %5")
                               .arg(QString::fromLatin1(r.url), r.page.toString()).arg(r.type).arg(indexed).arg(linear);
            }
        }
    }
    check(firstMismatchSeed < 0,
          QString("rules R-ABP-INDEX: the indexed block matcher equals the linear scan (seed %1: %2)").arg(firstMismatchSeed).arg(mismatch));
    check(compared == 150 * 60 && parsedRules > 300,
          QString("rules R-ABP-INDEX: %1 requests compared over %2 parsed rules").arg(compared).arg(parsedRules));

    // Lists are untrusted, so matching never backtracks: 40 wildcards against a long URL return.
    // A backtracking matcher would not finish this run at all.
    BlockRules wild;
    QByteArray many;
    for (int i = 0; i < 40; ++i)
        many += "a*";
    wild.parseList("[Adblock Plus 2.0]\n" + many + "b\n||ads.example^*a*a*a*a*a*a*a*a*c|\n");
    const QByteArray longUrl = "https://ads.example/" + QByteArray(8000, 'a');
    bool any = false;
    QElapsedTimer took;
    took.start();
    for (int i = 0; i < 20; ++i)
        any = wild.decide(adfilter::Request::make(QUrl(QString::fromLatin1(longUrl)), QUrl("https://site.example/"), adfilter::Script)) || any;
    const qint64 ms = took.elapsed();
    check(!any, "rules R-ABP-NO-BACKTRACK: 40 wildcards against an 8,000-byte URL return without a match");
    // A matcher that only slows down (quadratic, not exponential) still finishes, so time it too.
    check(ms < 1000, QString("rules R-ABP-NO-BACKTRACK: the 20 decisions took %1 ms (limit 1000)").arg(ms));
}

// --- Ad blocker: element hiding ---------------------------------------------------------

// An independent reading of one output line: "<selector>{display:none!important}" where the
// selector has no way out of its rule and loads nothing.
bool safeHidingLine(const QByteArray &line) {
    const QByteArray tail = "{display:none!important}";
    if (!line.endsWith(tail))
        return false;
    const QByteArray sel = line.left(line.size() - tail.size());
    if (sel.isEmpty())
        return false;
    char quote = 0;
    int parens = 0, brackets = 0;
    for (const char c : sel) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f || c == '{' || c == '}' || c == ';' || c == '@' || c == '\\' || c == '<')
            return false;
        if (quote) {
            if (c == quote)
                quote = 0;
            continue;
        }
        if (c == '"' || c == '\'')
            quote = c;
        else if (c == '(')
            ++parens;
        else if (c == ')' && --parens < 0)
            return false;
        else if (c == '[')
            ++brackets;
        else if (c == ']' && --brackets < 0)
            return false;
    }
    const QByteArray lower = sel.toLower();
    return quote == 0 && parens == 0 && brackets == 0 && !lower.contains("url(") && !lower.contains("expression(")
        && !lower.contains("/*");
}

void cosmeticFuzz() {
    // F13 behaviour 2: a selector from a list can only hide. Nothing in a hiding sheet can
    // close its rule, open a comment, import a sheet or load a URL.
    static const char *const atoms[] = {"div", ".ad", "#x", "[href*=\"ads\"]", "[title='}']", ":not(", ")", "(", "[", "]",
                                        ",", ">", "+", "~", " ", "\"", "'", "{", "}", ";", "@import", "\\", "/*", "*/",
                                        "url(", "expression(", ":has-text(", "<", "\x01", "\xC3\xA9", "*",
                                        ":nth-child(2n+1)", "::before", "a[b=\"c\"]", "URL(", "uRl(", "Expression("};
    static const char *const prefixes[] = {"##", "##", "site.example##", "~a.site.example,site.example##", "#@#",
                                           "#?#", "##+js(", "site.example#@#", "x.co.uk##", "a.site.example##"};
    QByteArray list = "[Adblock Plus 2.0]\n";
    Rng rng(7);
    for (int i = 0; i < 3000; ++i) {
        QByteArray sel;
        const int n = 1 + rng.below(6);
        for (int k = 0; k < n; ++k)
            sel += rng.pick(atoms);
        list += QByteArray(rng.pick(prefixes)) + sel + "\n";
    }
    BlockRules rules;
    rules.parseList(list);
    int lines = 0;
    QByteArray bad;
    for (const char *host : {"site.example", "a.site.example", "other.example", "x.co.uk"}) {
        for (const bool generic : {false, true}) {
            const QByteArray css = rules.cosmetic.stylesheetFor(host, generic);
            for (const QByteArray &line : css.split('\n')) {
                if (line.isEmpty())
                    continue;
                ++lines;
                if (bad.isEmpty() && !safeHidingLine(line))
                    bad = line;
            }
        }
    }
    check(bad.isEmpty(), "rules R-COSMETIC-ONLY-HIDES: every hiding line is one closed, inert rule, bad: " + QString::fromUtf8(bad));
    check(rules.cosmeticRules > 50 && rules.skippedRules > 50 && lines > 50,
          QString("rules R-COSMETIC-ONLY-HIDES: the fuzz both kept and skipped rules (%1 kept, %2 skipped, %3 lines)")
              .arg(rules.cosmeticRules).arg(rules.skippedRules).arg(lines));
}

// --- Importer CSV -------------------------------------------------------------------------

QString csvField(const QString &field, bool forceQuote) {
    const bool quote = forceQuote || field.contains(',') || field.contains('"') || field.contains('\n') || field.contains('\r');
    if (!quote)
        return field;
    QString q = field;
    q.replace("\"", "\"\"");
    return "\"" + q + "\"";
}

void csvFuzz() {
    // Importer::parseCsv reads what an RFC 4180 writer wrote: quotes, doubled quotes, commas,
    // CR, LF and CRLF inside quoted fields, blank lines skipped. Any text at all parses without
    // a crash and without inventing characters.
    static const char *const atoms[] = {"a", "bc", ",", "\"", "\n", "\r", "\r\n", " ", "\xC3\xA9", "\xF0\x9D\x84\x9E",
                                        "", "https://ex.example/?a=1,2", "p\"w", "\t"};
    int tables = 0;
    QString firstBad;
    for (int seed = 1; seed <= 300; ++seed) {
        Rng rng(seed);
        QList<QStringList> table;
        const int rows = 1 + rng.below(6), cols = 1 + rng.below(5);
        for (int r = 0; r < rows; ++r) {
            QStringList row;
            for (int c = 0; c < cols; ++c) {
                QString f;
                const int n = rng.below(4);
                for (int k = 0; k < n; ++k)
                    f += QString::fromUtf8(rng.pick(atoms));
                if (rng.percent(3))
                    f += QChar(0);
                row << f;
            }
            table << row;
        }
        const QString eol = rng.percent(50) ? "\n" : "\r\n";
        QString text;
        for (int r = 0; r < rows; ++r) {
            QStringList quoted;
            for (const QString &f : table[r])
                quoted << csvField(f, rng.percent(20));
            text += quoted.join(',');
            if (r + 1 < rows || rng.percent(50))
                text += eol;
        }
        QList<QStringList> want;
        for (const QStringList &row : table)
            if (!(row.size() == 1 && row.first().isEmpty()))
                want << row;
        ++tables;
        if (Importer::parseCsv(text) != want && firstBad.isEmpty())
            firstBad = QString("seed %1: %2").arg(seed).arg(QString::fromUtf8(QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact)));
    }
    check(firstBad.isEmpty(), QString("rules R-CSV-ROUNDTRIP: %1 written tables parse back unchanged, first bad %2").arg(tables).arg(firstBad));

    static const char16_t garbageAtoms[] = {u'"', u',', u'\n', u'\r', u'a', u'\0', 0xD800, 0xDC00, 0xFEFF, u' '};
    bool sane = true;
    int garbageSeed = -1;
    for (int seed = 1; seed <= 300 && sane; ++seed) {
        Rng rng(seed + 1000);
        QString text;
        const int n = rng.below(200);
        for (int i = 0; i < n; ++i)
            text += QChar(garbageAtoms[rng.below(int(std::size(garbageAtoms)))]);
        const auto parsed = Importer::parseCsv(text);
        qsizetype chars = 0;
        for (const QStringList &row : parsed) {
            sane = sane && !row.isEmpty() && !(row.size() == 1 && row.first().isEmpty());
            for (const QString &f : row)
                chars += f.size();
        }
        sane = sane && chars <= text.size() && parsed.size() <= text.count('\n') + text.count('\r') + 1;
        if (!sane)
            garbageSeed = seed;
    }
    check(sane, QString("rules R-CSV-GARBAGE: any text parses into rows with no blank row and no invented characters (seed %1)").arg(garbageSeed));

    // An unterminated quote swallows the rest of a large file as one field, in one pass.
    const QString open = "url,username,password\n\"" + QString(1 << 20, 'x');
    const auto big = Importer::parseCsv(open);
    check(big.size() == 2 && big[1].size() == 1 && big[1][0].size() == (1 << 20),
          "rules R-CSV-UNTERMINATED: an unterminated quote in a 1 MiB file is one field to the end");
}

// F08 behaviour 2: a custom search template is at most 2 KiB.
void searchTemplateSize() {
    const QString head = "https://search.example/?q=%s&pad=";
    const QString fits = head + QString(2048 - head.size(), 'a');
    const QString over = head + QString(2049 - head.size(), 'a');
    check(fits.size() == 2048 && Preferences::validSearchTemplate(fits) && !Preferences::validSearchTemplate(over),
          "rules R-TEMPLATE-2KIB: a 2,048-character search template is accepted and a 2,049-character one refused");
}

// API keys come from the environment (or fish config) and stay in memory: a profile that
// records visits, bookmarks a page and saves settings holds no copy of either key.
void keysNeverWritten() {
    QTemporaryDir scratch;
    if (!scratch.isValid()) {
        check(false, "rules: a key scratch folder could be made");
        return;
    }
    const QList<QByteArray> vars = {"XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "DEEPSEEK_API_KEY", "TYPESAFE_API_KEY"};
    QHash<QByteArray, QByteArray> saved;
    QSet<QByteArray> unset;
    for (const QByteArray &name : vars) {
        if (qEnvironmentVariableIsSet(name.constData()))
            saved.insert(name, qgetenv(name.constData()));
        else
            unset.insert(name);
    }
    const QByteArray deepseek = "sk-rules07-deepseek-sentinel-5d1c";
    const QByteArray typesafe = "ts-rules07-typesafe-sentinel-9e4a";
    qputenv("XDG_DATA_HOME", scratch.filePath("data").toUtf8());
    qputenv("XDG_CONFIG_HOME", scratch.filePath("config").toUtf8());
    qputenv("XDG_CACHE_HOME", scratch.filePath("cache").toUtf8());
    qputenv("DEEPSEEK_API_KEY", deepseek);
    qputenv("TYPESAFE_API_KEY", typesafe);
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    {
        Backend b;
        b.recordVisit("https://keys.example/", "Keys");
        b.toggleBookmark("Keys", "https://keys.example/");
        b.flushHistory();
        Preferences prefs(dataDir + "/settings.json");
        prefs.setHttpsOnly(false);
        prefs.flush();
    }
    QThreadPool::globalInstance()->waitForDone();
    int files = 0;
    QStringList holders;
    QDirIterator it(scratch.path(), QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile f(it.next());
        ++files;
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = f.readAll();
            if (bytes.contains(deepseek) || bytes.contains(typesafe))
                holders << it.fileName();
        }
    }
    for (const QByteArray &name : vars) {
        if (unset.contains(name))
            qunsetenv(name.constData());
        else
            qputenv(name.constData(), saved.value(name));
    }
    check(files >= 2, QString("rules R-KEYS-NOT-WRITTEN: the profile wrote its history and settings, %1 files").arg(files));
    check(holders.isEmpty(), "rules R-KEYS-NOT-WRITTEN: no file in the profile holds an API key, found in: " + holders.join(", "));
}

// The import gate in front of parseCsv (importer.cpp gatherCsv): only a regular file, at most
// 20 MiB, with url and password columns and at least one row. Hostile rows never crash it.
void csvImportRules() {
    QTemporaryDir dir;
    if (!dir.isValid()) {
        check(false, "rules: a CSV scratch folder could be made");
        return;
    }
    const auto importFile = [&](const QString &path) {
        Backend backend(true);
        auto vault = Vault::openWithKey(dir.filePath("import.vault"), QByteArray(32, '\x5a'), false);
        Importer importer(&backend, vault.get());
        QVariantMap res;
        QEventLoop loop;
        QObject::connect(&importer, &Importer::importFinished, &loop, [&](const QVariantMap &r) {
            res = r;
            loop.quit();
        });
        importer.importPasswordsCsv(path);
        if (res.isEmpty())
            loop.exec();
        res.insert("saved", vault->list("").size());
        QFile::remove(dir.filePath("import.vault"));
        return res;
    };
    const auto refusedWith = [&](const QString &path, const QString &message, const QString &what) {
        const QVariantMap res = importFile(path);
        check(!res.value("ok").toBool() && res.value("message").toString() == message && res.value("saved").toInt() == 0,
              "rules R-CSV-GATE: " + what + " is refused with \"" + message + "\", got \"" + res.value("message").toString() + "\"");
    };
    refusedWith(dir.path(), "That is not a file that can be imported.", "a folder");
    refusedWith("/dev/zero", "That is not a file that can be imported.", "/dev/zero");
    refusedWith(dir.filePath("missing.csv"), "That is not a file that can be imported.", "a missing file");
    const QString big = dir.filePath("big.csv");
    {
        QByteArray body = "url,username,password\n";
        body += QByteArray(20 * 1024 * 1024 + 1 - body.size(), 'a');
        writeBytes(big, body);
    }
    refusedWith(big, "That CSV file is too large to import.", "a file of 20 MiB + 1 byte");
    QFile::remove(big);
    const QString csv = dir.filePath("x.csv");
    writeBytes(csv, "url,username,password\n");
    refusedWith(csv, "That file has no passwords in it.", "a header with no rows");
    writeBytes(csv, "site,user\nhttps://a.example/,me\n");
    refusedWith(csv, "That does not look like a passwords export. It needs url and password columns.", "a file without a password column");

    // Hostile rows: NUL bytes, invalid UTF-8, a lone quote, javascript: and empty URLs. The import
    // finishes, and every saved login has an http(s) origin.
    writeBytes(csv, bytesOf("url,username,password\n"
                            "https://ok.example/,u,p\n"
                            "javascript:alert(1),u,p\n"
                            ",u,p\n"
                            "https://nul.example/\0,u\0,p\0\n"
                            "https://bad.example/\xC0\xAF,u,p\n"
                            "\"https://quote.example/,u,p\n"));
    {
        Backend backend(true);
        auto vault = Vault::openWithKey(dir.filePath("hostile.vault"), QByteArray(32, '\x5a'), false);
        Importer importer(&backend, vault.get());
        bool finished = false;
        QEventLoop loop;
        QObject::connect(&importer, &Importer::importFinished, &loop, [&](const QVariantMap &) {
            finished = true;
            loop.quit();
        });
        importer.importPasswordsCsv(csv);
        if (!finished)
            loop.exec();
        QStringList origins;
        for (const QVariant &entry : vault->list(""))
            origins << entry.toMap().value("origin").toString();
        bool httpOnly = !origins.isEmpty();
        for (const QString &o : origins)
            httpOnly = httpOnly && (o.startsWith("https://") || o.startsWith("http://"));
        check(finished && httpOnly && !origins.join(" ").contains("javascript"),
              "rules R-CSV-HOSTILE: hostile rows import without a crash and save only http(s) origins: " + origins.join(" "));
    }
}

// --- Session file ---------------------------------------------------------------------------

QJsonValue randomJson(Rng &rng, int depth) {
    static const char *const strings[] = {"https://a.example/", "https://b.example/x?y#z", "", "  ", " https://c.example/ ",
                                          "javascript:alert(1)", "qrc:/home.html", "\xC3\xA9", "\t\n"};
    switch (rng.below(depth > 0 ? 9 : 6)) {
    case 0: return QJsonValue();
    case 1: return rng.percent(50);
    case 2: {
        static const double numbers[] = {0, 1, -1, 2, 3, 99, -99, 2147483647.0, 2147483648.0, -2147483649.0, 1e300, 0.5, -0.0};
        return rng.pick(numbers);
    }
    case 3:
    case 4: return QString::fromUtf8(rng.pick(strings));
    case 5: return QString(QChar(0xD800)) + QChar(0);
    case 6:
    case 7: {
        QJsonArray a;
        const int n = rng.below(4);
        for (int i = 0; i < n; ++i)
            a.append(randomJson(rng, depth - 1));
        return a;
    }
    default: {
        static const char *const keys[] = {"urls", "index", "width", "height", "windows", "active", "version", "x"};
        QJsonObject o;
        const int n = rng.below(5);
        for (int i = 0; i < n; ++i)
            o.insert(QString::fromLatin1(rng.pick(keys)), randomJson(rng, depth - 1));
        return o;
    }
    }
}

QJsonObject randomWindow(Rng &rng) {
    QJsonObject w;
    QJsonArray urls;
    const int n = rng.below(4);
    for (int i = 0; i < n; ++i)
        urls.append(rng.percent(70) ? QJsonValue(QString("https://w%1.example/").arg(rng.below(9))) : randomJson(rng, 1));
    if (rng.percent(90))
        w["urls"] = rng.percent(90) ? QJsonValue(urls) : randomJson(rng, 1);
    for (const char *key : {"index", "width", "height"})
        if (rng.percent(70))
            w[key] = rng.percent(70) ? QJsonValue(rng.below(5) - 1) : randomJson(rng, 0);
    return w;
}

QByteArray randomSessionBytes(Rng &rng) {
    QJsonObject root;
    if (rng.percent(80))
        root["version"] = rng.percent(80) ? QJsonValue(2) : randomJson(rng, 0);
    if (rng.percent(85)) {
        QJsonArray wins;
        const int n = rng.below(5);
        for (int i = 0; i < n; ++i)
            wins.append(rng.percent(85) ? QJsonValue(randomWindow(rng)) : randomJson(rng, 1));
        root["windows"] = rng.percent(90) ? QJsonValue(wins) : randomJson(rng, 1);
    }
    if (rng.percent(60))
        root["active"] = rng.percent(70) ? QJsonValue(rng.below(6) - 1) : randomJson(rng, 0);
    if (rng.percent(40))
        root["urls"] = randomJson(rng, 1);
    if (rng.percent(40))
        root["index"] = randomJson(rng, 0);
    QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    switch (rng.below(8)) {
    case 0: bytes.truncate(rng.below(int(bytes.size()) + 1)); break;               // truncated
    case 1: bytes[rng.below(int(bytes.size()))] = char(rng.below(256)); break;     // one byte changed
    case 2: bytes.insert(rng.below(int(bytes.size())), QByteArray(1, '\0')); break; // a NUL byte
    case 3: bytes.insert(rng.below(int(bytes.size())), "\xC0\xFF\xFE"); break;     // invalid UTF-8
    default: break;
    }
    return bytes;
}

// What a decoded session must look like, whatever the file held: at least one window (the
// start page when nothing valid remains), every URL trimmed and non-empty, indexes in range.
QString sessionProblem(const Session::State &s) {
    if (s.windows.isEmpty())
        return "no window";
    if (s.active < 0 || s.active >= s.windows.size())
        return QString("active %1 of %2").arg(s.active).arg(s.windows.size());
    for (const Session::Window &w : s.windows) {
        if (w.urls.isEmpty())
            return "a window without tabs";
        if (w.index < 0 || w.index >= w.urls.size())
            return QString("index %1 of %2").arg(w.index).arg(w.urls.size());
        if (w.width < 0 || w.height < 0)
            return "negative size";
        for (const QString &u : w.urls)
            if (u.isEmpty() || u != u.trimmed())
                return "url \"" + u + "\"";
    }
    return {};
}

bool sameState(const Session::State &a, const Session::State &b) {
    if (a.active != b.active || a.windows.size() != b.windows.size())
        return false;
    for (int i = 0; i < a.windows.size(); ++i) {
        const auto &x = a.windows[i], &y = b.windows[i];
        if (x.urls != y.urls || x.index != y.index || x.width != y.width || x.height != y.height)
            return false;
    }
    return true;
}

void sessionFuzz() {
    // F15 behaviour 4 and session.h: damaged entries are skipped, a file with nothing valid
    // restores the start page, and what decode returns encodes and decodes to itself.
    const QString home = "qrc:/home.html";
    QString problem, roundTrip;
    int restored = 0;
    for (int seed = 1; seed <= 600; ++seed) {
        Rng rng(seed);
        const QByteArray bytes = randomSessionBytes(rng);
        const Session::State s = Session::decode(bytes, home);
        const QString p = sessionProblem(s);
        if (s.windows.size() > 1 || s.windows.value(0).urls.value(0) != home)
            ++restored;
        if (!p.isEmpty() && problem.isEmpty())
            problem = QString("seed %1: %2 from %3").arg(seed).arg(p, shown(bytes));
        if (!sameState(Session::decode(Session::encode(s), home), s) && roundTrip.isEmpty())
            roundTrip = QString("seed %1: %2").arg(seed).arg(shown(bytes));
    }
    check(problem.isEmpty(), "rules R-SESSION-SHAPE: every decoded session is well formed, " + problem);
    check(roundTrip.isEmpty(), "rules R-SESSION-ROUNDTRIP: a decoded session encodes and decodes to itself, " + roundTrip);
    check(restored > 150 && restored < 550, QString("rules R-SESSION-SHAPE: the fuzz mixes restored and start-page sessions (%1 of 600 restored)").arg(restored));

    // Deep nesting, a NUL byte and invalid UTF-8 still give a usable session.
    const Session::State deep = Session::decode(QByteArray(100000, '[') + QByteArray(100000, ']'), home);
    const Session::State nul = Session::decode(bytesOf("{\"windows\":[{\"urls\":[\"https://a.example/\0\"]}]}"), home);
    const Session::State utf8 = Session::decode("{\"windows\":[{\"urls\":[\"https://a.example/\xC0\xAF\"]}]}", home);
    check(deep.windows.size() == 1 && deep.windows[0].urls == QStringList{home} && sessionProblem(nul).isEmpty()
              && sessionProblem(utf8).isEmpty(),
          "rules R-SESSION-SHAPE: nesting 100,000 deep, a NUL byte and invalid UTF-8 give a usable session");
    QJsonArray wins;
    for (int i = 0; i < 2000; ++i)
        wins.append(QJsonObject{{"urls", QJsonArray{QString("https://w%1.example/").arg(i)}}, {"index", 0}});
    const Session::State huge = Session::decode(QJsonDocument(QJsonObject{{"version", 2}, {"windows", wins}, {"active", 1999}}).toJson(), home);
    check(huge.windows.size() == 2000 && huge.active == 1999, "rules R-SESSION-SHAPE: 2,000 windows decode with the active one kept");
}

// --- History and settings files ------------------------------------------------------------

// Runs body with XDG_DATA_HOME pointing at a fresh folder, so the suite's own profile is left
// exactly as it was. body gets the data folder Backend uses there.
void withScratchProfile(const std::function<void(const QString &)> &body) {
    QTemporaryDir scratch;
    const QByteArray saved = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", scratch.path().toUtf8());
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (scratch.isValid() && dataDir.startsWith(scratch.path()) && QDir().mkpath(dataDir))
        body(dataDir);
    else
        check(false, "rules: a scratch profile could be made");
    qputenv("XDG_DATA_HOME", saved);
}

void historyFuzz() {
    // backend.cpp readArrayFile: a history file that is not a JSON array is moved aside and
    // history starts empty; an empty file is no history; an array loads, whatever it holds.
    withScratchProfile([](const QString &dataDir) {
        const QString path = dataDir + "/history.json";
        const auto setAsideFiles = [&]() { return QDir(dataDir).entryList({"history.json.corrupt-*"}, QDir::Files); };
        const auto clean = [&]() {
            QFile::remove(path);
            for (const QString &name : setAsideFiles())
                QFile::remove(dataDir + "/" + name);
        };
        QList<QByteArray> inputs = {
            "", " \n\t", "{}", "null", "42", "\"history\"", "[][]", "[1,]",
            R"([{"url":"https://a.example/","title":"A","time":1},{"url":"https://b.ex)",
            bytesOf("[{\"url\":\"https://a.example/\0\"}]"),
            bytesOf("[{\"url\":\"https://a.example/\"}]\0"),
            "[{\"url\":\"https://a.example/\xC0\xAF\"}]",
            "\xEF\xBB\xBF[{\"url\":\"https://a.example/\"}]",
            QByteArray(5000, '[') + QByteArray(5000, ']'),
            "[" + QByteArray(500, '[') + QByteArray(500, ']') + "]",
            R"([1,"x",null,true,[],{"url":42},{"url":"https://a.example/","time":"soon"}])",
        };
        // A valid file cut at every tenth byte, and with one byte changed.
        const QByteArray valid = R"([{"url":"https://a.example/x","title":"T","time":1700000000},{"url":"https://b.example/","title":"B","time":1700000001}])";
        for (int cut = 0; cut < valid.size(); cut += 10)
            inputs << valid.left(cut);
        Rng rng(31);
        for (int i = 0; i < 15; ++i) {
            QByteArray b = valid;
            b[rng.below(int(b.size()))] = char(rng.below(256));
            inputs << b;
        }
        QString bad;
        int setAsideCount = 0, loadedCount = 0;
        for (const QByteArray &bytes : std::as_const(inputs)) {
            clean();
            writeBytes(path, bytes);
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
            const bool blank = bytes.trimmed().isEmpty();
            const bool array = err.error == QJsonParseError::NoError && doc.isArray();
            qsizetype loaded = -1;
            {
                Backend b;
                loaded = b.searchHistory("", 100000).size();
                b.suggest("a", 10);
                b.searchHistory("example", 10);
            }
            const QStringList moved = setAsideFiles();
            setAsideCount += moved.size();
            loadedCount += loaded > 0;
            const bool ok = blank ? (loaded == 0 && moved.isEmpty())
                          : array ? (loaded == doc.array().size() && moved.isEmpty() && QFile::exists(path))
                                  : (loaded == 0 && moved.size() == 1 && !QFile::exists(path));
            if (!ok && bad.isEmpty())
                bad = QString("%1 (loaded %2, set aside %3)").arg(shown(bytes)).arg(loaded).arg(moved.size());
        }
        check(bad.isEmpty(), QString("rules R-HISTORY-DAMAGED: %1 damaged or odd history files load or are set aside, first bad %2")
                                 .arg(inputs.size()).arg(bad));
        check(setAsideCount > 10 && loadedCount > 5,
              QString("rules R-HISTORY-DAMAGED: the inputs both load (%1) and are set aside (%2)").arg(loadedCount).arg(setAsideCount));

        // Valid arrays of hostile entries: wrong types, NUL and lone surrogates in strings, a
        // 1 MiB title. Searches answer within their limit.
        int searched = 0;
        bool ok = true;
        for (int seed = 1; seed <= 30 && ok; ++seed) {
            Rng rng(seed + 5000);
            QJsonArray entries;
            const int n = rng.below(30);
            for (int i = 0; i < n; ++i) {
                if (rng.percent(25)) {
                    entries.append(randomJson(rng, 2));
                    continue;
                }
                QJsonObject e;
                e["url"] = rng.percent(80) ? QJsonValue(QString("https://h%1.example/%2").arg(rng.below(5)).arg(QChar(0x41 + rng.below(26))))
                                           : randomJson(rng, 1);
                e["title"] = rng.percent(70) ? QJsonValue(QString("T") + QChar(0) + QString::number(i) + QChar(0xD800)) : randomJson(rng, 1);
                e["time"] = rng.percent(80) ? QJsonValue(1700000000 + i) : randomJson(rng, 0);
                entries.append(e);
            }
            if (seed == 1)
                entries.append(QJsonObject{{"url", "https://big.example/"}, {"title", QString(1 << 20, 'x')}, {"time", 1}});
            clean();
            writeBytes(path, QJsonDocument(entries).toJson(QJsonDocument::Compact));
            Backend b;
            ok = b.searchHistory("", 10000).size() == entries.size() && setAsideFiles().isEmpty();
            const QString needles[] = {"h", "example", "T", QString(QChar(0)), QString(QChar(0xD800)), QString::fromUtf8("\xC3\xA9"), "xx", "https://h1"};
            for (const QString &needle : needles) {
                for (const int limit : {1, 5, 100}) {
                    ok = ok && b.searchHistory(needle, limit).size() <= limit && b.suggest(needle, limit).size() <= limit;
                    ++searched;
                }
            }
        }
        check(ok, QString("rules R-HISTORY-ENTRIES: hostile entries load in full and %1 searches keep their limit").arg(searched));
        clean();
    });
}

void settingsFuzz() {
    // F04 behaviour 1 and 3, F08 behaviour 2 and 9, prefs.h: whatever settings.json holds, every
    // flag reads as its stored bool or its default, the search address is a valid template, zoom
    // stays within 25-500 %, filter list ids are clean, and a change keeps unknown keys.
    withScratchProfile([](const QString &dataDir) {
        const QString path = dataDir + "/settings-rules.json";
        const auto clean = [&]() {
            QFile::remove(path);
            for (const QString &name : QDir(dataDir).entryList({"settings-rules.json.corrupt-*"}, QDir::Files))
                QFile::remove(dataDir + "/" + name);
        };
        struct Flag {
            const char *key;
            bool fallback;
            bool (Preferences::*get)() const;
        };
        const Flag flags[] = {{"httpsOnly", true, &Preferences::httpsOnly},
                              {"blockAutoplay", false, &Preferences::blockAutoplay},
                              {"webrtcPublicOnly", true, &Preferences::webrtcPublicOnly},
                              {"stripTrackingParams", true, &Preferences::stripTrackingParams},
                              {"sendGpc", true, &Preferences::sendGpc}};
        const QRegularExpression validId("^[a-z0-9][a-z0-9-]{0,31}$");
        QString bad;
        for (int seed = 1; seed <= 150 && bad.isEmpty(); ++seed) {
            Rng rng(seed + 9000);
            QJsonObject root;
            for (const Flag &f : flags)
                if (rng.percent(70))
                    root[f.key] = rng.percent(50) ? QJsonValue(rng.percent(50)) : randomJson(rng, 1);
            static const char *const engines[] = {"duckduckgo", "kagi", "custom", "nope", ""};
            if (rng.percent(70))
                root["searchEngine"] = rng.percent(70) ? QJsonValue(rng.pick(engines)) : randomJson(rng, 1);
            static const char *const templates[] = {"https://s.example/?q=%s", "http://s.example/?q=%s", "https://s.example/%s%s",
                                                    "https://u:p@s.example/?q=%s", "https://%s.example/", "javascript:%s"};
            if (rng.percent(60))
                root["customSearch"] = rng.percent(70) ? QJsonValue(rng.pick(templates)) : randomJson(rng, 1);
            QJsonArray zoom;
            const int zn = rng.below(6);
            for (int i = 0; i < zn; ++i) {
                static const char *const hosts[] = {"z.example", "Z.example", "z.example.", "", "[::1]", "::1", "a b", "xn--bcher-kva.example"};
                static const double factors[] = {1.5, 0.01, 99, 1.0, -3, 1e308, 0.333};
                zoom.append(rng.percent(70) ? QJsonValue(QJsonArray{rng.pick(hosts), rng.pick(factors)}) : randomJson(rng, 1));
            }
            root["zoom"] = rng.percent(85) ? QJsonValue(zoom) : randomJson(rng, 1);
            if (rng.percent(60)) {
                static const char *const ids[] = {"easylist", "easyprivacy", "EasyList", "-x", "a-b", "", "x y", "easylist"};
                QJsonArray lists;
                const int ln = rng.below(5);
                for (int i = 0; i < ln; ++i)
                    lists.append(rng.percent(80) ? QJsonValue(rng.pick(ids)) : randomJson(rng, 0));
                root["filterLists"] = rng.percent(85) ? QJsonValue(lists) : randomJson(rng, 1);
            }
            const QJsonValue unknown = randomJson(rng, 2);
            root["unknownKeyFromANewerBuild"] = unknown;
            clean();
            writeBytes(path, QJsonDocument(root).toJson());
            {
                Preferences p(path);
                for (const Flag &f : flags) {
                    const QJsonValue v = root.value(f.key);
                    if ((p.*f.get)() != (v.isBool() ? v.toBool() : f.fallback))
                        bad = QString("seed %1: flag %2").arg(seed).arg(f.key);
                }
                const QString tpl = p.searchTemplate();
                if (!Preferences::validSearchTemplate(tpl))
                    bad = QString("seed %1: search template \"%2\"").arg(seed).arg(tpl);
                for (const char *host : {"z.example", "xn--bcher-kva.example", "[::1]"}) {
                    const double z = p.zoomFor(QString("https://%1/").arg(host));
                    if (!(z >= Preferences::minZoom && z <= Preferences::maxZoom))
                        bad = QString("seed %1: zoom %2 for %3").arg(seed).arg(z).arg(host);
                }
                const QStringList ids = p.filterLists();
                for (const QString &id : ids)
                    if (!validId.match(id).hasMatch() || ids.count(id) != 1)
                        bad = QString("seed %1: filter list id \"%2\"").arg(seed).arg(id);
                p.setHttpsOnly(!p.httpsOnly());
                p.flush();
            }
            QFile f(path);
            const QJsonObject after = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
            if (after.value("unknownKeyFromANewerBuild") != unknown)
                bad = QString("seed %1: the unknown key was not kept").arg(seed);
        }
        check(bad.isEmpty(), "rules R-SETTINGS-TYPES: hostile settings read as their defaults and keep unknown keys, " + bad);

        // At most 500 zoom hosts load, the oldest dropped first.
        QJsonArray many;
        for (int i = 0; i < 600; ++i)
            many.append(QJsonArray{QString("h%1.example").arg(i), 1.5});
        clean();
        writeBytes(path, QJsonDocument(QJsonObject{{"zoom", many}}).toJson());
        {
            Preferences p(path);
            check(p.zoomFor("https://h99.example/") == 1.0 && p.zoomFor("https://h100.example/") == 1.5
                      && p.zoomFor("https://h599.example/") == 1.5,
                  "rules R-ZOOM-500: a file with 600 zoom hosts loads only the newest 500");
        }

        // A damaged file is set aside and defaults used, except in a private window, which
        // moves nothing.
        const QByteArray damaged[] = {"[]", "{\"httpsOnly\":", bytesOf("{\"a\":\"\0\"}"), "{\"a\":\"\xC0\xAF\"}",
                                      QByteArray(3000, '{'), "null", "\"text\"", "{}{}"};
        for (const QByteArray &bytes : damaged) {
            QJsonParseError err;
            const bool object = QJsonDocument::fromJson(bytes, &err).isObject() && err.error == QJsonParseError::NoError;
            clean();
            writeBytes(path, bytes);
            {
                Preferences priv(path, nullptr, true);
                check(priv.setAside().isEmpty() && QFile::exists(path) && priv.httpsOnly(),
                      "rules R-SETTINGS-DAMAGED: a private window leaves the settings file where it is: " + shown(bytes));
            }
            Preferences p(path);
            check((object ? p.setAside().isEmpty() && QFile::exists(path) : !p.setAside().isEmpty() && !QFile::exists(path))
                      && p.httpsOnly() && p.webrtcPublicOnly() && !p.blockAutoplay(),
                  "rules R-SETTINGS-DAMAGED: a settings file that is not an object is set aside and defaults used: " + shown(bytes));
        }
        clean();
    });
}

// The four rules plan 07 found broken (proof/07/broken/repro.cpp), each now a check.
void brokenRulesFixed() {
    {
        // A damaged tab entry before the selected one must not move the selection.
        const Session::State s = Session::decode(R"({"version":2,"windows":[{"urls":[0,"https://a.example/","https://b.example/"],"index":1}]})", "qrc:/home.html");
        const QString selected = s.windows.isEmpty() ? QString() : s.windows[0].urls.value(s.windows[0].index);
        check(selected == "https://a.example/",
              "rules R-SESSION-TAB: a damaged tab entry before the selected tab does not move the selection: got " + selected);
        // A damaged selected entry: the next good tab is selected, not one before it.
        const Session::State d = Session::decode(R"({"version":2,"windows":[{"urls":["https://a.example/",7,"https://c.example/"],"index":1}]})", "qrc:/home.html");
        check(!d.windows.isEmpty() && d.windows[0].urls.value(d.windows[0].index) == "https://c.example/",
              "rules R-SESSION-TAB: a damaged selected tab gives the selection to the next good tab");
    }
    {
        const Session::State s = Session::decode(R"({"version":2,"windows":[0,{"urls":["https://a.example/"]},{"urls":["https://b.example/"]}],"active":1})", "qrc:/home.html");
        const QString active = s.windows.value(s.active).urls.value(0);
        check(active == "https://a.example/",
              "rules R-SESSION-WINDOW: a damaged window entry before the active one does not move it: got " + active);
        const Session::State e = Session::decode(R"({"version":2,"windows":[{"urls":["https://a.example/"]},{"urls":[]},{"urls":["https://b.example/"]}],"active":2})", "qrc:/home.html");
        check(e.windows.value(e.active).urls.value(0) == "https://b.example/",
              "rules R-SESSION-WINDOW: a window with no tabs before the active one does not move it");
    }
    withScratchProfile([](const QString &dataDir) {
        const QString path = dataDir + "/settings-big.json";
        const QByteArray head = R"({"httpsOnly":false,"x":")", tail = "\"}";
        const qsizetype size = 4 * 1024 * 1024 + 1;
        writeBytes(path, head + QByteArray(size - head.size() - tail.size(), 'a') + tail);
        {
            Preferences p(path);
            check(p.setAside().isEmpty() && QFile::exists(path) && !p.httpsOnly(),
                  QString("rules R-SETTINGS-BIG: a valid settings file of %1 bytes is read, not set aside (set aside: \"%2\")")
                      .arg(size).arg(p.setAside()));
            if (!p.setAside().isEmpty())
                QFile::remove(dataDir + "/" + p.setAside());
        }
        QFile::remove(path);
    });
    withScratchProfile([](const QString &dataDir) {
        QJsonArray entries;
        for (int i = 0; i < 5001; ++i)
            entries.append(QJsonObject{{"url", QString("https://h%1.example/").arg(i)}, {"title", "t"}, {"time", 1700000000 + i}});
        writeBytes(dataDir + "/history.json", QJsonDocument(entries).toJson(QJsonDocument::Compact));
        Backend b;
        const QVariantList held = b.searchHistory("", 100000);
        bool oldestGone = true;
        for (const QVariant &e : held)
            if (e.toMap().value("url").toString() == "https://h0.example/")
                oldestGone = false;
        check(held.size() == 5000 && oldestGone,
              QString("rules R-HISTORY-CAP: a 5,001-entry history.json loads 5,000, the oldest dropped: got %1%2")
                  .arg(held.size()).arg(oldestGone ? "" : ", oldest kept"));
    });
}

}  // namespace rules07

void ruleChecks(const QString &dataDir) {
    const auto before = snapshot(dataDir);
    rules07::sourceRules();
    rules07::adblockNetworkFuzz();
    rules07::cosmeticFuzz();
    rules07::csvFuzz();
    rules07::csvImportRules();
    rules07::keysNeverWritten();
    rules07::searchTemplateSize();
    rules07::sessionFuzz();
    rules07::historyFuzz();
    rules07::settingsFuzz();
    rules07::brokenRulesFixed();
    check(snapshot(dataDir) == before, "rules: the rule checks leave the suite's profile as they found it");
}
