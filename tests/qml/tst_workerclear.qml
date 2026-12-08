import QtQuick
import QtTest
import "../../src/workerclear.js" as WorkerClear

// The service-worker step of "Clear cookies and site data": what is sent to the hidden
// inspector and how its answers become the verdict the toast reports.
TestCase {
    name: "WorkerClear"

    function inSite(url) {
        return /^[a-z]+:\/\/([^/:]+\.)?site\.example(:\d+)?\//.test(url);
    }

    function reply(sent, method, result) {
        for (const m of sent)
            if (m.method === method)
                return { id: m.id, result: result || {} };
        fail("nothing sent for " + method);
    }

    function regs(list) {
        return { method: "ServiceWorker.workerRegistrationUpdated", params: { registrations: list } };
    }

    function reg(id, scope, deleted) {
        return { registrationId: id, scopeURL: scope, isDeleted: !!deleted };
    }

    // Runs a job to its verdict: snapshot `before`, clear, then the fresh snapshot `after`.
    function run(origins, before, after) {
        const job = WorkerClear.create(origins, inSite);
        const first = WorkerClear.begin(job);
        compare(first.length, 1);
        compare(first[0].method, "ServiceWorker.enable");
        compare(WorkerClear.receive(job, reply(first, "ServiceWorker.enable")).length, 0);
        compare(WorkerClear.receive(job, regs(before)).length, 0, "nothing is cleared before the tabs are discarded");
        const clears = WorkerClear.release(job);
        let next = [];
        for (const c of clears) {
            compare(c.method, "Storage.clearDataForOrigin");
            compare(c.params.storageTypes, "service_workers");
            next = next.concat(WorkerClear.receive(job, { id: c.id, result: {} }));
        }
        compare(next.map(m => m.method), ["ServiceWorker.disable", "ServiceWorker.enable"]);
        WorkerClear.receive(job, reply(next, "ServiceWorker.disable"));
        WorkerClear.receive(job, reply(next, "ServiceWorker.enable"));
        WorkerClear.receive(job, regs(after));
        return { job: job, cleared: clears.map(c => c.params.origin) };
    }

    function test_everyListedOriginIsCleared() {
        const r = run(["https://site.example", "https://a.site.example", "http://site.example"], [], []);
        compare(r.cleared, ["https://site.example", "https://a.site.example", "http://site.example"]);
        verify(r.job.verdict.ok);
        compare(r.job.verdict.removed, 0);
    }

    function test_aRegistrationOutsideTheListIsClearedToo() {
        // An origin of the site that is in no tab, history entry or cookie still had a worker.
        const r = run(["https://site.example"],
                      [reg("0", "https://site.example/"), reg("1", "https://deep.site.example/app/"),
                       reg("2", "https://other.example/")],
                      [reg("2", "https://other.example/")]);
        compare(r.cleared, ["https://site.example", "https://deep.site.example"]);
        verify(r.job.verdict.ok);
        compare(r.job.verdict.removed, 2);
    }

    function test_aWorkerStillRegisteredAfterwardsFailsTheVerdict() {
        const r = run(["https://site.example"], [reg("0", "https://site.example/")],
                      [reg("5", "https://site.example/"), reg("2", "https://other.example/")]);
        verify(!r.job.verdict.ok);
        compare(r.job.verdict.left, ["https://site.example/"]);
    }

    function test_theVerdictWaitsForTheFreshSnapshot() {
        // Deletion events seen during the clear are not proof: only the snapshot taken after it.
        const job = WorkerClear.create(["https://site.example"], inSite);
        const first = WorkerClear.begin(job);
        WorkerClear.receive(job, reply(first, "ServiceWorker.enable"));
        WorkerClear.receive(job, regs([reg("0", "https://site.example/")]));
        const clears = WorkerClear.release(job);
        WorkerClear.receive(job, regs([reg("0", "https://site.example/", true)]));
        const next = WorkerClear.receive(job, { id: clears[0].id, result: {} });
        compare(job.verdict, null);
        WorkerClear.receive(job, reply(next, "ServiceWorker.disable"));
        compare(job.verdict, null);
        WorkerClear.receive(job, reply(next, "ServiceWorker.enable"));
        compare(job.verdict, null);
        WorkerClear.receive(job, regs([]));
        verify(job.verdict.ok);
        compare(job.verdict.removed, 1);
    }

    function test_releaseBeforeTheSnapshotClearsWhenItArrives() {
        const job = WorkerClear.create(["https://site.example"], inSite);
        const first = WorkerClear.begin(job);
        compare(WorkerClear.release(job).length, 0);
        WorkerClear.receive(job, reply(first, "ServiceWorker.enable"));
        const clears = WorkerClear.receive(job, regs([reg("3", "https://b.site.example/")]));
        compare(clears.map(c => c.params.origin), ["https://site.example", "https://b.site.example"]);
    }

    function test_anErrorReplyFailsTheJob() {
        const job = WorkerClear.create(["https://site.example"], inSite);
        const first = WorkerClear.begin(job);
        WorkerClear.receive(job, { id: first[0].id, error: { code: -32601, message: "'ServiceWorker.enable' wasn't found" } });
        verify(!job.verdict.ok);
        verify(job.verdict.reason.indexOf("wasn't found") >= 0);
        compare(WorkerClear.release(job).length, 0, "a failed job sends nothing more");
    }

    function test_failAndUnknownMessagesAreHarmless() {
        const job = WorkerClear.create(["https://site.example"], inSite);
        WorkerClear.begin(job);
        compare(WorkerClear.receive(job, { id: 3, result: {} }).length, 0, "the frontend's own replies are ignored");
        compare(WorkerClear.receive(job, null).length, 0);
        WorkerClear.fail(job, "no answer");
        verify(!job.verdict.ok);
        compare(job.verdict.reason, "no answer");
        WorkerClear.fail(job, "later");
        compare(job.verdict.reason, "no answer", "the first verdict stands");
    }

    function test_consoleChannelNeedsTheNonce() {
        const msg = { id: 7340001, result: {} };
        compare(WorkerClear.parseConsole("n0nce", "n0nce" + JSON.stringify(msg)), msg);
        compare(WorkerClear.parseConsole("n0nce", JSON.stringify(msg)), null);
        compare(WorkerClear.parseConsole("n0nce", "n0nce{not json"), null);
        compare(WorkerClear.parseConsole("", "{}"), null);
    }

    function test_scriptsAreSelfContained() {
        const hook = WorkerClear.hookScript("n0nce");
        verify(hook.indexOf("\"n0nce\"") >= 0);
        verify(hook.indexOf("sendMessageToBackend") >= 0);
        const send = WorkerClear.sendScript([{ id: 1, method: "ServiceWorker.enable", params: {} }]);
        verify(send.indexOf("ServiceWorker.enable") >= 0);
    }
}
