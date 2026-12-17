// Opt-in benchmarks and speed gates (plan 05). They run before every other check, on a fixture
// built here from fixed seeds, so the numbers do not depend on what earlier checks left behind:
// the same commit gives the same input, and two commits can be compared.
//
//   NDS_BENCH_SUGGEST=1   address-bar suggest() over a 5,000-entry history, 1,000 keystrokes
//   NDS_BENCH_HISTORY=1   the GUI-thread cost of a visit-triggered history save at 5,000 entries
//   NDS_PERF_GATE=1       turns both into checks that fail past their limit (scripts/validate.sh --perf)
//   NDS_PERF_ONLY=1       stops after these, before every other check (for profiling)
//
// The limits are about 2x the slowest of 5 runs on the 22-core development machine (2026-12-17);
// see plans/delusional/proof/05/.

namespace {

// Plan 05, slowest of 5 runs: suggest median 106 us, p95 1,329 us; history save median 104 us.
// Plan 01 (the search stops at the rows it shows), slowest of 5 runs: suggest median 28 us,
// p95 132 us. The suggest limits are about 2x and 3x that, and the plan 05 code fails both.
constexpr qint64 suggestMedianLimitUs = 60;
constexpr qint64 suggestP95LimitUs = 400;
constexpr qint64 historyMedianLimitUs = 250;

struct BenchStats {
    qint64 median = 0, p95 = 0, p99 = 0, max = 0;
};

BenchStats benchStats(QList<qint64> us) {
    std::sort(us.begin(), us.end());
    BenchStats s;
    if (us.isEmpty())
        return s;
    const auto at = [&](double p) { return us.at(qBound(0, int(p * us.size()), int(us.size()) - 1)); };
    s.median = at(0.5);
    s.p95 = at(0.95);
    s.p99 = at(0.99);
    s.max = us.last();
    return s;
}

void clearProfileFiles(const QString &dataDir) {
    Backend::setHistoryWriteHooks({});
    QThreadPool::globalInstance()->waitForDone();
    for (const char *name : {"history.json", "bookmarks.json", ".bookmarks_unseeded"})
        QFile::remove(dataDir + "/" + QString::fromLatin1(name));
}

void suggestBench(const QString &dataDir, bool gate) {
    clearProfileFiles(dataDir);
    QRandomGenerator rng(20261217u);
    const QStringList words{"alpha", "Bravo", "CHARLIE", "straße", "İstanbul", "ſolar", "Kelvin", "σίσυφος",
                            "café", "日本語", "Привет", "news", "docs", "shop", "video", "mail", "search",
                            "weather", "maps", "music", "forum", "wiki", "code", "photos"};
    const auto word = [&]() { return words.at(int(rng.bounded(quint32(words.size())))); };
    QList<qint64> us;
    QByteArray fingerprint;
    {
        Backend b;
        b.clearHistory();
        QVariantList marks;
        for (int i = 0; i < 40; ++i)
            marks.append(QVariantMap{{"url", QString("https://mark%1.example/%2").arg(i).arg(word().toLower())},
                                     {"title", word() + " " + word()}});
        b.addImportedBookmarks("bench", marks);
        QStringList urls;
        for (int i = 0; i < 1500; ++i)
            urls << QString("https://%1.example/%2/%3").arg(word().toLower(), QString::number(i % 97), word().toLower());
        for (int i = 0; i < 5300; ++i)
            b.recordVisit(urls.at(int(rng.bounded(quint32(urls.size())))), word() + " " + word() + " " + QString::number(rng.bounded(50u)));
        b.flushHistory();

        const QVariantList history = historyFromFile(dataDir);
        QStringList pool;
        for (const QVariant &e : history.mid(0, 400))
            pool << e.toMap()["url"].toString() << e.toMap()["title"].toString();
        for (const QVariant &m : b.bookmarks())
            pool << m.toMap()["url"].toString() << m.toMap()["title"].toString();
        QStringList keys;
        while (keys.size() < 1000) {
            // A substring of an entry typed one character at a time.
            const QString s = pool.at(int(rng.bounded(quint32(pool.size()))));
            if (s.isEmpty())
                continue;
            const int from = int(rng.bounded(quint32(s.size())));
            const QString typed = s.mid(from, 1 + int(rng.bounded(quint32(std::min<int>(12, s.size() - from)))));
            for (int n = 1; n <= typed.size() && keys.size() < 1000; ++n)
                keys << typed.left(n);
        }
        // What the search sees (addresses, titles, order) and the keystrokes; visit times vary per run.
        QCryptographicHash hash(QCryptographicHash::Sha1);
        for (const QVariant &e : history)
            hash.addData((e.toMap()["url"].toString() + '\t' + e.toMap()["title"].toString() + '\n').toUtf8());
        hash.addData(keys.join('\n').toUtf8());
        fingerprint = hash.result().toHex().left(12);

        for (const QString &q : keys) {
            QElapsedTimer t;
            t.start();
            b.suggest(q, 8);
            us << t.nsecsElapsed() / 1000;
        }
        std::printf("bench-suggest: fixture %s, history entries %lld, keystrokes %lld\n", fingerprint.constData(),
                    static_cast<long long>(history.size()), static_cast<long long>(keys.size()));
    }
    const BenchStats s = benchStats(us);
    std::printf("bench-suggest: suggest()  median %lld us  p95 %lld us  p99 %lld us  max %lld us\n",
                static_cast<long long>(s.median), static_cast<long long>(s.p95), static_cast<long long>(s.p99),
                static_cast<long long>(s.max));
    if (gate) {
        check(s.median < suggestMedianLimitUs,
              QString("perf: suggest() median %1 us, limit %2 us").arg(s.median).arg(suggestMedianLimitUs));
        check(s.p95 < suggestP95LimitUs, QString("perf: suggest() p95 %1 us, limit %2 us").arg(s.p95).arg(suggestP95LimitUs));
    }
    clearProfileFiles(dataDir);
}

void historySaveBench(const QString &dataDir, bool gate) {
    clearProfileFiles(dataDir);
    QList<qint64> guiUs;
    {
        Backend b;
        for (int i = 0; i < 5000; ++i)
            b.recordVisit(QString("https://h%1.example/%2").arg(i).arg(i % 123), QString("Page %1").arg(i));
        b.flushHistory();
        for (int i = 0; i < 100; ++i) {
            QElapsedTimer t;
            t.start();
            b.recordVisit(QString("https://hv%1.example/").arg(i), "V");
            b.saveHistoryAsync();
            guiUs << t.nsecsElapsed() / 1000;
            // Let the write finish and deliver its finished() event, so the next sample starts a
            // real write instead of queueing behind one in flight.
            QThreadPool::globalInstance()->waitForDone();
            QCoreApplication::processEvents();
        }
        b.flushHistory();
    }
    const BenchStats s = benchStats(guiUs);
    std::printf("bench-history: recordVisit+saveHistoryAsync at 5,000 entries (GUI thread)  median %lld us  p95 %lld us\n",
                static_cast<long long>(s.median), static_cast<long long>(s.p95));
    if (gate)
        check(s.median < historyMedianLimitUs,
              QString("perf: history save GUI-thread median %1 us, limit %2 us").arg(s.median).arg(historyMedianLimitUs));
    clearProfileFiles(dataDir);
}

}  // namespace

void perfBenches(const QString &dataDir) {
    const bool gate = qEnvironmentVariableIsSet("NDS_PERF_GATE");
    if (gate || qEnvironmentVariableIsSet("NDS_BENCH_SUGGEST"))
        suggestBench(dataDir, gate);
    if (gate || qEnvironmentVariableIsSet("NDS_BENCH_HISTORY"))
        historySaveBench(dataDir, gate);
}
